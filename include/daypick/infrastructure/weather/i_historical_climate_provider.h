#pragma once

#include "daypick/domain/weather_outlook.h"

namespace daypick::infrastructure {

/** @brief Abstraction over a fixed multi-year historical climate baseline. */
class IHistoricalClimateProvider {
public:
    virtual ~IHistoricalClimateProvider() = default;

    /**
     * @brief Loads daily ERA5 observations for the 1991-2020 reference period
     *        and aggregates them by calendar month and day.
     *
     * The returned values are climatological normals, not a forecast for a
     * specific future year. February 29 has fewer samples than other dates.
     */
    [[nodiscard]] virtual domain::HistoricalWeatherClimatology getClimatology(
        const domain::City& city) = 0;
};

} // namespace daypick::infrastructure
