#pragma once

#include "daypick/infrastructure/weather/http_transport.h"
#include "daypick/infrastructure/weather/i_seasonal_weather_provider.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"

namespace daypick::infrastructure {

/** @brief Open-Meteo EC46/SEAS5 seamless seasonal forecast adapter. */
class OpenMeteoSeasonalProvider final : public ISeasonalWeatherProvider {
public:
    explicit OpenMeteoSeasonalProvider(IHttpTransport& transport);

    [[nodiscard]] domain::SeasonalWeatherOutlook getSeasonalOutlook(
        const domain::City& city, int forecastDays = 217) override;

private:
    IHttpTransport& transport_;
};

} // namespace daypick::infrastructure
