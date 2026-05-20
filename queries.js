db = db.getSiblingDB("booking_mongo");

// 1. Создать пользователя
db.users.insertOne({
  id: 101,
  login: "new_user",
  password_hash: "pass11",
  first_name: "New",
  last_name: "User",
  email: "new_user@example.com",
  phone: "+79000000111",
  created_at: new Date()
});

// 2. Найти пользователя по логину
db.users.find({ login: "ivan" });

// 3. Найти пользователей по части имени или фамилии
db.users.find({
  $or: [
    { first_name: { $regex: "pet", $options: "i" } },
    { last_name: { $regex: "pet", $options: "i" } }
  ]
});

// 4. Добавить отель
db.hotels.insertOne({
  id: 101,
  title: "Demo Hotel",
  city: "Moscow",
  address: "Arbat 1",
  rooms: 8,
  created_at: new Date()
});

// 5. Получить список отелей
db.hotels.find({}).sort({ id: 1 });

// 6. Найти отели по городу
db.hotels.find({ city: "Moscow" }).sort({ title: 1 });

// 7. Создать бронирование
const user = db.users.findOne({ id: 1 });
const hotel = db.hotels.findOne({ id: 1 });
db.bookings.insertOne({
  id: 101,
  user_id: user.id,
  hotel_id: hotel.id,
  date_from: "2026-11-01",
  date_to: "2026-11-05",
  status: "active",
  user: { id: user.id, login: user.login, full_name: `${user.first_name} ${user.last_name}` },
  hotel: { id: hotel.id, title: hotel.title, city: hotel.city },
  created_at: new Date()
});

// 8. Получить бронирования пользователя
db.bookings.find({ user_id: 1 }).sort({ date_from: -1 });

// 9. Отменить бронирование
db.bookings.updateOne(
  { id: 1 },
  { $set: { status: "cancelled", updated_at: new Date() } }
);

// Еще пара CRUD-команд для проверки update/delete
db.hotels.updateOne({ id: 101 }, { $set: { rooms: 10 } });
db.hotels.deleteOne({ id: 101 });

// Проверка планов выполнения по индексам
db.users.find({ login: "ivan" }).explain("executionStats");
db.hotels.find({ city: "Moscow" }).explain("executionStats");
db.bookings.find({ user_id: 1, status: "active" }).explain("executionStats");
