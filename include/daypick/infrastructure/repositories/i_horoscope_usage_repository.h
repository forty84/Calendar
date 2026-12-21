#pragma once

#include <string>

namespace daypick::infrastructure {

/** @brief Stores the number of Astrology API requests used in each month. */
class IHoroscopeUsageRepository {
public:
    virtual ~IHoroscopeUsageRepository() = default;

    /** @brief Creates the month row once, preserving an existing counter. */
    virtual void ensureMonth(const std::string& month, int initialCount) = 0;

    /** @brief Atomically reserves one request if the monthly limit allows it. */
    [[nodiscard]] virtual bool tryReserveRequest(const std::string& month,
                                                 int monthlyLimit) = 0;

    [[nodiscard]] virtual int getRequestCount(const std::string& month) const = 0;
};

} // namespace daypick::infrastructure
