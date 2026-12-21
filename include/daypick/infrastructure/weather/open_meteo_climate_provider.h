#pragma once

#include "daypick/infrastructure/weather/http_transport.h"
#include "daypick/infrastructure/weather/i_climate_weather_provider.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"

namespace daypick::infrastructure {

/** @brief Open-Meteo CMIP6 climate projection adapter. */
class OpenMeteoClimateProvider final : public IClimateWeatherProvider {
public:
    explicit OpenMeteoClimateProvider(IHttpTransport& transport);

    [[nodiscard]] domain::ClimateWeatherProjection getClimateProjection(
        const domain::City& city,
        const std::string& fromDate,
        const std::string& toDate) override;

private:
    IHttpTransport& transport_;
};

} // namespace daypick::infrastructure
