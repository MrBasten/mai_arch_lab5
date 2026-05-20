db = db.getSiblingDB("booking_mongo");

db.users.insertMany([
  { id: 1, login: "ivan", password_hash: "pass1", first_name: "Ivan", last_name: "Petrov", email: "ivan@example.com", phone: "+79000000001", created_at: new Date() },
  { id: 2, login: "anna", password_hash: "pass2", first_name: "Anna", last_name: "Sidorova", email: "anna@example.com", phone: "+79000000002", created_at: new Date() },
  { id: 3, login: "pavel", password_hash: "pass3", first_name: "Pavel", last_name: "Smirnov", email: "pavel@example.com", phone: "+79000000003", created_at: new Date() },
  { id: 4, login: "elena", password_hash: "pass4", first_name: "Elena", last_name: "Volkova", email: "elena@example.com", phone: "+79000000004", created_at: new Date() },
  { id: 5, login: "sergey", password_hash: "pass5", first_name: "Sergey", last_name: "Kuznetsov", email: "sergey@example.com", phone: "+79000000005", created_at: new Date() },
  { id: 6, login: "maria", password_hash: "pass6", first_name: "Maria", last_name: "Orlova", email: "maria@example.com", phone: "+79000000006", created_at: new Date() },
  { id: 7, login: "dmitry", password_hash: "pass7", first_name: "Dmitry", last_name: "Morozov", email: "dmitry@example.com", phone: "+79000000007", created_at: new Date() },
  { id: 8, login: "olga", password_hash: "pass8", first_name: "Olga", last_name: "Fedorova", email: "olga@example.com", phone: "+79000000008", created_at: new Date() },
  { id: 9, login: "nikita", password_hash: "pass9", first_name: "Nikita", last_name: "Pavlov", email: "nikita@example.com", phone: "+79000000009", created_at: new Date() },
  { id: 10, login: "irina", password_hash: "pass10", first_name: "Irina", last_name: "Belova", email: "irina@example.com", phone: "+79000000010", created_at: new Date() }
]);

db.hotels.insertMany([
  { id: 1, title: "Nevsky Hotel", city: "Saint Petersburg", address: "Nevsky 10", rooms: 12, created_at: new Date() },
  { id: 2, title: "Moscow Center Inn", city: "Moscow", address: "Tverskaya 15", rooms: 20, created_at: new Date() },
  { id: 3, title: "Kazan River Hotel", city: "Kazan", address: "Baumana 7", rooms: 18, created_at: new Date() },
  { id: 4, title: "Sochi Sea View", city: "Sochi", address: "Morskaya 3", rooms: 30, created_at: new Date() },
  { id: 5, title: "Yekaterinburg Plaza", city: "Yekaterinburg", address: "Lenina 22", rooms: 16, created_at: new Date() },
  { id: 6, title: "Novosibirsk Comfort", city: "Novosibirsk", address: "Krasny 45", rooms: 14, created_at: new Date() },
  { id: 7, title: "Vladivostok Harbor", city: "Vladivostok", address: "Svetlanskaya 9", rooms: 11, created_at: new Date() },
  { id: 8, title: "Kaliningrad Old Town", city: "Kaliningrad", address: "Kanta 4", rooms: 9, created_at: new Date() },
  { id: 9, title: "Rostov Don Hotel", city: "Rostov-on-Don", address: "Bolshaya Sadovaya 18", rooms: 15, created_at: new Date() },
  { id: 10, title: "Samara Volga Stay", city: "Samara", address: "Volzhsky 2", rooms: 13, created_at: new Date() }
]);

const users = db.users.find().toArray();
const hotels = db.hotels.find().toArray();
const userShort = (u) => ({ id: u.id, login: u.login, full_name: `${u.first_name} ${u.last_name}` });
const hotelShort = (h) => ({ id: h.id, title: h.title, city: h.city });

db.bookings.insertMany([
  { id: 1, user_id: 1, hotel_id: 1, date_from: "2026-06-01", date_to: "2026-06-04", status: "active", user: userShort(users[0]), hotel: hotelShort(hotels[0]), created_at: new Date() },
  { id: 2, user_id: 2, hotel_id: 2, date_from: "2026-06-05", date_to: "2026-06-08", status: "active", user: userShort(users[1]), hotel: hotelShort(hotels[1]), created_at: new Date() },
  { id: 3, user_id: 3, hotel_id: 3, date_from: "2026-07-01", date_to: "2026-07-02", status: "cancelled", user: userShort(users[2]), hotel: hotelShort(hotels[2]), created_at: new Date(), updated_at: new Date() },
  { id: 4, user_id: 4, hotel_id: 4, date_from: "2026-07-10", date_to: "2026-07-16", status: "active", user: userShort(users[3]), hotel: hotelShort(hotels[3]), created_at: new Date() },
  { id: 5, user_id: 5, hotel_id: 5, date_from: "2026-08-02", date_to: "2026-08-06", status: "active", user: userShort(users[4]), hotel: hotelShort(hotels[4]), created_at: new Date() },
  { id: 6, user_id: 6, hotel_id: 6, date_from: "2026-08-12", date_to: "2026-08-18", status: "cancelled", user: userShort(users[5]), hotel: hotelShort(hotels[5]), created_at: new Date(), updated_at: new Date() },
  { id: 7, user_id: 7, hotel_id: 7, date_from: "2026-09-01", date_to: "2026-09-05", status: "active", user: userShort(users[6]), hotel: hotelShort(hotels[6]), created_at: new Date() },
  { id: 8, user_id: 8, hotel_id: 8, date_from: "2026-09-10", date_to: "2026-09-14", status: "active", user: userShort(users[7]), hotel: hotelShort(hotels[7]), created_at: new Date() },
  { id: 9, user_id: 9, hotel_id: 9, date_from: "2026-10-03", date_to: "2026-10-07", status: "active", user: userShort(users[8]), hotel: hotelShort(hotels[8]), created_at: new Date() },
  { id: 10, user_id: 10, hotel_id: 10, date_from: "2026-10-12", date_to: "2026-10-15", status: "active", user: userShort(users[9]), hotel: hotelShort(hotels[9]), created_at: new Date() }
]);

db.counters.insertMany([
  { _id: "users", seq: 10 },
  { _id: "hotels", seq: 10 },
  { _id: "bookings", seq: 10 }
]);
