#pragma once

#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/i_horoscope_usage_repository.h"

namespace daypick::infrastructure {

/** @brief SQLite implementation of the monthly horoscope request counter. */
class SqliteHoroscopeUsageRepository final : public IHoroscopeUsageRepository {
public:
    explicit SqliteHoroscopeUsageRepository(SqliteDatabase& database);

    void ensureMonth(const std::string& month, int initialCount) override;
    [[nodiscard]] bool tryReserveRequest(const std::string& month,
                                         int monthlyLimit) override;
    [[nodiscard]] int getRequestCount(const std::string& month) const override;

private:
    SqliteDatabase& database_;
};

} // namespace daypick::infrastructure
