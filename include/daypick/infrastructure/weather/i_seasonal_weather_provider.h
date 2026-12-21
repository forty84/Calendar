#pragma once

#include "daypick/domain/weather_outlook.h"

namespace daypick::infrastructure {

/** @brief Abstraction over a long-range seasonal weather data source. */
class ISeasonalWeatherProvider {
public:
    virtual ~ISeasonalWeatherProvider() = default;

    /**
     * @brief Returns up to 217 days of seasonal weather data for a city.
     *
     * The returned data is a broad seasonal outlook, not a detailed local
     * forecast. Values that are unavailable from the upstream model stay empty.
     */
    [[nodiscard]] virtual domain::SeasonalWeatherOutlook getSeasonalOutlook(
        const domain::City& city, int forecastDays = 217) = 0;
};

} // namespace daypick::infrastructure
