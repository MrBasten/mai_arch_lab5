db = db.getSiblingDB("booking_mongo");

db.users.drop();
db.hotels.drop();
db.bookings.drop();
db.auth_tokens.drop();
db.counters.drop();

db.createCollection("users", {
  validator: {
    $jsonSchema: {
      bsonType: "object",
      required: ["id", "login", "password_hash", "first_name", "last_name", "created_at"],
      properties: {
        id: { bsonType: "int" },
        login: { bsonType: "string", minLength: 3 },
        password_hash: { bsonType: "string", minLength: 4 },
        first_name: { bsonType: "string", minLength: 1 },
        last_name: { bsonType: "string", minLength: 1 },
        email: { bsonType: ["string", "null"] },
        phone: { bsonType: ["string", "null"] },
        created_at: { bsonType: "date" }
      }
    }
  }
});

db.createCollection("hotels", {
  validator: {
    $jsonSchema: {
      bsonType: "object",
      required: ["id", "title", "city", "address", "rooms", "created_at"],
      properties: {
        id: { bsonType: "int" },
        title: { bsonType: "string", minLength: 1 },
        city: { bsonType: "string", minLength: 1 },
        address: { bsonType: "string", minLength: 1 },
        rooms: { bsonType: "int", minimum: 1 },
        created_at: { bsonType: "date" }
      }
    }
  }
});

db.createCollection("bookings", {
  validator: {
    $jsonSchema: {
      bsonType: "object",
      required: ["id", "user_id", "hotel_id", "date_from", "date_to", "status", "user", "hotel", "created_at"],
      properties: {
        id: { bsonType: "int" },
        user_id: { bsonType: "int" },
        hotel_id: { bsonType: "int" },
        date_from: { bsonType: "string", pattern: "^[0-9]{4}-[0-9]{2}-[0-9]{2}$" },
        date_to: { bsonType: "string", pattern: "^[0-9]{4}-[0-9]{2}-[0-9]{2}$" },
        status: { enum: ["active", "cancelled"] },
        user: {
          bsonType: "object",
          required: ["id", "login", "full_name"],
          properties: {
            id: { bsonType: "int" },
            login: { bsonType: "string" },
            full_name: { bsonType: "string" }
          }
        },
        hotel: {
          bsonType: "object",
          required: ["id", "title", "city"],
          properties: {
            id: { bsonType: "int" },
            title: { bsonType: "string" },
            city: { bsonType: "string" }
          }
        },
        created_at: { bsonType: "date" },
        updated_at: { bsonType: ["date", "null"] }
      }
    }
  }
});

db.createCollection("auth_tokens", {
  validator: {
    $jsonSchema: {
      bsonType: "object",
      required: ["user_id", "token", "created_at"],
      properties: {
        user_id: { bsonType: "int" },
        token: { bsonType: "string", minLength: 8 },
        created_at: { bsonType: "date" },
        expires_at: { bsonType: ["date", "null"] }
      }
    }
  }
});

db.createCollection("counters");

db.users.createIndex({ id: 1 }, { unique: true });
db.users.createIndex({ login: 1 }, { unique: true });
db.users.createIndex({ first_name: "text", last_name: "text" });

db.hotels.createIndex({ id: 1 }, { unique: true });
db.hotels.createIndex({ city: 1 });
db.hotels.createIndex({ title: 1, city: 1, address: 1 }, { unique: true });

db.bookings.createIndex({ id: 1 }, { unique: true });
db.bookings.createIndex({ user_id: 1, status: 1 });
db.bookings.createIndex({ hotel_id: 1, date_from: 1, date_to: 1 });
db.bookings.createIndex({ "hotel.city": 1, status: 1 });

db.auth_tokens.createIndex({ token: 1 }, { unique: true });
db.auth_tokens.createIndex({ user_id: 1 });
