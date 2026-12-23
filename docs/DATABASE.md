# Структура базы данных DayPick

## 1. Общие сведения

DayPick использует SQLite. Backend по умолчанию открывает `data/daypick.db` относительно текущей рабочей папки. Если папка ещё не существует, `SqliteDatabase` создаёт её. Включён `PRAGMA foreign_keys = ON`, busy timeout — 5 секунд.

Схема создаётся и дополняется при открытии базы через `CREATE TABLE IF NOT EXISTS`. Миграция `events.reminders_enabled` проверяет наличие столбца и добавляет его в старые базы с `DEFAULT 1`, не удаляя существующие события.

## 2. Таблицы

### `events`

| Столбец | Тип | Назначение |
|---|---|---|
| `id` | INTEGER PRIMARY KEY AUTOINCREMENT | ID события |
| `title` | TEXT NOT NULL | Название, после trim от 1 до 120 символов |
| `description` | TEXT NOT NULL DEFAULT '' | Описание, максимум 2000 символов |
| `start_datetime` | TEXT NOT NULL | Начало `YYYY-MM-DDTHH:MM` |
| `end_datetime` | TEXT NOT NULL | Окончание, позже начала |
| `all_day` | INTEGER NOT NULL DEFAULT 0 | `0` — событие с временем, `1` — на весь день |
| `location` | TEXT NOT NULL DEFAULT '' | Место, максимум 160 символов |
| `color` | TEXT NOT NULL DEFAULT '#4F7CAC' | Цвет `#RRGGBB` |
| `reminders_enabled` | INTEGER NOT NULL DEFAULT 1 | Флаг отправки напоминаний |

Индексы: `idx_events_start_datetime`, `idx_events_end_datetime`. Выборка по периоду использует пересечение полуоткрытых интервалов: `event.start < requestedEnd AND event.end > requestedStart`.

### `user_settings`

Одна строка с фиксированным `id = 1`:

- `city` — выбранный город (до 100 символов);
- `zodiac_sign` — один из 12 lowercase идентификаторов или пустая строка;
- `preferred_monday` … `preferred_sunday` — семь целочисленных boolean-значений.

При инициализации строки город и знак пустые, все дни недели включены (`1`).

### `event_reminder_deliveries`

Таблица успешных отправок системных напоминаний:

| Столбец | Назначение |
|---|---|
| `event_id` | Ссылка на событие |
| `event_start` | Значение начала события на момент отправки |
| `reminder_type` | `day_before`, `hour_before` или `at_start` |
| `delivered_at` | Локальная дата/время успешной отправки |

Составной primary key: `(event_id, event_start, reminder_type)`. Внешний ключ с `ON DELETE CASCADE` удаляет историю при удалении события. Запись создаётся после успешного показа toast; она предотвращает повторную отправку уже доставленного типа напоминания после перезапуска helper.

### `astrology_api_usage`

| Столбец | Тип | Назначение |
|---|---|---|
| `usage_month` | TEXT PRIMARY KEY | Календарный месяц `YYYY-MM` |
| `request_count` | INTEGER NOT NULL DEFAULT 0 | Число зарезервированных попыток |

`SqliteHoroscopeUsageRepository` атомарно увеличивает счётчик только пока он меньше лимита. Текущий предел в `HoroscopeService` — 50 обращений за месяц. Счётчик резервируется до внешнего запроса; неуспешная попытка/timeout тоже может учитываться, поскольку результат расходования на стороне провайдера заранее неизвестен.

### `custom_activity_profiles`

| Столбец | Тип | Назначение |
|---|---|---|
| `id` | INTEGER PRIMARY KEY AUTOINCREMENT | Числовая часть ID профиля |
| `name` | TEXT NOT NULL UNIQUE COLLATE NOCASE | Название профиля, от 2 до 60 символов |

В API идентификатор имеет вид `custom_<id>`.

### `custom_activity_profile_criteria`

Одна запись на критерий и профиль. Ключ `(profile_id, criterion_id)`, внешний ключ на профиль с `ON DELETE CASCADE`. Хранятся `enabled`, `weight` (доля от 0 до 1), комфортные и жёсткие границы, `detailed_forecast_limit`, `long_range_limit` и `historical_wet_day_frequency_limit_percent`.

Допустимые ID: `temperature`, `precipitation`, `wind`, `cloud_cover`. Профиль должен содержать все четыре настройки; сумма весов включённых критериев должна быть 1.0, выключенный критерий должен иметь `weight = 0`.

## 3. Дата и время

События хранятся как локальные значения `YYYY-MM-DDTHH:MM`, без UTC offset и без отдельного столбца часового пояса. Это сознательное ограничение локального однопользовательского приложения. Поддержка многопользовательских календарей и разных часовых поясов требует отдельного проектирования.

## 4. Безопасность хранения

Репозитории используют подготовленные SQL statements и параметры, а не вставляют пользовательские строки напрямую в SQL. Проверки выполняются в domain/service слое и дополнительно частично закреплены `CHECK`-ограничениями SQLite.

SQLite-файл содержит персональные календарные записи и настройки, поэтому его не следует включать в архив для передачи или коммитить в репозиторий. `data/` исключена из `.gitignore` для пользовательских БД и WAL/SHM-файлов.
