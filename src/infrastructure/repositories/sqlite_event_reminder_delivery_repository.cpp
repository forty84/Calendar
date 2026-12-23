#include "daypick/infrastructure/repositories/sqlite_event_reminder_delivery_repository.h"

#include <sqlite3.h>

#include <stdexcept>
#include <string>

namespace daypick::infrastructure {
namespace {

class Statement {
public:
    Statement(sqlite3* connection, const char* sql)
        : connection_(connection) {
        const int result = sqlite3_prepare_v2(connection_, sql, -1, &statement_, nullptr);
        if (result != SQLITE_OK) {
            throw DatabaseError("Cannot prepare reminder history query: " +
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

    void bindInteger(int index, std::int64_t value) {
        check(sqlite3_bind_int64(statement_, index, value), "Cannot bind event ID");
    }

    void bindText(int index, const std::string& value) {
        check(sqlite3_bind_text(statement_, index, value.c_str(),
                                static_cast<int>(value.size()), SQLITE_TRANSIENT),
              "Cannot bind reminder text");
    }

    int step() {
        const int result = sqlite3_step(statement_);
        if (result != SQLITE_ROW && result != SQLITE_DONE) {
            throw DatabaseError("Reminder history query failed: " +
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

void validateReminderKey(std::int64_t eventId,
                         const std::string& eventStart,
                         const std::string& reminderType) {
    if (eventId <= 0) {
        throw std::invalid_argument("Reminder event ID must be a positive integer");
    }
    if (eventStart.size() != 16) {
        throw std::invalid_argument("Reminder event start must use YYYY-MM-DDTHH:MM");
    }
    if (reminderType != "day_before" && reminderType != "hour_before" &&
        reminderType != "at_start") {
        throw std::invalid_argument("Unknown event reminder type");
    }
}

} // namespace

SqliteEventReminderDeliveryRepository::SqliteEventReminderDeliveryRepository(
    SqliteDatabase& database)
    : database_(database) {}

bool SqliteEventReminderDeliveryRepository::wasDelivered(
    std::int64_t eventId,
    const std::string& eventStart,
    const std::string& reminderType) const {
    validateReminderKey(eventId, eventStart, reminderType);

    Statement statement(database_.connection(), R"sql(
        SELECT 1
        FROM event_reminder_deliveries
        WHERE event_id = ? AND event_start = ? AND reminder_type = ?
        LIMIT 1
    )sql");
    statement.bindInteger(1, eventId);
    statement.bindText(2, eventStart);
    statement.bindText(3, reminderType);
    return statement.step() == SQLITE_ROW;
}

bool SqliteEventReminderDeliveryRepository::recordDelivery(
    std::int64_t eventId,
    const std::string& eventStart,
    const std::string& reminderType,
    const std::string& deliveredAt) {
    validateReminderKey(eventId, eventStart, reminderType);
    if (deliveredAt.size() != 16) {
        throw std::invalid_argument("Reminder delivery time must use YYYY-MM-DDTHH:MM");
    }

    Statement statement(database_.connection(), R"sql(
        INSERT OR IGNORE INTO event_reminder_deliveries (
            event_id, event_start, reminder_type, delivered_at
        ) VALUES (?, ?, ?, ?)
    )sql");
    statement.bindInteger(1, eventId);
    statement.bindText(2, eventStart);
    statement.bindText(3, reminderType);
    statement.bindText(4, deliveredAt);
    statement.step();
    return sqlite3_changes(database_.connection()) > 0;
}

} // namespace daypick::infrastructure
