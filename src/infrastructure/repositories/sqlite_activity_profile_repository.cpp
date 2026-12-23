#include "daypick/infrastructure/repositories/sqlite_activity_profile_repository.h"

#include <sqlite3.h>

#include <charconv>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace daypick::infrastructure {
namespace {

class Statement {
public:
    Statement(sqlite3* connection, const char* sql)
        : connection_(connection) {
        if (sqlite3_prepare_v2(connection_, sql, -1, &statement_, nullptr) != SQLITE_OK) {
            throw DatabaseError("Cannot prepare activity-profile SQL: " +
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
        check(sqlite3_bind_text(statement_, index, value.c_str(),
                                static_cast<int>(value.size()), SQLITE_TRANSIENT));
    }

    void bindInteger(int index, std::int64_t value) {
        check(sqlite3_bind_int64(statement_, index, value));
    }

    void bindBoolean(int index, bool value) {
        check(sqlite3_bind_int(statement_, index, value ? 1 : 0));
    }

    void bindDouble(int index, double value) {
        check(sqlite3_bind_double(statement_, index, value));
    }

    int step() {
        const int result = sqlite3_step(statement_);
        if (result != SQLITE_ROW && result != SQLITE_DONE) {
            const int extendedResult = sqlite3_extended_errcode(connection_);
            if (extendedResult == SQLITE_CONSTRAINT_UNIQUE ||
                extendedResult == SQLITE_CONSTRAINT_PRIMARYKEY) {
                throw std::invalid_argument("An activity with this name already exists.");
            }
            throw DatabaseError("Activity-profile SQL failed: " +
                                std::string(sqlite3_errmsg(connection_)));
        }
        return result;
    }

private:
    void check(int result) const {
        if (result != SQLITE_OK) {
            throw DatabaseError("Activity-profile SQL bind failed: " +
                                std::string(sqlite3_errmsg(connection_)));
        }
    }

    sqlite3* connection_{nullptr};
    sqlite3_stmt* statement_{nullptr};
};

void executeSql(sqlite3* connection, const char* sql) {
    char* error = nullptr;
    const int result = sqlite3_exec(connection, sql, nullptr, nullptr, &error);
    if (result != SQLITE_OK) {
        const std::string message = error != nullptr ? error : sqlite3_errmsg(connection);
        sqlite3_free(error);
        throw DatabaseError("Activity-profile transaction failed: " + message);
    }
}

class Transaction {
public:
    explicit Transaction(sqlite3* connection) : connection_(connection) {
        executeSql(connection_, "BEGIN IMMEDIATE;");
    }

    ~Transaction() {
        if (!committed_) {
            sqlite3_exec(connection_, "ROLLBACK;", nullptr, nullptr, nullptr);
        }
    }

    void commit() {
        executeSql(connection_, "COMMIT;");
        committed_ = true;
    }

private:
    sqlite3* connection_;
    bool committed_{false};
};

std::string columnText(sqlite3_stmt* statement, int column) {
    const auto* value = sqlite3_column_text(statement, column);
    return value == nullptr ? std::string{} :
        reinterpret_cast<const char*>(value);
}

double columnDouble(sqlite3_stmt* statement, int column) {
    return sqlite3_column_double(statement, column);
}

bool columnBool(sqlite3_stmt* statement, int column) {
    return sqlite3_column_int(statement, column) != 0;
}

std::optional<std::int64_t> parseCustomId(const std::string& id) {
    constexpr std::string_view prefix{"custom_"};
    if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) {
        return std::nullopt;
    }

    std::int64_t value = 0;
    const char* begin = id.data() + prefix.size();
    const char* end = id.data() + id.size();
    const auto [position, error] = std::from_chars(begin, end, value);
    if (error != std::errc{} || position != end || value <= 0) {
        return std::nullopt;
    }
    return value;
}

void validateProfile(const domain::ActivityProfile& profile) {
    std::string error;
    if (!profile.isValid(&error)) {
        throw std::invalid_argument(error);
    }
}

void insertCriteria(sqlite3* connection,
                    std::int64_t profileId,
                    const std::vector<domain::ActivityCriterionProfile>& criteria) {
    Statement statement(connection, R"sql(
        INSERT INTO custom_activity_profile_criteria (
            profile_id, criterion_id, enabled, weight,
            comfort_min, comfort_max, hard_min, hard_max,
            detailed_forecast_limit, long_range_limit,
            historical_wet_day_frequency_limit_percent
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
    )sql");

    for (const auto& criterion : criteria) {
        sqlite3_reset(statement.get());
        sqlite3_clear_bindings(statement.get());
        statement.bindInteger(1, profileId);
        statement.bindText(2, criterion.id);
        statement.bindBoolean(3, criterion.enabled);
        statement.bindDouble(4, criterion.weight);
        statement.bindDouble(5, criterion.comfortMin);
        statement.bindDouble(6, criterion.comfortMax);
        statement.bindDouble(7, criterion.hardMin);
        statement.bindDouble(8, criterion.hardMax);
        statement.bindDouble(9, criterion.detailedForecastLimit);
        statement.bindDouble(10, criterion.longRangeLimit);
        statement.bindDouble(11, criterion.historicalWetDayFrequencyLimitPercent);
        statement.step();
    }
}

std::vector<domain::ActivityCriterionProfile> readCriteria(
    sqlite3* connection, std::int64_t profileId) {
    Statement statement(connection, R"sql(
        SELECT criterion_id, enabled, weight,
               comfort_min, comfort_max, hard_min, hard_max,
               detailed_forecast_limit, long_range_limit,
               historical_wet_day_frequency_limit_percent
        FROM custom_activity_profile_criteria
        WHERE profile_id = ?
        ORDER BY rowid
    )sql");
    statement.bindInteger(1, profileId);

    std::vector<domain::ActivityCriterionProfile> criteria;
    while (statement.step() == SQLITE_ROW) {
        domain::ActivityCriterionProfile criterion;
        criterion.id = columnText(statement.get(), 0);
        criterion.enabled = columnBool(statement.get(), 1);
        criterion.weight = columnDouble(statement.get(), 2);
        criterion.comfortMin = columnDouble(statement.get(), 3);
        criterion.comfortMax = columnDouble(statement.get(), 4);
        criterion.hardMin = columnDouble(statement.get(), 5);
        criterion.hardMax = columnDouble(statement.get(), 6);
        criterion.detailedForecastLimit = columnDouble(statement.get(), 7);
        criterion.longRangeLimit = columnDouble(statement.get(), 8);
        criterion.historicalWetDayFrequencyLimitPercent = columnDouble(statement.get(), 9);
        criteria.push_back(std::move(criterion));
    }
    return criteria;
}

domain::ActivityProfile readProfile(sqlite3* connection,
                                    std::int64_t id,
                                    const std::string& name) {
    domain::ActivityProfile profile;
    profile.type = domain::ActivityType::Custom;
    profile.id = "custom_" + std::to_string(id);
    profile.nameRu = name;
    profile.builtIn = false;
    profile.criteria = readCriteria(connection, id);
    return profile;
}


} // namespace

SqliteActivityProfileRepository::SqliteActivityProfileRepository(SqliteDatabase& database)
    : database_(database) {}

std::vector<domain::ActivityProfile> SqliteActivityProfileRepository::getAll() const {
    Statement statement(database_.connection(),
        "SELECT id, name FROM custom_activity_profiles ORDER BY name COLLATE NOCASE, id");
    std::vector<domain::ActivityProfile> profiles;
    while (statement.step() == SQLITE_ROW) {
        profiles.push_back(readProfile(database_.connection(),
                                       sqlite3_column_int64(statement.get(), 0),
                                       columnText(statement.get(), 1)));
    }
    return profiles;
}

std::optional<domain::ActivityProfile> SqliteActivityProfileRepository::getById(
    const std::string& id) const {
    const auto parsedId = parseCustomId(id);
    if (!parsedId.has_value()) {
        return std::nullopt;
    }

    Statement statement(database_.connection(),
        "SELECT name FROM custom_activity_profiles WHERE id = ?");
    statement.bindInteger(1, *parsedId);
    if (statement.step() == SQLITE_DONE) {
        return std::nullopt;
    }
    return readProfile(database_.connection(), *parsedId, columnText(statement.get(), 0));
}

domain::ActivityProfile SqliteActivityProfileRepository::add(
    const domain::ActivityProfile& profile) {
    validateProfile(profile);
    sqlite3* connection = database_.connection();
    Transaction transaction(connection);

    Statement insertProfile(connection,
        "INSERT INTO custom_activity_profiles (name) VALUES (?)");
    insertProfile.bindText(1, profile.nameRu);
    const int result = insertProfile.step();
    if (result != SQLITE_DONE) {
        throw DatabaseError("Could not insert activity profile.");
    }
    const std::int64_t id = sqlite3_last_insert_rowid(connection);
    insertCriteria(connection, id, profile.criteria);
    transaction.commit();
    return readProfile(connection, id, profile.nameRu);
}

bool SqliteActivityProfileRepository::update(const domain::ActivityProfile& profile) {
    validateProfile(profile);
    const auto id = parseCustomId(profile.id);
    if (!id.has_value()) {
        throw std::invalid_argument("Built-in activities cannot be edited.");
    }

    sqlite3* connection = database_.connection();
    Transaction transaction(connection);
    Statement updateProfile(connection,
        "UPDATE custom_activity_profiles SET name = ? WHERE id = ?");
    updateProfile.bindText(1, profile.nameRu);
    updateProfile.bindInteger(2, *id);
    updateProfile.step();
    if (sqlite3_changes(connection) == 0) {
        transaction.commit();
        return false;
    }

    Statement deleteCriteria(connection,
        "DELETE FROM custom_activity_profile_criteria WHERE profile_id = ?");
    deleteCriteria.bindInteger(1, *id);
    deleteCriteria.step();
    insertCriteria(connection, *id, profile.criteria);
    transaction.commit();
    return true;
}

bool SqliteActivityProfileRepository::remove(const std::string& id) {
    const auto parsedId = parseCustomId(id);
    if (!parsedId.has_value()) {
        throw std::invalid_argument("Built-in activities cannot be deleted.");
    }

    Statement statement(database_.connection(),
        "DELETE FROM custom_activity_profiles WHERE id = ?");
    statement.bindInteger(1, *parsedId);
    statement.step();
    return sqlite3_changes(database_.connection()) > 0;
}

} // namespace daypick::infrastructure
