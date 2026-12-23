#pragma once

#include "daypick/infrastructure/horoscope/i_horoscope_provider.h"
#include "daypick/infrastructure/repositories/i_horoscope_usage_repository.h"
#include "daypick/services/cache.h"

#include <stdexcept>
#include <string>

namespace daypick::services {

/** @brief Raised when the configured monthly external API request limit is reached. */
class HoroscopeQuotaExceededError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/** @brief Validates requests, calls the horoscope provider and caches its responses. */
class HoroscopeService {
public:
    explicit HoroscopeService(
        infrastructure::IHoroscopeProvider& provider,
        infrastructure::IHoroscopeUsageRepository* usageRepository = nullptr);

    static constexpr int monthlyRequestLimit() noexcept { return 50; }

    [[nodiscard]] domain::Horoscope getHoroscope(
        const std::string& sign, const std::string& date,
        const std::string& language = "ru");

    /** @brief Returns the current date in the server's local timezone. */
    [[nodiscard]] static std::string currentDate();

    /** @brief Checks strict YYYY-MM-DD dates, including leap years. */
    [[nodiscard]] static bool isValidDate(const std::string& date) noexcept;

    void clearCache();

private:
    infrastructure::IHoroscopeProvider& provider_;
    infrastructure::IHoroscopeUsageRepository* usageRepository_{nullptr};
    Cache<domain::Horoscope> horoscopeCache_;
};

} // namespace daypick::services
