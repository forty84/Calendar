#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace daypick::domain {

/**
 * @brief A geographic location returned by the geocoding provider.
 */
struct City {
    std::int64_t id{0};
    std::string name;
    std::string country;
    std::string countryCode;
    std::string admin1;
    double latitude{0.0};
    double longitude{0.0};
    std::string timezone{"auto"};

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] std::string displayName() const;
};

/**
 * @brief Weather values for one local calendar day.
 *
 * Some daily measurements can be unavailable from the upstream provider, so
 * they are represented as optional values instead of fabricated zeroes.
 */
struct DailyForecast {
    std::string date;
    int weatherCode{0};
    std::optional<double> temperatureMax;
    std::optional<double> temperatureMin;
    std::optional<double> precipitationProbabilityMax;
    std::optional<double> precipitationSum;
    std::optional<double> windSpeedMax;
    std::string sunrise;
    std::string sunset;
    // Mean total cloud cover over the local night from sunset to the following sunrise.
    // Kept at the end to preserve existing aggregate initializers.
    std::optional<double> cloudCoverNightMean{std::nullopt};

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] std::string descriptionRu() const;
};

/** @brief Weather measurements at the time the forecast is requested. */
struct CurrentWeather {
    std::string time;
    int weatherCode{0};
    bool isDay{true};
    std::optional<double> temperature;
    std::optional<double> apparentTemperature;
    std::optional<double> precipitation;
    std::optional<double> windSpeed;

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] std::string descriptionRu() const;
};

/** @brief Current conditions and daily forecast for a selected city. */
struct WeatherForecast {
    City city;
    CurrentWeather current;
    std::vector<DailyForecast> days;
};

} // namespace daypick::domain
