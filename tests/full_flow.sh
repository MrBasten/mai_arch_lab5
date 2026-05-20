#!/bin/sh
set -eu

HOST="${HOST:-http://localhost:8083}"
STAMP="$(date +%s)"

echo "1. register"
USER_JSON="$(curl -sS -X POST "$HOST/api/v1/auth/register" \
  -H "Content-Type: application/json" \
  -d "{\"login\":\"mongo_$STAMP\",\"password\":\"pass_$STAMP\",\"first_name\":\"Petr\",\"last_name\":\"Sokolov\",\"email\":\"mongo_$STAMP@example.com\"}")"
echo "$USER_JSON"
USER_ID="$(echo "$USER_JSON" | sed -n 's/.*"id":\([0-9][0-9]*\).*/\1/p')"
test -n "$USER_ID"

echo
echo "2. login"
LOGIN_JSON="$(curl -sS -X POST "$HOST/api/v1/auth/login" \
  -H "Content-Type: application/json" \
  -d "{\"login\":\"mongo_$STAMP\",\"password\":\"pass_$STAMP\"}")"
echo "$LOGIN_JSON"
TOKEN="$(echo "$LOGIN_JSON" | sed -n 's/.*"token":"\([^"]*\)".*/\1/p')"
test -n "$TOKEN"

echo
echo "3. create hotel"
HOTEL_JSON="$(curl -sS -X POST "$HOST/api/v1/hotels" \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d "{\"title\":\"Mongo Hotel $STAMP\",\"city\":\"Moscow\",\"address\":\"Arbat $STAMP\",\"rooms\":7}")"
echo "$HOTEL_JSON"
HOTEL_ID="$(echo "$HOTEL_JSON" | sed -n 's/.*"id":\([0-9][0-9]*\).*/\1/p')"
test -n "$HOTEL_ID"

echo
echo "4. search users and hotels"
curl -sS "$HOST/api/v1/users?name=Petr" | grep -q "mongo_$STAMP"
curl -sS "$HOST/api/v1/hotels?city=Moscow" | grep -q "Mongo Hotel $STAMP"

echo
echo "5. create booking"
BOOKING_JSON="$(curl -sS -X POST "$HOST/api/v1/bookings" \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d "{\"user_id\":$USER_ID,\"hotel_id\":$HOTEL_ID,\"date_from\":\"2026-12-01\",\"date_to\":\"2026-12-03\"}")"
echo "$BOOKING_JSON"
BOOKING_ID="$(echo "$BOOKING_JSON" | sed -n 's/.*"id":\([0-9][0-9]*\).*/\1/p')"
test -n "$BOOKING_ID"

echo
echo "6. user bookings"
curl -sS "$HOST/api/v1/users/$USER_ID/bookings" \
  -H "Authorization: Bearer $TOKEN" | grep -q "\"id\":$BOOKING_ID"

echo
echo "7. cancel booking"
curl -sS -X DELETE "$HOST/api/v1/bookings/$BOOKING_ID" \
  -H "Authorization: Bearer $TOKEN" | grep -q '"status":"cancelled"'

echo
echo "lab_5 full flow passed"
