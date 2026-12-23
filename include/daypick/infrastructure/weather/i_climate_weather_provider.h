#pragma once

#include "daypick/domain/weather_outlook.h"

#include <string>

namespace daypick::infrastructure {

/** @brief Abstraction over CMIP6 climate projection data. */
class IClimateWeatherProvider {
public:
    virtual ~IClimateWeatherProvider() = default;

    /**
     * @brief Returns daily climate projections for an inclusive date range.
     *
     * The result retains each climate model independently. It is a climate
     * projection and must not be presented as a deterministic daily forecast.
     */
    [[nodiscard]] virtual domain::ClimateWeatherProjection getClimateProjection(
        const domain::City& city,
        const std::string& fromDate,
        const std::string& toDate) = 0;
};

} // namespace daypick::infrastructure
