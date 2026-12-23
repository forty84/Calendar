# HTTP API DayPick

## 1. Общие сведения

Базовый адрес по умолчанию: `http://127.0.0.1:8080`. Сервер слушает loopback-интерфейс. Тела запросов/ответов JSON используют UTF-8. Для дат без времени используется `YYYY-MM-DD`, для событий — локальный формат `YYYY-MM-DDTHH:MM`.

## 2. Формат ошибки

```json
{
  "error": {
    "code": "validation_error",
    "message": "Время окончания должно быть позже времени начала"
  }
}
```

## 3. Служебные маршруты

### `GET /`

Возвращает главную HTML-страницу интерфейса `web/index.html`.

### `GET /api/health`

Возвращает:

```json
{"status":"ok","application":"DayPick"}
```

## 4. События календаря

### `GET /api/events?from=YYYY-MM-DDTHH:MM&to=YYYY-MM-DDTHH:MM`

Оба параметра обязательны. Возвращается массив событий, пересекающих полуоткрытый интервал `[from, to)`. `to` должен быть позже `from`.

### `GET /api/events/{id}`

Возвращает событие по положительному целому ID; если события нет, код `404 event_not_found`.

### `POST /api/events`

Создаёт событие, возвращает `201 Created` и объект с назначенным сервером `id`.

```json
{
  "title": "Встреча",
  "description": "Обсуждение проекта",
  "start": "2026-12-15T10:00",
  "end": "2026-12-15T11:00",
  "allDay": false,
  "location": "Аудитория 12",
  "color": "#4F7CAC",
  "remindersEnabled": true
}
```

Обязательны `title`, `start`, `end`. Необязательные поля: `description` (по умолчанию пустая строка), `allDay` (false), `location` (пустая строка), `color` (`#4F7CAC`), `remindersEnabled` (true). Название — 1–120 символов после trim; description — до 2000; location — до 160; color — `#RRGGBB`; окончание позже начала.

### `PUT /api/events/{id}`

Полностью обновляет изменяемые поля события. ID определяется URL, а не телом запроса. Поля `title`, `start`, `end` должны быть переданы снова; необязательные поля получают свои defaults при отсутствии.

### `DELETE /api/events/{id}`

Удаляет событие, возвращает `204 No Content`. История отправленных уведомлений удаляется каскадно по foreign key.

## 5. Настройки

### `GET /api/settings`

Возвращает `city`, `zodiacSign` и объект `preferredWeekdays`.

### `PUT /api/settings`

Полная замена настроек. Необходимы `city`, `zodiacSign` и все семь boolean-полей weekday:

```json
{
  "city": "London",
  "zodiacSign": "scorpio",
  "preferredWeekdays": {
    "monday": true,
    "tuesday": true,
    "wednesday": true,
    "thursday": true,
    "friday": true,
    "saturday": false,
    "sunday": false
  }
}
```

Пустой город и пустой знак разрешены. Непустой знак — один из `aries`, `taurus`, `gemini`, `cancer`, `leo`, `virgo`, `libra`, `scorpio`, `sagittarius`, `capricorn`, `aquarius`, `pisces`.

## 6. Погода

### `GET /api/weather/cities?name=London&limit=5`

Поиск через Open-Meteo Geocoding API. `name` обязателен (не менее двух символов). `limit` — от 1 до 10, default 5. Ответ — массив объектов с `id`, `name`, `country`, `countryCode`, `admin1`, `displayName`, `latitude`, `longitude`, `timezone`.

Рекомендуется сохранять выбранные координаты/timezone, а не повторно разрешать только неоднозначное название города.

### `GET /api/weather/forecast?city=London&days=7`

Возвращает объект `city`, текущие условия `current` и массив дневных данных `days`.

- `days` — 1–16, по умолчанию 7.
- `city` — необязательное название; если отсутствует, используется сохранённый город.
- Можно передать `latitude` и `longitude` вместе; по отдельности они не допускаются.
- Дополнительные метаданные выбранного места: `timezone`, `country`, `admin1`.

Дневные поля включают дату, WMO weather code/описание, min/max temperature, max precipitation probability, precipitation sum, max wind, `cloudCoverNightMean`, sunrise и sunset. Отсутствующие измерения возвращаются как JSON `null`.

Этот маршрут обслуживает подробный forecast (до 16 дней). Дальние горизонты используются Recommendation Engine внутри `WeatherOutlookService`; отдельный HTTP GET для полного Weather Outlook в текущем API не зарегистрирован.

## 7. Гороскоп

### `GET /api/horoscope/signs`

Возвращает 12 знаков зодиака с lowercase ID и русским названием.

### `GET /api/horoscope?sign=scorpio&date=2026-12-15`

`sign` необязателен — по умолчанию берётся `zodiacSign` из настроек. `date` необязательна — используется текущая локальная дата сервера. Дата должна быть существующей календарной датой `YYYY-MM-DD`. DayPick поддерживает русский язык.

Активный upstream endpoint:

`POST https://api.astrology-api.io/api/v3/horoscope/sign/daily/text`

Ключ передаётся сервером через `Authorization: Bearer ...` из `ASTROLOGY_API_KEY`. Браузер не получает API key. Ответ DayPick содержит `sign`, `date`, `text`, optional `sections`, `source`, `model`, `language`, `disclaimer`, `attribution`, `stale`, `textDate` и `fallbackReason`. Отсутствующие structured sections могут быть `null`, при этом полный `text` остаётся доступным.

Свежий успешный ответ кэшируется в памяти на 20 часов; stale ответ — на 5 минут. SQLite-счётчик резервирует до 50 запросов на календарный месяц. Cache hit не расходует новую попытку; попытка резервируется перед обращением к провайдеру, поэтому timeout тоже может учитываться.

## 8. Пользовательские активности

Эти маршруты регистрируются в production `main.cpp`.

### `GET /api/activities`

Возвращает объект:
- `activities` — пять встроенных профилей и сохранённые пользовательские;
- `criteriaCatalog` — 16 пунктов: 4 с `supported=true` и 12 с `supported=false`.

Встроенные профили (`picnic`, `walk`, `cycling`, `running`, `outdoor_meeting`) read-only.

### `POST /api/activities`

Создаёт пользовательский профиль. ID назначается сервером (например, `custom_1`), `builtIn=false`. Не передавайте `id` и `builtIn`.

Тело имеет `name` и объект `criteria` с четырьмя обязательными объектами `temperature`, `precipitation`, `wind`, `cloud_cover`. В каждом объекте обязательны:

- `enabled` (boolean);
- `weightPercent` (0–100);
- `comfortMin`, `comfortMax`, `hardMin`, `hardMax` (числа);
- `detailedForecastLimit`, `longRangeLimit`, `historicalWetDayFrequencyLimitPercent` (числа).

Сумма весов включённых критериев — ровно 100; выключенный критерий имеет вес 0. Имя профиля — 2–60 символов без крайних пробелов. Все четыре supported criteria должны присутствовать, даже если отключены.

Пример структуры запроса (значения порогов являются примером конфигурации, а не универсальными рекомендациями):

```json
{
  "name": "Фотосессия",
  "criteria": {
    "temperature": {
      "enabled": true, "weightPercent": 40,
      "comfortMin": 15, "comfortMax": 25, "hardMin": 5, "hardMax": 35,
      "detailedForecastLimit": 0, "longRangeLimit": 0,
      "historicalWetDayFrequencyLimitPercent": 100
    },
    "precipitation": {
      "enabled": true, "weightPercent": 30,
      "comfortMin": 0, "comfortMax": 0, "hardMin": 0, "hardMax": 0,
      "detailedForecastLimit": 30, "longRangeLimit": 2,
      "historicalWetDayFrequencyLimitPercent": 30
    },
    "wind": {
      "enabled": true, "weightPercent": 20,
      "comfortMin": 0, "comfortMax": 15, "hardMin": 0, "hardMax": 40,
      "detailedForecastLimit": 0, "longRangeLimit": 0,
      "historicalWetDayFrequencyLimitPercent": 100
    },
    "cloud_cover": {
      "enabled": true, "weightPercent": 10,
      "comfortMin": 0, "comfortMax": 30, "hardMin": 0, "hardMax": 80,
      "detailedForecastLimit": 0, "longRangeLimit": 0,
      "historicalWetDayFrequencyLimitPercent": 100
    }
  }
}
```

### `PUT /api/activities/{custom_id}`

Обновляет существующий пользовательский профиль по ID `custom_<positive integer>`. Built-in profiles обновлять нельзя. Если профиль не найден, возвращается `404 activity_not_found`.

### `DELETE /api/activities/{custom_id}`

Удаляет пользовательский профиль. Criteria rows удаляются каскадно. Удаление built-in profile недоступно.

## 9. Подбор даты

### `POST /api/recommendations`

Тело:

```json
{
  "activity": "picnic",
  "from": "2026-12-15",
  "to": "2026-12-28",
  "limit": 5
}
```

- `activity` — ID встроенного (`picnic`, `walk`, `cycling`, `running`, `outdoor_meeting`) либо сохранённого custom profile (`custom_1` и т. п.);
- `from`, `to` — существующие даты `YYYY-MM-DD`, `from` не в прошлом, `to` не раньше `from`;
- включительно не более 366 дней;
- `limit` — целое число 1–10, по умолчанию 5.

Ответ содержит `activity`, `activityName`, `period`, `city`, `scoreMeaning`, `hasDatesMeetingHardLimits`, `recommendations`, `warnings`.

Каждая рекомендация содержит:
- `date`, `weekday`, `score` и `weatherScore` (число или `null`);
- `preferredWeekday`, `meetsHardWeatherLimits` (`true`, `false` или `null`);
- `weights` для погоды и дня недели;
- `weatherSource`, `weatherSourceDescription`;
- `factors` с ID, `value`, `unit`, `score`, `weightPercent` и объяснением;
- `explanations`, `warnings`;
- `horoscope` (объект либо `null`).

Гороскоп включается максимум для трёх лучших возвращаемых результатов, если знак задан. Он не участвует в числовой оценке. Итоговый score — эвристическая оценка пригодности, а не вероятность хорошей погоды и не точность прогноза. Даты, которые не прошли hard limits, нельзя считать подходящими только из-за числа score.

### Правила score

Погодная часть — взвешенное среднее включённых факторов, для которых реально доступно значение. Недостающий фактор остаётся `null`, исключается из среднего и добавляет предупреждение.

Вес погоды/weekday зависит от источника: Detailed 80/20, Seasonal 70/30, CMIP6 60/40, Historical 50/50. Предпочтительный день недели получает 100 баллов, непредпочтительный — 60. Значение `meetsHardWeatherLimits=null` используется, если данных недостаточно или фактор является приближённым и не позволяет сделать вывод о всём жёстком ограничении.

### Особая семантика облачности

- Detailed: hourly local-night mean от sunset до следующего sunrise; допускает soft score и hard limit check при достаточных данных.
- Seasonal EC46/SEAS5: approximate 6-hour sample около 18:00; влияет только на soft score, не подтверждает/не опровергает весь ночной hard limit.
- CMIP6: daily `cloud_cover_mean` не используется как ночной показатель; night cloud factor остаётся unknown.
- Historical ERA5: hourly local-night mean для baseline 1991–2020; historical climate normal, не прогноз выбранной даты.

## 10. HTTP status codes и основные ошибки

| HTTP | Значение / пример code |
|---:|---|
| 200 | Успех |
| 201 | Создание ресурса |
| 204 | Успешное удаление без тела |
| 400 | Неверный запрос: `invalid_json`, `invalid_request`, `validation_error`, `invalid_recommendation_limit`, `invalid_forecast_days`, `invalid_horoscope_date` и др. |
| 404 | Ресурс не найден: `event_not_found`, `activity_not_found`, `city_not_found`; неизвестный route — `route_not_found` |
| 429 | Квота Astrology API исчерпана: `horoscope_monthly_limit_reached` |
| 502 | Ошибка внешнего provider: `weather_provider_error`, `horoscope_provider_error` |
| 500 | Внутренняя ошибка: `internal_error` |
