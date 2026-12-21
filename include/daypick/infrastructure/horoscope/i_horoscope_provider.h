#pragma once

#include "daypick/domain/horoscope.h"

#include <string>

namespace daypick::infrastructure {

/**
 * @brief Abstraction over an external daily horoscope source.
 *
 * Production uses AstrologyApiHoroscopeProvider. Tests use fake implementations,
 * so unit and HTTP tests never depend on external services.
 */
class IHoroscopeProvider {
public:
    virtual ~IHoroscopeProvider() = default;

    [[nodiscard]] virtual domain::Horoscope getDailyHoroscope(
        const std::string& sign, const std::string& date, const std::string& language) = 0;
};

} // namespace daypick::infrastructure
