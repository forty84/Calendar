#include "daypick/infrastructure/repositories/sqlite_event_repository.h"

#include <sqlite3.h>

#include <stdexcept>
#include <string>
#include <utility>

namespace daypick::infrastructure {
namespace {

class Statement {
public:
    Statement(sqlite3* connection, const char* sql)
        : connection_(connection) {
        const int result = sqlite3_prepare_v2(connection_, sql, -1, &statement_, nullptr);
        if (result != SQLITE_OK) {
            throw DatabaseError("Cannot prepare SQL statement: " +
                                std::string(sqlite3_errmsg(connection_)));
        }
    }

    ~Statement() {
        if (statement_ != nullptr) {
            sqlite3_finalize(statement_);
        }
    }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    sqlite3_stmt* get() const noexcept { return statement_; }

    void bindText(int index, const std::string& value) {
        const int result = sqlite3_bind_text(statement_, index, value.c_str(),
                                             static_cast<int>(value.size()), SQLITE_TRANSIENT);
        check(result, "Cannot bind text parameter");
    }

    void bindInteger(int index, std::int64_t value) {
        check(sqlite3_bind_int64(statement_, index, value), "Cannot bind integer parameter");
    }

    void bindBoolean(int index, bool value) {
        check(sqlite3_bind_int(statement_, index, value ? 1 : 0),
              "Cannot bind boolean parameter");
    }

    int step() {
        const int result = sqlite3_step(statement_);
        if (result != SQLITE_ROW && result != SQLITE_DONE) {
            throw DatabaseError("SQLite statement failed: " +
                                std::string(sqlite3_errmsg(connection_)));
        }
        return result;
    }

private:
    void check(int result, const char* action) const {
        if (result != SQLITE_OK) {
            throw DatabaseError(std::string(action) + ": " + sqlite3_errmsg(connection_));
        }
    }

    sqlite3* connection_{nullptr};
    sqlite3_stmt* statement_{nullptr};
};

std::string columnText(sqlite3_stmt* statement, int column) {
    const auto* value = sqlite3_column_text(statement, column);
    if (value == nullptr) {
        return {};
    }
    return reinterpret_cast<const char*>(value);
}

domain::Event readEvent(sqlite3_stmt* statement) {
    domain::Event event{
        columnText(statement, 1),
        columnText(statement, 2),
        columnText(statement, 3),
        columnText(statement, 4),
        sqlite3_column_int(statement, 5) != 0,
        columnText(statement, 6),
        columnText(statement, 7),
        sqlite3_column_int(statement, 8) != 0
    };
    event.assignId(sqlite3_column_int64(statement, 0));
    return event;
}

void validateEvent(const domain::Event& event) {
    std::string error;
    if (!event.isValid(&error)) {
        throw std::invalid_argument(error);
    }
}

void validateId(std::int64_t id) {
    if (id <= 0) {
        throw std::invalid_argument("Event ID must be a positive integer");
    }
}

constexpr const char* SELECT_COLUMNS =
    "id, title, description, start_datetime, end_datetime, all_day, location, color, "
    "reminders_enabled";

} // namespace

SqliteEventRepository::SqliteEventRepository(SqliteDatabase& database)
    : database_(database) {}

domain::Event SqliteEventRepository::add(const domain::Event& event) {
    validateEvent(event);

    Statement statement(database_.connection(), R"sql(
        INSERT INTO events (
            title, description, start_datetime, end_datetime, all_day, location, color,
            reminders_enabled
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?)
    )sql");

    statement.bindText(1, event.title());
    statement.bindText(2, event.description());
    statement.bindText(3, event.start());
    statement.bindText(4, event.end());
    statement.bindBoolean(5, event.allDay());
    statement.bindText(6, event.location());
    statement.bindText(7, event.color());
    statement.bindBoolean(8, event.remindersEnabled());
    statement.step();

    domain::Event storedEvent = event;
    storedEvent.assignId(sqlite3_last_insert_rowid(database_.connection()));
    return storedEvent;
}

std::optional<domain::Event> SqliteEventRepository::getById(std::int64_t id) const {
    validateId(id);

    const std::string sql = "SELECT " + std::string(SELECT_COLUMNS) + " FROM events WHERE id = ?";
    Statement statement(database_.connection(), sql.c_str());
    statement.bindInteger(1, id);

    if (statement.step() == SQLITE_DONE) {
        return std::nullopt;
    }
    return readEvent(statement.get());
}

std::vector<domain::Event> SqliteEventRepository::getAll() const {
    const std::string sql = "SELECT " + std::string(SELECT_COLUMNS) +
                            " FROM events ORDER BY start_datetime, id";
    Statement statement(database_.connection(), sql.c_str());

    std::vector<domain::Event> events;
    while (statement.step() == SQLITE_ROW) {
        events.push_back(readEvent(statement.get()));
    }
    return events;
}

std::vector<domain::Event> SqliteEventRepository::getBetween(
    const std::string& start, const std::string& end) const {
    const domain::Event interval{"Date range", "", start, end};
    std::string error;
    if (!interval.isValid(&error)) {
        throw std::invalid_argument("Invalid date range: " + error);
    }

    const std::string sql = "SELECT " + std::string(SELECT_COLUMNS) + R"sql(
        FROM events
        WHERE start_datetime < ? AND end_datetime > ?
        ORDER BY start_datetime, id
    )sql";
    Statement statement(database_.connection(), sql.c_str());
    statement.bindText(1, end);
    statement.bindText(2, start);

    std::vector<domain::Event> events;
    while (statement.step() == SQLITE_ROW) {
        events.push_back(readEvent(statement.get()));
    }
    return events;
}

bool SqliteEventRepository::update(const domain::Event& event) {
    validateEvent(event);
    validateId(event.id());

    Statement statement(database_.connection(), R"sql(
        UPDATE events
        SET title = ?, description = ?, start_datetime = ?, end_datetime = ?,
            all_day = ?, location = ?, color = ?, reminders_enabled = ?
        WHERE id = ?
    )sql");

    statement.bindText(1, event.title());
    statement.bindText(2, event.description());
    statement.bindText(3, event.start());
    statement.bindText(4, event.end());
    statement.bindBoolean(5, event.allDay());
    statement.bindText(6, event.location());
    statement.bindText(7, event.color());
    statement.bindBoolean(8, event.remindersEnabled());
    statement.bindInteger(9, event.id());
    statement.step();

    return sqlite3_changes(database_.connection()) > 0;
}

bool SqliteEventRepository::remove(std::int64_t id) {
    validateId(id);

    Statement statement(database_.connection(), "DELETE FROM events WHERE id = ?");
    statement.bindInteger(1, id);
    statement.step();

    return sqlite3_changes(database_.connection()) > 0;
}

} // namespace daypick::infrastructure
