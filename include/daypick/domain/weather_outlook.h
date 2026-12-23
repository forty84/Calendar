#pragma once

#include "daypick/domain/weather.h"

#include <optional>
#include <string>
#include <vector>

namespace daypick::domain {

/** @brief Seasonal model used for a particular day of the seamless forecast. */
enum class SeasonalModelPeriod {
    Ec46,
    Seas5
};

/**
 * @brief Weather values for one date from the seasonal forecast service.
 *
 * Seasonal values describe broad model tendencies. They are not equivalent to
 * the detailed local values in DailyForecast. Missing upstream values remain
 * empty instead of being replaced with zeroes.
 */
struct DailyWeatherOutlook {
    std::string date;
    std::optional<int> weatherCode;
    std::optional<double> temperatureMin;
    std::optional<double> temperatureMean;
    std::optional<double> temperatureMax;
    std::optional<double> precipitationSum;
    std::optional<double> windSpeedMean;
    // One 6-hourly sample close to 18:00 local time; an approximate evening value.
    std::optional<double> cloudCoverEveningSample;
    SeasonalModelPeriod modelPeriod{SeasonalModelPeriod::Ec46};

    [[nodiscard]] bool hasData() const noexcept;
    [[nodiscard]] bool isValid() const noexcept;
};

/**
 * @brief Seasonal weather data for a selected city.
 *
 * The requested city keeps its geocoding coordinates. The grid coordinates
 * describe the model cell actually returned by Open-Meteo and may differ from
 * the requested coordinates because seasonal data has a coarse spatial grid.
 */
struct SeasonalWeatherOutlook {
    City city;
    std::string timezone;
    double gridLatitude{0.0};
    double gridLongitude{0.0};
    std::optional<double> gridElevation;
    std::string model{"ecmwf_seasonal_ensemble_mean_seamless"};
    std::vector<DailyWeatherOutlook> days;

    [[nodiscard]] bool isValid() const noexcept;
};

/** @brief Values returned by one CMIP6 climate model for one date. */
struct ClimateModelDailyValues {
    std::string model;
    std::optional<double> temperatureMin;
    std::optional<double> temperatureMean;
    std::optional<double> temperatureMax;
    std::optional<double> precipitationSum;
    std::optional<double> windSpeedMean;
    // CMIP6 provides only a whole-day mean; it is not used as an evening value.
    std::optional<double> cloudCoverMean;

    [[nodiscard]] bool hasData() const noexcept;
    [[nodiscard]] bool isValid() const noexcept;
};

/** @brief Daily climate projection retaining the values of each model. */
struct DailyClimateProjection {
    std::string date;
    std::vector<ClimateModelDailyValues> models;

    [[nodiscard]] bool hasData() const noexcept;
    [[nodiscard]] bool isValid() const noexcept;
};

/** @brief CMIP6 daily climate projection for an inclusive date range. */
struct ClimateWeatherProjection {
    City city;
    std::string timezone;
    double gridLatitude{0.0};
    double gridLongitude{0.0};
    std::optional<double> gridElevation;
    std::string fromDate;
    std::string toDate;
    std::vector<std::string> requestedModels;
    std::vector<DailyClimateProjection> days;

    [[nodiscard]] bool isValid() const noexcept;
};


/**
 * @brief Historical climate normal for a calendar month/day.
 *
 * Values are aggregated from the same calendar day in the fixed 1991-2020
 * ERA5 baseline. The observed mean-temperature range is the lowest and
 * highest daily mean among the samples; it is not a confidence interval.
 */
struct DailyHistoricalClimatology {
    std::string monthDay; // MM-DD, e.g. 08-01
    int sampleCount{0};
    int temperatureMinSampleCount{0};
    int temperatureMeanSampleCount{0};
    int temperatureMaxSampleCount{0};
    int precipitationSampleCount{0};
    int windSpeedSampleCount{0};
    int weatherCodeSampleCount{0};
    std::optional<int> commonWeatherCode;
    std::optional<double> temperatureMinAverage;
    std::optional<double> temperatureMeanAverage;
    std::optional<double> temperatureMaxAverage;
    std::optional<double> temperatureMeanObservedMin;
    std::optional<double> temperatureMeanObservedMax;
    std::optional<double> precipitationAverage;
    std::optional<double> wetDayFrequencyPercent;
    std::optional<double> windSpeedMeanAverage;
    int cloudCoverNightSampleCount{0};
    std::optional<double> cloudCoverNightMeanAverage;

    [[nodiscard]] bool hasData() const noexcept;
    [[nodiscard]] bool isValid() const noexcept;
};

/** @brief Complete set of daily climatological normals for one selected city. */
struct HistoricalWeatherClimatology {
    City city;
    std::string timezone;
    double gridLatitude{0.0};
    double gridLongitude{0.0};
    std::optional<double> gridElevation;
    std::string baselineStartDate{"1991-01-01"};
    std::string baselineEndDate{"2020-12-31"};
    std::vector<DailyHistoricalClimatology> days;

    [[nodiscard]] bool isValid() const noexcept;
};

/** @brief Identifies the kind of weather information used for a day. */
enum class WeatherDataSource {
    DetailedForecast,
    SeasonalForecast,
    ClimateProjection,
    HistoricalClimatology
};

/**
 * @brief Unified weather information for one requested calendar date.
 *
 * Values remain optional because the upstream service can omit individual
 * measurements. Wind fields deliberately retain their aggregation semantics:
 * the detailed forecast exposes a daily maximum, while long-range sources
 * expose a daily mean.
 *
 * For climate projections, scalar values are the arithmetic means of the
 * available model values. The per-model values are retained in climateModels
 * so callers can also inspect the spread between models.
 */
struct WeatherOutlookDay {
    std::string date;
    WeatherDataSource source{WeatherDataSource::DetailedForecast};
    std::optional<int> weatherCode;
    std::optional<double> temperatureMin;
    std::optional<double> temperatureMean;
    std::optional<double> temperatureMax;
    std::optional<double> precipitationProbabilityMax;
    std::optional<double> precipitationSum;
    std::optional<double> windSpeedMax;
    std::optional<double> windSpeedMean;
    // Evening cloud-cover mean (percent). Null when the source cannot provide
    // an evening/night-specific value suitable for the selected activity.
    std::optional<double> cloudCoverNightEstimate;
    // True when the value is only a coarse evening sample, not a full-night mean.
    bool cloudCoverIsApproximate{false};
    std::optional<double> cloudCoverDailyMean;
    std::string cloudCoverDescription;
    std::optional<SeasonalModelPeriod> seasonalModelPeriod;
    std::vector<ClimateModelDailyValues> climateModels;
    std::optional<DailyHistoricalClimatology> historicalClimatology;

    [[nodiscard]] bool hasData() const noexcept;
    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] std::string sourceDescriptionRu() const;
};

/** @brief Unified weather information for an inclusive date range. */
struct WeatherOutlook {
    City city;
    std::string fromDate;
    std::string toDate;
    std::vector<WeatherOutlookDay> days;

    [[nodiscard]] bool isValid() const noexcept;
};

} // namespace daypick::domain
