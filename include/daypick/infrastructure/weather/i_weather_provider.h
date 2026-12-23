#pragma once

#include "daypick/domain/weather.h"

#include <cstddef>
#include <string>
#include <vector>

namespace daypick::infrastructure {

/**
 * @brief Abstraction over a weather and geocoding data source.
 *
 * Production code uses OpenMeteoProvider. Unit tests use a small fake provider,
 * so service tests do not depend on internet access or external API uptime.
 */
class IWeatherProvider {
public:
    virtual ~IWeatherProvider() = default;

    [[nodiscard]] virtual std::vector<domain::City> searchCities(
        const std::string& query, std::size_t limit) = 0;

    [[nodiscard]] virtual domain::WeatherForecast getForecast(
        const domain::City& city, int forecastDays) = 0;
};

} // namespace daypick::infrastructure
