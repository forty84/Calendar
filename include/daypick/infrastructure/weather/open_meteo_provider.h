#pragma once

#include "daypick/infrastructure/weather/http_transport.h"
#include "daypick/infrastructure/weather/i_weather_provider.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"

namespace daypick::infrastructure {

/** @brief Open-Meteo geocoding and daily forecast adapter. */
class OpenMeteoProvider final : public IWeatherProvider {
public:
    explicit OpenMeteoProvider(IHttpTransport& transport);

    [[nodiscard]] std::vector<domain::City> searchCities(
        const std::string& query, std::size_t limit) override;

    [[nodiscard]] domain::WeatherForecast getForecast(
        const domain::City& city, int forecastDays) override;

private:
    IHttpTransport& transport_;
};

} // namespace daypick::infrastructure
