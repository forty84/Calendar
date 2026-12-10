#include "daypick/infrastructure/database/sqlite_database.h"

#include <sqlite3.h>

#include <filesystem>
#include <utility>

namespace daypick::infrastructure {
namespace {

void executeSql(sqlite3* connection, const char* sql) {
    char* errorMessage = nullptr;
    const int result = sqlite3_exec(connection, sql, nullptr, nullptr, &errorMessage);

    if (result != SQLITE_OK) {
        std::string message = errorMessage != nullptr
                                  ? errorMessage
                                  : sqlite3_errmsg(connection);
        sqlite3_free(errorMessage);
        throw DatabaseError("SQLite error: " + message);
    }
}


bool hasColumn(sqlite3* connection, const char* tableName, const char* columnName) {
    const std::string sql = std::string("PRAGMA table_info(") + tableName + ")";
    sqlite3_stmt* statement = nullptr;
    const int prepareResult = sqlite3_prepare_v2(connection, sql.c_str(), -1, &statement, nullptr);
    if (prepareResult != SQLITE_OK) {
        throw DatabaseError("Cannot inspect SQLite table schema: " +
                            std::string(sqlite3_errmsg(connection)));
    }

    bool found = false;
    int stepResult = SQLITE_ROW;
    while ((stepResult = sqlite3_step(statement)) == SQLITE_ROW) {
        const auto* name = sqlite3_column_text(statement, 1);
        if (name != nullptr &&
            std::string(reinterpret_cast<const char*>(name)) == columnName) {
            found = true;
            break;
        }
    }

    sqlite3_finalize(statement);
    if (stepResult != SQLITE_DONE && stepResult != SQLITE_ROW) {
        throw DatabaseError("Cannot read SQLite table schema: " +
                            std::string(sqlite3_errmsg(connection)));
    }
    return found;
}

} // namespace

SqliteDatabase::SqliteDatabase(const std::string& databasePath)
    : path_(databasePath) {
    if (databasePath.empty()) {
        throw DatabaseError("Database path must not be empty");
    }

    if (databasePath != ":memory:") {
        const std::filesystem::path filePath(databasePath);
        const auto parentPath = filePath.parent_path();
        if (!parentPath.empty()) {
            std::error_code error;
            std::filesystem::create_directories(parentPath, error);
            if (error) {
                throw DatabaseError("Cannot create database directory: " + error.message());
            }
        }
    }

    const int result = sqlite3_open_v2(databasePath.c_str(),
                                       &connection_,
                                       SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE |
                                           SQLITE_OPEN_FULLMUTEX,
                                       nullptr);
    if (result != SQLITE_OK) {
        const std::string message = connection_ != nullptr
                                        ? sqlite3_errmsg(connection_)
                                        : "unknown SQLite error";
        if (connection_ != nullptr) {
            sqlite3_close(connection_);
            connection_ = nullptr;
        }
        throw DatabaseError("Cannot open database: " + message);
    }

    sqlite3_busy_timeout(connection_, 5000);

    try {
        executeSql(connection_, "PRAGMA foreign_keys = ON;");
        initializeSchema();
    } catch (...) {
        sqlite3_close(connection_);
        connection_ = nullptr;
        throw;
    }
}

SqliteDatabase::~SqliteDatabase() {
    if (connection_ != nullptr) {
        sqlite3_close(connection_);
    }
}

SqliteDatabase::SqliteDatabase(SqliteDatabase&& other) noexcept
    : connection_(std::exchange(other.connection_, nullptr)),
      path_(std::move(other.path_)) {}

SqliteDatabase& SqliteDatabase::operator=(SqliteDatabase&& other) noexcept {
    if (this == &other) {
        return *this;
    }

    if (connection_ != nullptr) {
        sqlite3_close(connection_);
    }

    connection_ = std::exchange(other.connection_, nullptr);
    path_ = std::move(other.path_);
    return *this;
}

sqlite3* SqliteDatabase::connection() const noexcept {
    return connection_;
}

const std::string& SqliteDatabase::path() const noexcept {
    return path_;
}

void SqliteDatabase::initializeSchema() {
    executeSql(connection_, R"sql(
        CREATE TABLE IF NOT EXISTS events (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            title TEXT NOT NULL CHECK(length(trim(title)) BETWEEN 1 AND 120),
            description TEXT NOT NULL DEFAULT '' CHECK(length(description) <= 2000),
            start_datetime TEXT NOT NULL,
            end_datetime TEXT NOT NULL CHECK(end_datetime > start_datetime),
            all_day INTEGER NOT NULL DEFAULT 0 CHECK(all_day IN (0, 1)),
            location TEXT NOT NULL DEFAULT '' CHECK(length(location) <= 160),
            color TEXT NOT NULL DEFAULT '#4F7CAC'
                CHECK(length(color) = 7 AND substr(color, 1, 1) = '#'),
            reminders_enabled INTEGER NOT NULL DEFAULT 1 CHECK(reminders_enabled IN (0, 1))
        );

        CREATE INDEX IF NOT EXISTS idx_events_start_datetime
            ON events(start_datetime);

        CREATE INDEX IF NOT EXISTS idx_events_end_datetime
            ON events(end_datetime);

        CREATE TABLE IF NOT EXISTS user_settings (
            id INTEGER PRIMARY KEY CHECK(id = 1),
            city TEXT NOT NULL DEFAULT '' CHECK(length(city) <= 100),
            zodiac_sign TEXT NOT NULL DEFAULT '' CHECK(zodiac_sign IN (
                '', 'aries', 'taurus', 'gemini', 'cancer', 'leo', 'virgo',
                'libra', 'scorpio', 'sagittarius', 'capricorn', 'aquarius', 'pisces'
            )),
            preferred_monday INTEGER NOT NULL DEFAULT 1 CHECK(preferred_monday IN (0, 1)),
            preferred_tuesday INTEGER NOT NULL DEFAULT 1 CHECK(preferred_tuesday IN (0, 1)),
            preferred_wednesday INTEGER NOT NULL DEFAULT 1 CHECK(preferred_wednesday IN (0, 1)),
            preferred_thursday INTEGER NOT NULL DEFAULT 1 CHECK(preferred_thursday IN (0, 1)),
            preferred_friday INTEGER NOT NULL DEFAULT 1 CHECK(preferred_friday IN (0, 1)),
            preferred_saturday INTEGER NOT NULL DEFAULT 1 CHECK(preferred_saturday IN (0, 1)),
            preferred_sunday INTEGER NOT NULL DEFAULT 1 CHECK(preferred_sunday IN (0, 1))
        );

        INSERT OR IGNORE INTO user_settings (id) VALUES (1);

        CREATE TABLE IF NOT EXISTS event_reminder_deliveries (
            event_id INTEGER NOT NULL,
            event_start TEXT NOT NULL,
            reminder_type TEXT NOT NULL CHECK(reminder_type IN (
                'day_before', 'hour_before', 'at_start'
            )),
            delivered_at TEXT NOT NULL,
            PRIMARY KEY (event_id, event_start, reminder_type),
            FOREIGN KEY (event_id) REFERENCES events(id) ON DELETE CASCADE
        );

       CREATE TABLE IF NOT EXISTS astrology_api_usage (
           usage_month TEXT PRIMARY KEY CHECK(length(usage_month) = 7),
           request_count INTEGER NOT NULL DEFAULT 0 CHECK(request_count >= 0)
       );

       CREATE TABLE IF NOT EXISTS custom_activity_profiles (
           id INTEGER PRIMARY KEY AUTOINCREMENT,
           name TEXT NOT NULL UNIQUE COLLATE NOCASE
               CHECK(length(trim(name)) BETWEEN 2 AND 60)
       );

       CREATE TABLE IF NOT EXISTS custom_activity_profile_criteria (
           profile_id INTEGER NOT NULL REFERENCES custom_activity_profiles(id) ON DELETE CASCADE,
           criterion_id TEXT NOT NULL CHECK(criterion_id IN (
               'temperature', 'precipitation', 'wind', 'cloud_cover'
           )),
           enabled INTEGER NOT NULL CHECK(enabled IN (0, 1)),
           weight REAL NOT NULL CHECK(weight >= 0.0 AND weight <= 1.0),
           comfort_min REAL NOT NULL,
           comfort_max REAL NOT NULL,
           hard_min REAL NOT NULL,
           hard_max REAL NOT NULL,
           detailed_forecast_limit REAL NOT NULL,
           long_range_limit REAL NOT NULL,
           historical_wet_day_frequency_limit_percent REAL NOT NULL DEFAULT 100.0
               CHECK(historical_wet_day_frequency_limit_percent >= 0.0 AND
                     historical_wet_day_frequency_limit_percent <= 100.0),
           PRIMARY KEY(profile_id, criterion_id)
       );
    )sql");

    // Older DayPick databases do not have this column. Add it with reminders
    // enabled so existing events receive the new default behaviour.
    if (!hasColumn(connection_, "events", "reminders_enabled")) {
        executeSql(connection_, R"sql(
            ALTER TABLE events
            ADD COLUMN reminders_enabled INTEGER NOT NULL DEFAULT 1
                CHECK(reminders_enabled IN (0, 1));
        )sql");
    }
}

} // namespace daypick::infrastructure
