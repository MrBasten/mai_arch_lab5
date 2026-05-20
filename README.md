# Система бронирования отелей - кеширование и rate limiting

Лабораторная работа посвящена оптимизации производительности REST API. В MongoDB-версию сервиса добавлены response cache для частых GET-запросов и rate limiting для списка отелей.

Подробное проектирование находится в [`performance_design.md`](./performance_design.md).

## Запуск

```bash
docker compose up --build
```

Сервисы:

- API: `http://localhost:8083`
- MongoDB: `mongodb://localhost:27019/booking_mongo`

Чистый перезапуск:

```bash
docker compose down -v
docker compose up --build
```
## Стек

- **C++17 + Yandex Userver** - REST API.
- **MongoDB** - основное хранилище.
- **In-memory cache** - кеш внутри процесса API.
- **Fixed window rate limit** - ограничение запросов по клиентскому ключу.
- **Docker Compose** - запуск API и MongoDB.

## Состав работы

- кеширование `GET /api/v1/users`;
- кеширование `GET /api/v1/hotels`;
- инвалидация кеша при создании пользователя и отеля;
- rate limiting для `GET /api/v1/hotels`;
- статистика кеша через `/api/v1/cache/stats`.

## Кеширование

В ответах кешируемых endpoint-ов есть заголовок:

```http
X-Cache: HIT
```

или:

```http
X-Cache: MISS
```

Инвалидация:

- `POST /api/v1/auth/register` очищает кеш пользовательских запросов.
- `POST /api/v1/hotels` очищает кеш запросов по отелям.

## Rate limiting

`GET /api/v1/hotels` ограничен 20 запросами в минуту на client key.

Ключ берется из:

```http
X-Client-Id: demo-client
```

При превышении лимита API возвращает:

```http
HTTP/1.1 429 Too Many Requests
X-RateLimit-Limit: 20
X-RateLimit-Remaining: 0
X-RateLimit-Reset: <seconds>
```

## Тесты

```bash
sh tests/full_flow.sh
sh tests/cache_rate_limit.sh
```

Из docker-сети:

```bash
docker run --rm --network lab_5_default -e HOST=http://api:8080 -v "${PWD}/tests:/tests" curlimages/curl:8.11.1 sh /tests/full_flow.sh
docker run --rm --network lab_5_default -e HOST=http://api:8080 -v "${PWD}/tests:/tests" curlimages/curl:8.11.1 sh /tests/cache_rate_limit.sh
```

## Примеры запросов

Кеш:

```bash
curl -i "http://localhost:8083/api/v1/hotels?city=Moscow"
curl -i "http://localhost:8083/api/v1/hotels?city=Moscow"
curl http://localhost:8083/api/v1/cache/stats
```

Rate limit:

```bash
for i in $(seq 1 21); do
  curl -i -H "X-Client-Id: demo-limit" "http://localhost:8083/api/v1/hotels?city=Sochi"
done
```

## Файлы

- `src/main.cpp` - API, кеш и rate limiter.
- `performance_design.md` - стратегия кеширования, лимиты и метрики.
- `schema.js`, `data.js`, `queries.js`, `aggregations.js` - MongoDB-часть.
- `docker-compose.yaml` - запуск API и MongoDB.
- `tests/full_flow.sh` - базовый сценарий API.
- `tests/cache_rate_limit.sh` - проверка кеша и rate limit.

