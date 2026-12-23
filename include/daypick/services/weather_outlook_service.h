#pragma once

#include "daypick/infrastructure/weather/i_climate_weather_provider.h"
#include "daypick/infrastructure/weather/i_historical_climate_provider.h"
#include "daypick/infrastructure/weather/i_seasonal_weather_provider.h"
#include "daypick/services/cache.h"
#include "daypick/services/weather_service.h"

#include <string>

namespace daypick::services {

/** @brief Small seam that allows recommendation logic to be tested independently. */
class IWeatherOutlookService {
public:
    virtual ~IWeatherOutlookService() = default;

    [[nodiscard]] virtual domain::WeatherOutlook getOutlook(
        const domain::City& city,
        const std::string& fromDate,
        const std::string& toDate) = 0;
};

/**
 * @brief Combines detailed, seasonal, climate-projection and historical data.
 *
 * Detailed forecasts are used for days 1-16, seasonal data through day 217,
 * CMIP6 projections through 2050-12-31, and ERA5 daily climatology afterwards.
 */
class WeatherOutlookService : public IWeatherOutlookService {
public:
    WeatherOutlookService(WeatherService& weatherService,
                          infrastructure::ISeasonalWeatherProvider& seasonalProvider,
                          infrastructure::IClimateWeatherProvider& climateProvider,
                          infrastructure::IHistoricalClimateProvider& historicalProvider);

    [[nodiscard]] domain::WeatherOutlook getOutlook(
        const domain::City& city,
        const std::string& fromDate,
        const std::string& toDate) override;

    void clearCache();

private:
    [[nodiscard]] static std::string seasonalCacheKey(const domain::City& city,
                                                      const std::string& startDate);
    [[nodiscard]] static std::string climateCacheKey(const domain::City& city,
                                                     const std::string& fromDate,
                                                     const std::string& toDate);
    [[nodiscard]] static std::string historicalCacheKey(const domain::City& city);

    [[nodiscard]] domain::SeasonalWeatherOutlook getSeasonalOutlook(
        const domain::City& city, const std::string& startDate);
    [[nodiscard]] domain::ClimateWeatherProjection getClimateProjection(
        const domain::City& city,
        const std::string& fromDate,
        const std::string& toDate);
    [[nodiscard]] domain::HistoricalWeatherClimatology getHistoricalClimatology(
        const domain::City& city);

    WeatherService& weatherService_;
    infrastructure::ISeasonalWeatherProvider& seasonalProvider_;
    infrastructure::IClimateWeatherProvider& climateProvider_;
    infrastructure::IHistoricalClimateProvider& historicalProvider_;
    Cache<domain::SeasonalWeatherOutlook> seasonalCache_;
    Cache<domain::ClimateWeatherProjection> climateCache_;
    Cache<domain::HistoricalWeatherClimatology> historicalCache_;
};

} // namespace daypick::services
