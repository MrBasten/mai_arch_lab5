#!/bin/sh
set -eu

HOST="${HOST:-http://localhost:8083}"
STAMP="$(date +%s)"
LOGIN="cache_user_$STAMP"
CITY="CacheCity$STAMP"

headers_of() {
  curl -sS -D - -o /tmp/lab5_body.txt "$@"
}

echo "1. prepare data"
USER_JSON="$(curl -sS -X POST "$HOST/api/v1/auth/register" \
  -H "Content-Type: application/json" \
  -d "{\"login\":\"$LOGIN\",\"password\":\"pass\",\"first_name\":\"Cache\",\"last_name\":\"User\"}")"
echo "$USER_JSON" | grep -q "$LOGIN"

TOKEN="$(curl -sS -X POST "$HOST/api/v1/auth/login" \
  -H "Content-Type: application/json" \
  -d "{\"login\":\"$LOGIN\",\"password\":\"pass\"}" \
  | sed -n 's/.*"token":"\([^"]*\)".*/\1/p')"
test -n "$TOKEN"

curl -sS -X POST "$HOST/api/v1/hotels" \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d "{\"title\":\"Cache Hotel $STAMP\",\"city\":\"$CITY\",\"address\":\"Cache street\",\"rooms\":5}" \
  | grep -q "$CITY"

echo "2. hotels cache miss"
HOTELS_HEADERS="$(headers_of -H "X-Client-Id: cache-$STAMP" "$HOST/api/v1/hotels?city=$CITY")"
echo "$HOTELS_HEADERS" | grep -qi '^X-Cache: MISS'
grep -q "$CITY" /tmp/lab5_body.txt

echo "3. hotels cache hit"
HOTELS_HEADERS="$(headers_of -H "X-Client-Id: cache-$STAMP" "$HOST/api/v1/hotels?city=$CITY")"
echo "$HOTELS_HEADERS" | grep -qi '^X-Cache: HIT'
echo "$HOTELS_HEADERS" | grep -qi '^X-RateLimit-Limit: 20'

echo "4. users cache miss"
USERS_HEADERS="$(headers_of "$HOST/api/v1/users?login=$LOGIN")"
echo "$USERS_HEADERS" | grep -qi '^X-Cache: MISS'
grep -q "$LOGIN" /tmp/lab5_body.txt

echo "5. users cache hit"
USERS_HEADERS="$(headers_of "$HOST/api/v1/users?login=$LOGIN")"
echo "$USERS_HEADERS" | grep -qi '^X-Cache: HIT'

echo "6. users cache invalidation after register"
curl -sS -X POST "$HOST/api/v1/auth/register" \
  -H "Content-Type: application/json" \
  -d "{\"login\":\"cache_user_extra_$STAMP\",\"password\":\"pass\",\"first_name\":\"Cache\",\"last_name\":\"Extra\"}" \
  | grep -q "cache_user_extra_$STAMP"
USERS_HEADERS="$(headers_of "$HOST/api/v1/users?login=$LOGIN")"
echo "$USERS_HEADERS" | grep -qi '^X-Cache: MISS'

echo "7. rate limit"
STATUS="200"
for i in $(seq 1 21); do
  STATUS="$(curl -sS -o /tmp/lab5_limit_body.txt -w "%{http_code}" \
    -H "X-Client-Id: limit-$STAMP" "$HOST/api/v1/hotels?city=Sochi")"
done
test "$STATUS" = "429"
grep -q "rate limit exceeded" /tmp/lab5_limit_body.txt

echo "8. cache stats"
curl -sS "$HOST/api/v1/cache/stats" | grep -q '"hits"'

echo "lab_5 cache and rate limit checks passed"
