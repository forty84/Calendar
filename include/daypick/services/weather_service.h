#pragma once

#include "daypick/infrastructure/weather/i_weather_provider.h"
#include "daypick/services/cache.h"

#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace daypick::services {

class CityNotFoundError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/** @brief Application logic for city search and weather forecasts. */
class WeatherService {
public:
    explicit WeatherService(infrastructure::IWeatherProvider& provider);

    [[nodiscard]] std::vector<domain::City> searchCities(
        const std::string& query, std::size_t limit = 5);

    /** @brief Resolves the first matching city and returns its forecast. */
    [[nodiscard]] domain::WeatherForecast getForecast(
        const std::string& cityQuery, int forecastDays = 7);

    /** @brief Loads a forecast for already resolved city coordinates. */
    [[nodiscard]] domain::WeatherForecast getForecast(
        const domain::City& city, int forecastDays = 7);

    void clearCache();

private:
    [[nodiscard]] static std::string forecastCacheKey(
        const domain::City& city, int forecastDays);

    infrastructure::IWeatherProvider& provider_;
    Cache<std::vector<domain::City>> cityCache_;
    Cache<domain::WeatherForecast> forecastCache_;
};

} // namespace daypick::services
