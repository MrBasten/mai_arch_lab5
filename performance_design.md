# Performance Design

## Goal

The booking service has several read-heavy endpoints. Users often search hotels by city and look up user profiles by login or name. These requests read MongoDB and return small JSON responses, so they are good candidates for short-lived response caching.

The same public hotel search endpoint can also be requested too often by one client. A lightweight rate limit protects the service from bursts and makes overload behavior predictable.

The design follows the domain split from the C2 architecture:

- user reads belong to the user domain;
- hotel reads belong to the hotel domain;
- bookings stay outside the response cache because they change status and depend on both user and hotel data.

## Caching strategy

The service uses cache-aside caching inside the API process:

1. The handler builds a deterministic cache key from query parameters.
2. The handler checks the cache before going to MongoDB.
3. On cache hit, the cached JSON body is returned with `X-Cache: HIT`.
4. On cache miss, MongoDB is queried, the response is serialized and stored with TTL.
5. The fresh response is returned with `X-Cache: MISS`.

Cached endpoints:

- `GET /api/v1/users?login=...&name=...`
- `GET /api/v1/hotels?city=...`

TTL:

- users: 30 seconds
- hotels: 20 seconds

The TTL is intentionally short. It keeps the implementation simple and reduces the chance of showing stale data for a long time.

## Cache invalidation

The service invalidates cache entries by prefix after write operations:

- after `POST /api/v1/auth/register`, all `users:*` entries are removed;
- after `POST /api/v1/hotels`, all `hotels:*` entries are removed.

This is enough for the current API because the cached user endpoint depends only on the `users` collection, and the cached hotel endpoint depends only on the `hotels` collection.

The cache prefixes keep the same boundary: `users:*` entries are invalidated only by user writes, and `hotels:*` entries are invalidated only by hotel writes.

## Rate limiting strategy

`GET /api/v1/hotels` is limited to 20 requests per 60 seconds per client.

The limiter uses fixed windows:

- key: `hotels:` plus `X-Client-Id` header;
- fallback key: remote address;
- window: 60 seconds;
- limit: 20 successful requests.

Every response from the limited endpoint contains:

- `X-RateLimit-Limit`
- `X-RateLimit-Remaining`
- `X-RateLimit-Reset`

When the limit is exceeded, the service returns:

- status: `429 Too Many Requests`
- body: `{"error":"rate limit exceeded"}`

## Expected effect

For repeated reads with the same query parameters, the API skips MongoDB and returns the already serialized JSON. This reduces query count, BSON-to-JSON conversion work and average latency for hot reads.

The rate limiter caps request bursts on the hotel search endpoint. Under an accidental loop or aggressive client, MongoDB receives fewer duplicate search requests and the API gives a clear `429` response instead of silently slowing down.

## Trade-offs

The cache is in-process. It is fast and easy to run in Docker, but every API replica would have its own cache. For several replicas, Redis or another shared cache would be better.

Fixed-window rate limiting is simple, but it can allow a burst near the boundary between two windows. Sliding-window or token-bucket limiting would be smoother for production traffic.

## How to measure

Run:

```bash
sh tests/cache_rate_limit.sh
```

The script checks:

- first request returns `X-Cache: MISS`;
- second identical request returns `X-Cache: HIT`;
- write operation invalidates the user cache;
- 21st request to the limited hotel endpoint returns `429`;
- cache statistics endpoint returns counters.

Cache counters are available at:

```bash
curl http://localhost:8083/api/v1/cache/stats
```
