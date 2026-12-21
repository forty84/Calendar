#pragma once

#include "daypick/infrastructure/weather/http_transport.h"
#include "daypick/infrastructure/weather/i_historical_climate_provider.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"

namespace daypick::infrastructure {

/** @brief Builds 1991-2020 daily climatological normals from Open-Meteo ERA5. */
class OpenMeteoHistoricalProvider final : public IHistoricalClimateProvider {
public:
    explicit OpenMeteoHistoricalProvider(IHttpTransport& transport);

    [[nodiscard]] domain::HistoricalWeatherClimatology getClimatology(
        const domain::City& city) override;

private:
    IHttpTransport& transport_;
};

} // namespace daypick::infrastructure
