#include "daypick/services/weather_service.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <utility>

namespace daypick::services {
namespace {

std::string trim(const std::string& value) {
    const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();

    if (first >= last) {
        return {};
    }
    return std::string(first, last);
}

} // namespace

WeatherService::WeatherService(infrastructure::IWeatherProvider& provider)
    : provider_(provider) {}

std::vector<domain::City> WeatherService::searchCities(const std::string& query,
                                                        std::size_t limit) {
    const std::string normalizedQuery = trim(query);
    if (normalizedQuery.size() < 2) {
        throw std::invalid_argument("City search query must contain at least 2 characters");
    }
    if (limit < 1 || limit > 10) {
        throw std::invalid_argument("City search limit must be between 1 and 10");
    }

    const std::string key = normalizedQuery + "|" + std::to_string(limit);
    if (const auto cached = cityCache_.get(key); cached.has_value()) {
        return *cached;
    }

    auto cities = provider_.searchCities(normalizedQuery, limit);
    cities.erase(std::remove_if(cities.begin(), cities.end(), [](const domain::City& city) {
        return !city.isValid();
    }), cities.end());

    if (cities.size() > limit) {
        cities.resize(limit);
    }
    cityCache_.put(key, cities, std::chrono::minutes(30));
    return cities;
}

domain::WeatherForecast WeatherService::getForecast(const std::string& cityQuery,
                                                      int forecastDays) {
    const auto cities = searchCities(cityQuery, 1);
    if (cities.empty()) {
        throw CityNotFoundError("No city matched the supplied search query");
    }
    return getForecast(cities.front(), forecastDays);
}

domain::WeatherForecast WeatherService::getForecast(const domain::City& city,
                                                      int forecastDays) {
    if (!city.isValid()) {
        throw std::invalid_argument("A valid city with geographic coordinates is required");
    }
    if (forecastDays < 1 || forecastDays > 16) {
        throw std::invalid_argument("Forecast days must be between 1 and 16");
    }

    const std::string key = forecastCacheKey(city, forecastDays);
    if (const auto cached = forecastCache_.get(key); cached.has_value()) {
        return *cached;
    }

    auto forecast = provider_.getForecast(city, forecastDays);
    if (!forecast.city.isValid() || !forecast.current.isValid() || forecast.days.empty()) {
        throw std::runtime_error("Weather provider returned an incomplete forecast");
    }
    if (forecast.days.size() > static_cast<std::size_t>(forecastDays)) {
        forecast.days.resize(static_cast<std::size_t>(forecastDays));
    }
    for (const auto& day : forecast.days) {
        if (!day.isValid()) {
            throw std::runtime_error("Weather provider returned invalid daily forecast data");
        }
    }

    forecastCache_.put(key, forecast, std::chrono::minutes(15));
    return forecast;
}

void WeatherService::clearCache() {
    cityCache_.clear();
    forecastCache_.clear();
}

std::string WeatherService::forecastCacheKey(const domain::City& city, int forecastDays) {
    std::ostringstream key;
    key.precision(8);
    key << city.latitude << '|' << city.longitude << '|' << city.timezone
        << '|' << forecastDays;
    return key.str();
}

} // namespace daypick::services
