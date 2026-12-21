#include "daypick/infrastructure/repositories/sqlite_horoscope_usage_repository.h"

#include <sqlite3.h>

#include <stdexcept>
#include <string>

namespace daypick::infrastructure {
namespace {

void validateMonth(const std::string& month) {
    if (month.size() != 7 || month[4] != '-' ||
        month[0] < '0' || month[0] > '9' ||
        month[1] < '0' || month[1] > '9' ||
        month[2] < '0' || month[2] > '9' ||
        month[3] < '0' || month[3] > '9' ||
        month[5] < '0' || month[5] > '9' ||
        month[6] < '0' || month[6] > '9' ||
        month.substr(5, 2) < "01" || month.substr(5, 2) > "12") {
        throw std::invalid_argument("Month must use YYYY-MM format");
    }
}

class Statement final {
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

    void bindInt(int index, int value) {
        if (sqlite3_bind_int(statement_, index, value) != SQLITE_OK) {
            throw DatabaseError("SQLite bind failed: " + std::string(sqlite3_errmsg(connection_)));
        }
    }

    sqlite3_stmt* get() const noexcept { return statement_; }

    int step() {
        const int result = sqlite3_step(statement_);
        if (result != SQLITE_ROW && result != SQLITE_DONE) {
            throw DatabaseError("SQLite query failed: " + std::string(sqlite3_errmsg(connection_)));
        }
        return result;
    }

private:
    sqlite3* connection_;
    sqlite3_stmt* statement_{nullptr};
};

} // namespace

SqliteHoroscopeUsageRepository::SqliteHoroscopeUsageRepository(SqliteDatabase& database)
    : database_(database) {}

void SqliteHoroscopeUsageRepository::ensureMonth(const std::string& month, int initialCount) {
    validateMonth(month);
    if (initialCount < 0 || initialCount > 50) {
        throw std::invalid_argument("Initial horoscope usage must be between 0 and 50");
    }

    Statement statement(database_.connection(),
        "INSERT OR IGNORE INTO astrology_api_usage (usage_month, request_count) VALUES (?, ?)");
    statement.bindText(1, month);
    statement.bindInt(2, initialCount);
    statement.step();
}

bool SqliteHoroscopeUsageRepository::tryReserveRequest(const std::string& month,
                                                        int monthlyLimit) {
    validateMonth(month);
    if (monthlyLimit < 1) {
        throw std::invalid_argument("Monthly horoscope request limit must be positive");
    }

    Statement statement(database_.connection(), R"sql(
        INSERT INTO astrology_api_usage (usage_month, request_count)
        VALUES (?, 1)
        ON CONFLICT(usage_month) DO UPDATE SET
            request_count = request_count + 1
        WHERE request_count < ?
    )sql");
    statement.bindText(1, month);
    statement.bindInt(2, monthlyLimit);
    statement.step();
    return sqlite3_changes(database_.connection()) > 0;
}

int SqliteHoroscopeUsageRepository::getRequestCount(const std::string& month) const {
    validateMonth(month);
    Statement statement(database_.connection(),
        "SELECT request_count FROM astrology_api_usage WHERE usage_month = ?");
    statement.bindText(1, month);
    if (statement.step() != SQLITE_ROW) {
        return 0;
    }
    return sqlite3_column_int(statement.get(), 0);
}

} // namespace daypick::infrastructure
