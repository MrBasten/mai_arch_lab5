db = db.getSiblingDB("booking_mongo");

print("Active bookings by city");
printjson(db.bookings.aggregate([
  { $match: { status: "active" } },
  { $group: { _id: "$hotel.city", bookings_count: { $sum: 1 } } },
  { $sort: { bookings_count: -1, _id: 1 } }
]).toArray());

print("Top hotels by bookings with lookup");
printjson(db.bookings.aggregate([
  { $match: { status: { $in: ["active", "cancelled"] } } },
  { $group: { _id: "$hotel_id", bookings_count: { $sum: 1 } } },
  { $lookup: { from: "hotels", localField: "_id", foreignField: "id", as: "hotel" } },
  { $unwind: "$hotel" },
  { $sort: { bookings_count: -1, "hotel.title": 1 } },
  { $project: { _id: 0, hotel_id: "$_id", title: "$hotel.title", city: "$hotel.city", bookings_count: 1 } }
]).toArray());
