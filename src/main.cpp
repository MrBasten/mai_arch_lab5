#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include <userver/clients/dns/component.hpp>
#include <userver/components/component_context.hpp>
#include <userver/components/minimal_server_component_list.hpp>
#include <userver/formats/bson.hpp>
#include <userver/formats/json.hpp>
#include <userver/formats/json/value_builder.hpp>
#include <userver/http/content_type.hpp>
#include <userver/server/handlers/http_handler_base.hpp>
#include <userver/server/http/http_status.hpp>
#include <userver/server/request/request_context.hpp>
#include <userver/storages/mongo/component.hpp>
#include <userver/storages/mongo/options.hpp>
#include <userver/storages/mongo/pool.hpp>
#include <userver/utils/daemon_run.hpp>

using namespace userver;

namespace booking {

namespace bson = formats::bson;
namespace json = formats::json;
namespace mongo = storages::mongo;
namespace server_http = server::http;

using Clock = std::chrono::steady_clock;

struct CacheEntry {
    std::string value;
    Clock::time_point expires_at;
};

struct CacheStats {
    std::uint64_t hits{0};
    std::uint64_t misses{0};
    std::uint64_t writes{0};
    std::uint64_t invalidations{0};
};

class ResponseCache {
public:
    std::optional<std::string> Get(const std::string& key) {
        std::lock_guard lock(mutex_);
        const auto it = values_.find(key);
        if (it == values_.end() || it->second.expires_at <= Clock::now()) {
            if (it != values_.end()) values_.erase(it);
            ++stats_.misses;
            return std::nullopt;
        }
        ++stats_.hits;
        return it->second.value;
    }

    void Put(const std::string& key, std::string value, std::chrono::seconds ttl) {
        std::lock_guard lock(mutex_);
        values_[key] = CacheEntry{std::move(value), Clock::now() + ttl};
        ++stats_.writes;
    }

    void InvalidatePrefix(const std::string& prefix) {
        std::lock_guard lock(mutex_);
        for (auto it = values_.begin(); it != values_.end();) {
            if (it->first.rfind(prefix, 0) == 0) {
                it = values_.erase(it);
                ++stats_.invalidations;
            } else {
                ++it;
            }
        }
    }

    json::Value StatsJson() const {
        std::lock_guard lock(mutex_);
        json::ValueBuilder out;
        out["entries"] = static_cast<int>(values_.size());
        out["hits"] = static_cast<int>(stats_.hits);
        out["misses"] = static_cast<int>(stats_.misses);
        out["writes"] = static_cast<int>(stats_.writes);
        out["invalidations"] = static_cast<int>(stats_.invalidations);
        return out.ExtractValue();
    }

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, CacheEntry> values_;
    CacheStats stats_;
};

struct RateLimitResult {
    bool allowed{true};
    int limit{0};
    int remaining{0};
    int reset_seconds{0};
};

struct RateWindow {
    Clock::time_point started_at;
    int count{0};
};

class FixedWindowLimiter {
public:
    RateLimitResult Check(const std::string& key, int limit, std::chrono::seconds window) {
        std::lock_guard lock(mutex_);
        const auto now = Clock::now();
        auto& bucket = buckets_[key];
        if (bucket.count == 0 || bucket.started_at + window <= now) {
            bucket.started_at = now;
            bucket.count = 0;
        }

        const auto reset = std::chrono::duration_cast<std::chrono::seconds>(
            bucket.started_at + window - now).count();
        if (bucket.count >= limit) {
            return RateLimitResult{false, limit, 0, static_cast<int>(reset)};
        }

        ++bucket.count;
        return RateLimitResult{true, limit, limit - bucket.count, static_cast<int>(reset)};
    }

private:
    std::mutex mutex_;
    std::unordered_map<std::string, RateWindow> buckets_;
};

ResponseCache& Cache() {
    static ResponseCache cache;
    return cache;
}

FixedWindowLimiter& RateLimiter() {
    static FixedWindowLimiter limiter;
    return limiter;
}

json::Value Error(std::string message) {
    json::ValueBuilder body;
    body["error"] = std::move(message);
    return body.ExtractValue();
}

json::Value BodyJson(const server_http::HttpRequest& request) {
    if (request.RequestBody().empty()) return json::FromString("{}");
    return json::FromString(request.RequestBody());
}

std::string GetString(const json::Value& body, const std::string& name) {
    if (!body.HasMember(name) || body[name].IsNull()) return {};
    return body[name].As<std::string>();
}

int PathInt(const server_http::HttpRequest& request, const std::string& name) {
    try {
        return std::stoi(request.GetPathArg(name));
    } catch (const std::exception&) {
        return 0;
    }
}

std::string ToResponse(server_http::HttpRequest& request,
                       server_http::HttpStatus status,
                       json::Value body) {
    request.GetHttpResponse().SetStatus(status);
    request.GetHttpResponse().SetContentType(http::content_type::kApplicationJson);
    return json::ToString(body);
}

std::string ToCachedResponse(server_http::HttpRequest& request,
                             server_http::HttpStatus status,
                             std::string body,
                             std::string cache_status) {
    request.GetHttpResponse().SetStatus(status);
    request.GetHttpResponse().SetContentType(http::content_type::kApplicationJson);
    request.GetHttpResponse().SetHeader(std::string{"X-Cache"}, std::move(cache_status));
    return body;
}

void SetRateHeaders(server_http::HttpRequest& request, const RateLimitResult& limit) {
    request.GetHttpResponse().SetHeader(std::string{"X-RateLimit-Limit"}, std::to_string(limit.limit));
    request.GetHttpResponse().SetHeader(std::string{"X-RateLimit-Remaining"}, std::to_string(limit.remaining));
    request.GetHttpResponse().SetHeader(std::string{"X-RateLimit-Reset"}, std::to_string(limit.reset_seconds));
}

std::string ClientKey(const server_http::HttpRequest& request) {
    const auto explicit_id = request.GetHeader("X-Client-Id");
    if (!explicit_id.empty()) return std::string{explicit_id};
    return request.GetRemoteAddress().PrimaryAddressString();
}

bson::Document DocumentFromBuilder(bson::ValueBuilder builder) {
    return bson::Document(builder.ExtractValue());
}

std::optional<std::string> BearerToken(const server_http::HttpRequest& request) {
    const auto header = request.GetHeader("Authorization");
    const std::string prefix = "Bearer ";
    if (header.rfind(prefix, 0) != 0) return std::nullopt;
    return header.substr(prefix.size());
}

int NextId(const mongo::PoolPtr& pool, std::string collection_name) {
    auto counters = pool->GetCollection("counters");
    const auto result = counters.FindAndModify(
        bson::MakeDoc("_id", collection_name),
        bson::MakeDoc("$inc", bson::MakeDoc("seq", 1)),
        mongo::options::Upsert{},
        mongo::options::ReturnNew{});

    const auto doc = result.FoundDocument();
    if (!doc) {
        return static_cast<int>(pool->GetCollection(collection_name).Count(bson::MakeDoc())) + 1;
    }
    return (*doc)["seq"].As<int>();
}

bool CheckToken(const mongo::PoolPtr& pool, const server_http::HttpRequest& request) {
    const auto token = BearerToken(request);
    if (!token) return false;
    return pool->GetCollection("auth_tokens").FindOne(bson::MakeDoc("token", *token)).has_value();
}

json::Value UserJson(const bson::Document& doc) {
    json::ValueBuilder item;
    item["id"] = doc["id"].As<int>();
    item["login"] = doc["login"].As<std::string>();
    item["first_name"] = doc["first_name"].As<std::string>();
    item["last_name"] = doc["last_name"].As<std::string>();
    item["email"] = doc["email"].As<std::string>({});
    return item.ExtractValue();
}

json::Value HotelJson(const bson::Document& doc) {
    json::ValueBuilder item;
    item["id"] = doc["id"].As<int>();
    item["title"] = doc["title"].As<std::string>();
    item["city"] = doc["city"].As<std::string>();
    item["address"] = doc["address"].As<std::string>();
    item["rooms"] = doc["rooms"].As<int>();
    return item.ExtractValue();
}

json::Value BookingJson(const bson::Document& doc) {
    json::ValueBuilder item;
    item["id"] = doc["id"].As<int>();
    item["user_id"] = doc["user_id"].As<int>();
    item["hotel_id"] = doc["hotel_id"].As<int>();
    item["date_from"] = doc["date_from"].As<std::string>();
    item["date_to"] = doc["date_to"].As<std::string>();
    item["status"] = doc["status"].As<std::string>();
    item["hotel_title"] = doc["hotel"]["title"].As<std::string>({});
    item["hotel_city"] = doc["hotel"]["city"].As<std::string>({});
    return item.ExtractValue();
}

template <typename RowToJson>
json::Value CursorJson(mongo::Cursor cursor, RowToJson row_to_json) {
    json::ValueBuilder items(formats::common::Type::kArray);
    for (const auto& doc : cursor) {
        items.PushBack(row_to_json(doc));
    }
    return items.ExtractValue();
}

class MongoHandlerBase : public server::handlers::HttpHandlerBase {
public:
    MongoHandlerBase(const components::ComponentConfig& config,
                     const components::ComponentContext& context)
        : HttpHandlerBase(config, context),
          mongo_pool_(context.FindComponent<components::Mongo>("booking-mongo").GetPool()) {}

protected:
    mongo::PoolPtr mongo_pool_;
};

class RegisterHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-register";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        try {
            const auto body = BodyJson(request);
            const auto login = GetString(body, "login");
            const auto password = GetString(body, "password");
            const auto first_name = GetString(body, "first_name");
            const auto last_name = GetString(body, "last_name");
            if (login.empty() || password.empty() || first_name.empty() || last_name.empty()) {
                return ToResponse(request, server_http::HttpStatus::kBadRequest,
                                  Error("login, password, first_name and last_name are required"));
            }

            const int id = NextId(mongo_pool_, "users");
            const auto now = std::chrono::system_clock::now();
            auto doc = bson::MakeDoc(
                "id", id,
                "login", login,
                "password_hash", password,
                "first_name", first_name,
                "last_name", last_name,
                "email", GetString(body, "email"),
                "phone", GetString(body, "phone"),
                "created_at", now);

            mongo_pool_->GetCollection("users").InsertOne(doc);
            Cache().InvalidatePrefix("users:");
            return ToResponse(request, server_http::HttpStatus::kCreated, UserJson(doc));
        } catch (const std::exception& ex) {
            return ToResponse(request, server_http::HttpStatus::kConflict, Error(ex.what()));
        }
    }
};

class LoginHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-login";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto body = BodyJson(request);
        const auto login = GetString(body, "login");
        const auto password = GetString(body, "password");

        const auto user = mongo_pool_->GetCollection("users").FindOne(
            bson::MakeDoc("login", login, "password_hash", password));
        if (!user) {
            return ToResponse(request, server_http::HttpStatus::kUnauthorized,
                              Error("invalid login or password"));
        }

        const auto now = std::chrono::system_clock::now();
        const auto token = "token-" + std::to_string((*user)["id"].As<int>()) + "-" +
                           std::to_string(now.time_since_epoch().count());
        mongo_pool_->GetCollection("auth_tokens").InsertOne(
            bson::MakeDoc("user_id", (*user)["id"].As<int>(), "token", token, "created_at", now));

        json::ValueBuilder out;
        out["token"] = token;
        return ToResponse(request, server_http::HttpStatus::kOk, out.ExtractValue());
    }
};

class UsersHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-users";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const std::string login{request.GetArg("login")};
        const std::string name{request.GetArg("name")};
        const auto cache_key = "users:login=" + login + ":name=" + name;
        if (const auto cached = Cache().Get(cache_key)) {
            return ToCachedResponse(request, server_http::HttpStatus::kOk, *cached, "HIT");
        }

        bson::ValueBuilder filter;
        if (!login.empty()) {
            filter["login"] = login;
        }
        if (!name.empty()) {
            filter["$or"] = bson::MakeArray(
                bson::MakeDoc("first_name", bson::MakeDoc("$regex", name, "$options", "i")),
                bson::MakeDoc("last_name", bson::MakeDoc("$regex", name, "$options", "i")));
        }

        auto cursor = mongo_pool_->GetCollection("users").Find(
            DocumentFromBuilder(std::move(filter)),
            mongo::options::Sort{{"id", mongo::options::Sort::kAscending}});
        auto body = json::ToString(CursorJson(std::move(cursor), UserJson));
        Cache().Put(cache_key, body, std::chrono::seconds{30});
        return ToCachedResponse(request, server_http::HttpStatus::kOk, std::move(body), "MISS");
    }
};

class HotelsListHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-hotels-list";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        const auto limit = RateLimiter().Check(
            "hotels:" + ClientKey(request), 20, std::chrono::seconds{60});
        SetRateHeaders(request, limit);
        if (!limit.allowed) {
            return ToResponse(request, server_http::HttpStatus::kTooManyRequests,
                              Error("rate limit exceeded"));
        }

        bson::ValueBuilder filter;
        const std::string city{request.GetArg("city")};
        const auto cache_key = "hotels:city=" + city;
        if (const auto cached = Cache().Get(cache_key)) {
            return ToCachedResponse(request, server_http::HttpStatus::kOk, *cached, "HIT");
        }
        if (!city.empty()) {
            filter["city"] = city;
        }

        auto cursor = mongo_pool_->GetCollection("hotels").Find(
            DocumentFromBuilder(std::move(filter)),
            mongo::options::Sort{{"id", mongo::options::Sort::kAscending}});
        auto body = json::ToString(CursorJson(std::move(cursor), HotelJson));
        Cache().Put(cache_key, body, std::chrono::seconds{20});
        return ToCachedResponse(request, server_http::HttpStatus::kOk, std::move(body), "MISS");
    }
};

class HotelsCreateHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-hotels-create";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        if (!CheckToken(mongo_pool_, request)) {
            return ToResponse(request, server_http::HttpStatus::kForbidden, Error("invalid token"));
        }

        try {
            const auto body = BodyJson(request);
            const auto title = GetString(body, "title");
            const auto city = GetString(body, "city");
            const auto address = GetString(body, "address");
            const int rooms = body.HasMember("rooms") ? body["rooms"].As<int>() : 0;
            if (title.empty() || city.empty() || address.empty() || rooms <= 0) {
                return ToResponse(request, server_http::HttpStatus::kBadRequest,
                                  Error("title, city, address and positive rooms are required"));
            }

            auto doc = bson::MakeDoc(
                "id", NextId(mongo_pool_, "hotels"),
                "title", title,
                "city", city,
                "address", address,
                "rooms", rooms,
                "created_at", std::chrono::system_clock::now());

            mongo_pool_->GetCollection("hotels").InsertOne(doc);
            Cache().InvalidatePrefix("hotels:");
            return ToResponse(request, server_http::HttpStatus::kCreated, HotelJson(doc));
        } catch (const std::exception& ex) {
            return ToResponse(request, server_http::HttpStatus::kBadRequest, Error(ex.what()));
        }
    }
};

class BookingsHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-bookings";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        if (!CheckToken(mongo_pool_, request)) {
            return ToResponse(request, server_http::HttpStatus::kForbidden, Error("invalid token"));
        }

        try {
            const auto body = BodyJson(request);
            const int user_id = body.HasMember("user_id") ? body["user_id"].As<int>() : 0;
            const int hotel_id = body.HasMember("hotel_id") ? body["hotel_id"].As<int>() : 0;
            const auto date_from = GetString(body, "date_from");
            const auto date_to = GetString(body, "date_to");
            if (date_from.empty() || date_to.empty() || date_to <= date_from) {
                return ToResponse(request, server_http::HttpStatus::kBadRequest,
                                  Error("invalid booking dates"));
            }

            const auto user = mongo_pool_->GetCollection("users").FindOne(bson::MakeDoc("id", user_id));
            const auto hotel = mongo_pool_->GetCollection("hotels").FindOne(bson::MakeDoc("id", hotel_id));
            if (!user || !hotel) {
                return ToResponse(request, server_http::HttpStatus::kBadRequest,
                                  Error("user or hotel not found"));
            }

            const auto full_name = (*user)["first_name"].As<std::string>() + " " +
                                   (*user)["last_name"].As<std::string>();
            auto doc = bson::MakeDoc(
                "id", NextId(mongo_pool_, "bookings"),
                "user_id", user_id,
                "hotel_id", hotel_id,
                "date_from", date_from,
                "date_to", date_to,
                "status", "active",
                "user", bson::MakeDoc(
                    "id", user_id,
                    "login", (*user)["login"].As<std::string>(),
                    "full_name", full_name),
                "hotel", bson::MakeDoc(
                    "id", hotel_id,
                    "title", (*hotel)["title"].As<std::string>(),
                    "city", (*hotel)["city"].As<std::string>()),
                "created_at", std::chrono::system_clock::now());

            mongo_pool_->GetCollection("bookings").InsertOne(doc);
            return ToResponse(request, server_http::HttpStatus::kCreated, BookingJson(doc));
        } catch (const std::exception& ex) {
            return ToResponse(request, server_http::HttpStatus::kBadRequest, Error(ex.what()));
        }
    }
};

class UserBookingsHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-user-bookings";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        if (!CheckToken(mongo_pool_, request)) {
            return ToResponse(request, server_http::HttpStatus::kForbidden, Error("invalid token"));
        }

        auto cursor = mongo_pool_->GetCollection("bookings").Find(
            bson::MakeDoc("user_id", PathInt(request, "user_id")),
            mongo::options::Sort{{"date_from", mongo::options::Sort::kDescending}});
        return ToResponse(request, server_http::HttpStatus::kOk, CursorJson(std::move(cursor), BookingJson));
    }
};

class BookingCancelHandler final : public MongoHandlerBase {
public:
    static constexpr std::string_view kName = "handler-booking-cancel";
    using MongoHandlerBase::MongoHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        if (!CheckToken(mongo_pool_, request)) {
            return ToResponse(request, server_http::HttpStatus::kForbidden, Error("invalid token"));
        }

        const auto result = mongo_pool_->GetCollection("bookings").FindAndModify(
            bson::MakeDoc("id", PathInt(request, "booking_id")),
            bson::MakeDoc("$set", bson::MakeDoc(
                "status", "cancelled",
                "updated_at", std::chrono::system_clock::now())),
            mongo::options::ReturnNew{});

        const auto doc = result.FoundDocument();
        if (!doc) {
            return ToResponse(request, server_http::HttpStatus::kNotFound,
                              Error("booking not found"));
        }
        return ToResponse(request, server_http::HttpStatus::kOk, BookingJson(*doc));
    }
};

class CacheStatsHandler final : public server::handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-cache-stats";
    using HttpHandlerBase::HttpHandlerBase;

    std::string HandleRequest(server_http::HttpRequest& request,
                              server::request::RequestContext&) const override {
        return ToResponse(request, server_http::HttpStatus::kOk, Cache().StatsJson());
    }
};

}  // namespace booking

int main(int argc, char* argv[]) {
    auto components = components::MinimalServerComponentList()
        .Append<clients::dns::Component>()
        .Append<components::Mongo>("booking-mongo")
        .Append<booking::RegisterHandler>()
        .Append<booking::LoginHandler>()
        .Append<booking::UsersHandler>()
        .Append<booking::HotelsListHandler>()
        .Append<booking::HotelsCreateHandler>()
        .Append<booking::BookingsHandler>()
        .Append<booking::UserBookingsHandler>()
        .Append<booking::BookingCancelHandler>()
        .Append<booking::CacheStatsHandler>();

    return utils::DaemonMain(argc, argv, components);
}
