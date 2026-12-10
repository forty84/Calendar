#include "daypick/infrastructure/repositories/sqlite_user_settings_repository.h"

#include <sqlite3.h>

#include <array>
#include <stdexcept>
#include <string>

namespace daypick::infrastructure {
namespace {

class Statement {
public:
    Statement(sqlite3* connection, const char* sql) : connection_(connection) {
        if (sqlite3_prepare_v2(connection_, sql, -1, &statement_, nullptr) != SQLITE_OK) {
            throw DatabaseError("SQLite prepare failed: " + std::string(sqlite3_errmsg(connection_)));
        }
    }

    ~Statement() {
        if (statement_ != nullptr) {
            sqlite3_finalize(statement_);
        }
    }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void bindText(int index, const std::string& value) {
        if (sqlite3_bind_text(statement_, index, value.c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK) {
            throw DatabaseError("SQLite bind failed: " + std::string(sqlite3_errmsg(connection_)));
        }
    }

    void bindBoolean(int index, bool value) {
        if (sqlite3_bind_int(statement_, index, value ? 1 : 0) != SQLITE_OK) {
            throw DatabaseError("SQLite bind failed: " + std::string(sqlite3_errmsg(connection_)));
        }
    }

    int step() {
        const int result = sqlite3_step(statement_);
        if (result != SQLITE_ROW && result != SQLITE_DONE) {
            throw DatabaseError("SQLite query failed: " + std::string(sqlite3_errmsg(connection_)));
        }
        return result;
    }

    sqlite3_stmt* get() const noexcept { return statement_; }

private:
    sqlite3* connection_;
    sqlite3_stmt* statement_{nullptr};
};

std::string readText(sqlite3_stmt* statement, int column) {
    const auto* value = sqlite3_column_text(statement, column);
    return value == nullptr ? std::string{} : reinterpret_cast<const char*>(value);
}

void validateSettings(const domain::UserSettings& settings) {
    std::string error;
    if (!settings.isValid(&error)) {
        throw std::invalid_argument(error);
    }
}

} // namespace

SqliteUserSettingsRepository::SqliteUserSettingsRepository(SqliteDatabase& database)
    : database_(database) {}

domain::UserSettings SqliteUserSettingsRepository::get() const {
    Statement statement(database_.connection(), R"sql(
        SELECT city, zodiac_sign,
               preferred_monday, preferred_tuesday, preferred_wednesday,
               preferred_thursday, preferred_friday, preferred_saturday, preferred_sunday
        FROM user_settings WHERE id = 1
    )sql");

    if (statement.step() != SQLITE_ROW) {
        return domain::UserSettings{};
    }

    std::array<bool, 7> weekdays{};
    for (int index = 0; index < 7; ++index) {
        weekdays[static_cast<std::size_t>(index)] =
            sqlite3_column_int(statement.get(), index + 2) != 0;
    }

    return domain::UserSettings{readText(statement.get(), 0),
                                 readText(statement.get(), 1), weekdays};
}

void SqliteUserSettingsRepository::save(const domain::UserSettings& settings) {
    validateSettings(settings);

    Statement statement(database_.connection(), R"sql(
        INSERT INTO user_settings (
            id, city, zodiac_sign,
            preferred_monday, preferred_tuesday, preferred_wednesday,
            preferred_thursday, preferred_friday, preferred_saturday, preferred_sunday
        ) VALUES (1, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        ON CONFLICT(id) DO UPDATE SET
            city = excluded.city,
            zodiac_sign = excluded.zodiac_sign,
            preferred_monday = excluded.preferred_monday,
            preferred_tuesday = excluded.preferred_tuesday,
            preferred_wednesday = excluded.preferred_wednesday,
            preferred_thursday = excluded.preferred_thursday,
            preferred_friday = excluded.preferred_friday,
            preferred_saturday = excluded.preferred_saturday,
            preferred_sunday = excluded.preferred_sunday
    )sql");

    statement.bindText(1, settings.city());
    statement.bindText(2, settings.zodiacSign());
    for (int index = 0; index < 7; ++index) {
        statement.bindBoolean(index + 3,
                              settings.preferredWeekdays()[static_cast<std::size_t>(index)]);
    }
    statement.step();
}

} // namespace daypick::infrastructure
