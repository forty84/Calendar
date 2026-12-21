#include "daypick/domain/weather_outlook.h"

#include <chrono>
#include <cmath>
#include <algorithm>

namespace daypick::domain {
namespace {

bool isValidDate(const std::string& date) noexcept {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
        return false;
    }
    for (std::size_t index = 0; index < date.size(); ++index) {
        if (index == 4 || index == 7) {
            continue;
        }
        if (date[index] < '0' || date[index] > '9') {
            return false;
        }
    }
    const int year = (date[0] - '0') * 1000 + (date[1] - '0') * 100 +
                     (date[2] - '0') * 10 + (date[3] - '0');
    const unsigned month = static_cast<unsigned>((date[5] - '0') * 10 + (date[6] - '0'));
    const unsigned day = static_cast<unsigned>((date[8] - '0') * 10 + (date[9] - '0'));
    return std::chrono::year_month_day{
        std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}
    }.ok();
}

bool validOptionalTemperature(const std::optional<double>& value) noexcept {
    return !value.has_value() || std::isfinite(*value);
}

bool validOptionalNonNegative(const std::optional<double>& value) noexcept {
    return !value.has_value() || (std::isfinite(*value) && *value >= 0.0);
}

bool validOptionalWeatherCode(const std::optional<int>& value) noexcept {
    return !value.has_value() || (*value >= 0 && *value <= 99);
}

} // namespace

bool DailyWeatherOutlook::hasData() const noexcept {
    return weatherCode.has_value() || temperatureMin.has_value() ||
           temperatureMean.has_value() || temperatureMax.has_value() ||
           precipitationSum.has_value() || windSpeedMean.has_value() ||
           cloudCoverEveningSample.has_value();
}

bool DailyWeatherOutlook::isValid() const noexcept {
    if (!isValidDate(date) || !validOptionalWeatherCode(weatherCode) ||
        !validOptionalTemperature(temperatureMin) ||
        !validOptionalTemperature(temperatureMean) ||
        !validOptionalTemperature(temperatureMax) ||
        !validOptionalNonNegative(precipitationSum) ||
        !validOptionalNonNegative(windSpeedMean) ||
        !validOptionalNonNegative(cloudCoverEveningSample) ||
        (cloudCoverEveningSample.has_value() && *cloudCoverEveningSample > 100.0)) {
        return false;
    }
    if (temperatureMin.has_value() && temperatureMax.has_value() &&
        *temperatureMin > *temperatureMax) {
        return false;
    }
    if (temperatureMean.has_value() && temperatureMin.has_value() &&
        *temperatureMean < *temperatureMin) {
        return false;
    }
    if (temperatureMean.has_value() && temperatureMax.has_value() &&
        *temperatureMean > *temperatureMax) {
        return false;
    }
    return true;
}

bool SeasonalWeatherOutlook::isValid() const noexcept {
    if (!city.isValid() || timezone.empty() || model.empty() || days.empty() ||
        days.size() > 217 || !std::isfinite(gridLatitude) ||
        !std::isfinite(gridLongitude) || gridLatitude < -90.0 || gridLatitude > 90.0 ||
        gridLongitude < -180.0 || gridLongitude > 180.0) {
        return false;
    }
    if (gridElevation.has_value() && !std::isfinite(*gridElevation)) {
        return false;
    }
    for (std::size_t index = 0; index < days.size(); ++index) {
        if (!days[index].isValid() || (index > 0 && days[index - 1].date >= days[index].date)) {
            return false;
        }
    }
    return true;
}

bool ClimateModelDailyValues::hasData() const noexcept {
    return temperatureMin.has_value() || temperatureMean.has_value() ||
           temperatureMax.has_value() || precipitationSum.has_value() ||
           windSpeedMean.has_value() || cloudCoverMean.has_value();
}

bool ClimateModelDailyValues::isValid() const noexcept {
    if (model.empty() || !validOptionalTemperature(temperatureMin) ||
        !validOptionalTemperature(temperatureMean) ||
        !validOptionalTemperature(temperatureMax) ||
        !validOptionalNonNegative(precipitationSum) ||
        !validOptionalNonNegative(windSpeedMean) ||
        !validOptionalNonNegative(cloudCoverMean) ||
        (cloudCoverMean.has_value() && *cloudCoverMean > 100.0)) {
        return false;
    }
    if (temperatureMin.has_value() && temperatureMax.has_value() &&
        *temperatureMin > *temperatureMax) {
        return false;
    }
    if (temperatureMean.has_value() && temperatureMin.has_value() &&
        *temperatureMean < *temperatureMin) {
        return false;
    }
    if (temperatureMean.has_value() && temperatureMax.has_value() &&
        *temperatureMean > *temperatureMax) {
        return false;
    }
    return true;
}

bool DailyClimateProjection::hasData() const noexcept {
    return std::any_of(models.begin(), models.end(), [](const auto& model) {
        return model.hasData();
    });
}

bool DailyClimateProjection::isValid() const noexcept {
    if (!isValidDate(date)) {
        return false;
    }
    for (std::size_t index = 0; index < models.size(); ++index) {
        if (!models[index].isValid()) {
            return false;
        }
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (models[previous].model == models[index].model) {
                return false;
            }
        }
    }
    return true;
}

bool ClimateWeatherProjection::isValid() const noexcept {
    if (!city.isValid() || timezone.empty() || !isValidDate(fromDate) ||
        !isValidDate(toDate) || fromDate > toDate || days.empty() ||
        days.size() > 366 || !std::isfinite(gridLatitude) ||
        !std::isfinite(gridLongitude) || gridLatitude < -90.0 || gridLatitude > 90.0 ||
        gridLongitude < -180.0 || gridLongitude > 180.0 || requestedModels.empty()) {
        return false;
    }
    if (gridElevation.has_value() && !std::isfinite(*gridElevation)) {
        return false;
    }
    for (std::size_t index = 0; index < requestedModels.size(); ++index) {
        if (requestedModels[index].empty()) {
            return false;
        }
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (requestedModels[previous] == requestedModels[index]) {
                return false;
            }
        }
    }
    if (days.front().date < fromDate || days.back().date > toDate) {
        return false;
    }
    for (std::size_t index = 0; index < days.size(); ++index) {
        if (!days[index].isValid() || (index > 0 && days[index - 1].date >= days[index].date)) {
            return false;
        }
        for (const auto& model : days[index].models) {
            if (std::find(requestedModels.begin(), requestedModels.end(), model.model) ==
                requestedModels.end()) {
                return false;
            }
        }
    }
    return true;
}

bool DailyHistoricalClimatology::hasData() const noexcept {
    return commonWeatherCode.has_value() || temperatureMinAverage.has_value() ||
           temperatureMeanAverage.has_value() || temperatureMaxAverage.has_value() ||
           precipitationAverage.has_value() || wetDayFrequencyPercent.has_value() ||
           windSpeedMeanAverage.has_value() || cloudCoverNightMeanAverage.has_value();
}

bool DailyHistoricalClimatology::isValid() const noexcept {
    if (monthDay.size() != 5 || monthDay[2] != '-' ||
        monthDay[0] < '0' || monthDay[0] > '9' ||
        monthDay[1] < '0' || monthDay[1] > '9' ||
        monthDay[3] < '0' || monthDay[3] > '9' ||
        monthDay[4] < '0' || monthDay[4] > '9' ||
        !std::chrono::year_month_day{
            std::chrono::year{2000},
            std::chrono::month{static_cast<unsigned>((monthDay[0] - '0') * 10 + (monthDay[1] - '0'))},
            std::chrono::day{static_cast<unsigned>((monthDay[3] - '0') * 10 + (monthDay[4] - '0'))}
        }.ok()) {
        return false;
    }
    if (sampleCount < 0 || sampleCount > 30 ||
        temperatureMinSampleCount < 0 || temperatureMinSampleCount > sampleCount ||
        temperatureMeanSampleCount < 0 || temperatureMeanSampleCount > sampleCount ||
        temperatureMaxSampleCount < 0 || temperatureMaxSampleCount > sampleCount ||
        precipitationSampleCount < 0 || precipitationSampleCount > sampleCount ||
        windSpeedSampleCount < 0 || windSpeedSampleCount > sampleCount ||
        weatherCodeSampleCount < 0 || weatherCodeSampleCount > sampleCount ||
        cloudCoverNightSampleCount < 0 || cloudCoverNightSampleCount > sampleCount) {
        return false;
    }
    if (!validOptionalWeatherCode(commonWeatherCode) ||
        !validOptionalTemperature(temperatureMinAverage) ||
        !validOptionalTemperature(temperatureMeanAverage) ||
        !validOptionalTemperature(temperatureMaxAverage) ||
        !validOptionalTemperature(temperatureMeanObservedMin) ||
        !validOptionalTemperature(temperatureMeanObservedMax) ||
        !validOptionalNonNegative(precipitationAverage) ||
        !validOptionalNonNegative(windSpeedMeanAverage) ||
        !validOptionalNonNegative(wetDayFrequencyPercent) ||
        !validOptionalNonNegative(cloudCoverNightMeanAverage)) {
        return false;
    }
    if ((wetDayFrequencyPercent.has_value() && *wetDayFrequencyPercent > 100.0) ||
        (cloudCoverNightMeanAverage.has_value() &&
         *cloudCoverNightMeanAverage > 100.0)) {
        return false;
    }
    if (temperatureMeanObservedMin.has_value() && temperatureMeanObservedMax.has_value() &&
        *temperatureMeanObservedMin > *temperatureMeanObservedMax) {
        return false;
    }
    return true;
}

bool HistoricalWeatherClimatology::isValid() const noexcept {
    if (!city.isValid() || timezone.empty() || baselineStartDate != "1991-01-01" ||
        baselineEndDate != "2020-12-31" || days.empty() || days.size() > 366 ||
        !std::isfinite(gridLatitude) || !std::isfinite(gridLongitude) ||
        gridLatitude < -90.0 || gridLatitude > 90.0 ||
        gridLongitude < -180.0 || gridLongitude > 180.0) {
        return false;
    }
    if (gridElevation.has_value() && !std::isfinite(*gridElevation)) {
        return false;
    }
    for (std::size_t index = 0; index < days.size(); ++index) {
        if (!days[index].isValid() ||
            (index > 0 && days[index - 1].monthDay >= days[index].monthDay)) {
            return false;
        }
    }
    return true;
}

bool WeatherOutlookDay::hasData() const noexcept {
    if (weatherCode.has_value() || temperatureMin.has_value() ||
        temperatureMean.has_value() || temperatureMax.has_value() ||
        precipitationProbabilityMax.has_value() || precipitationSum.has_value() ||
        windSpeedMax.has_value() || windSpeedMean.has_value() ||
        cloudCoverNightEstimate.has_value() || cloudCoverDailyMean.has_value()) {
        return true;
    }
    if (std::any_of(climateModels.begin(), climateModels.end(), [](const auto& model) {
            return model.hasData();
        })) {
        return true;
    }
    return historicalClimatology.has_value() && historicalClimatology->hasData();
}

bool WeatherOutlookDay::isValid() const noexcept {
    if (!isValidDate(date) || !validOptionalWeatherCode(weatherCode) ||
        !validOptionalTemperature(temperatureMin) ||
        !validOptionalTemperature(temperatureMean) ||
        !validOptionalTemperature(temperatureMax) ||
        !validOptionalNonNegative(precipitationProbabilityMax) ||
        !validOptionalNonNegative(precipitationSum) ||
        !validOptionalNonNegative(windSpeedMax) ||
        !validOptionalNonNegative(windSpeedMean) ||
        !validOptionalNonNegative(cloudCoverNightEstimate) ||
        !validOptionalNonNegative(cloudCoverDailyMean) ||
        (cloudCoverNightEstimate.has_value() && *cloudCoverNightEstimate > 100.0) ||
        (cloudCoverDailyMean.has_value() && *cloudCoverDailyMean > 100.0) ||
        (cloudCoverIsApproximate &&
         (source != WeatherDataSource::SeasonalForecast ||
          !cloudCoverNightEstimate.has_value()))) {
        return false;
    }
    if (precipitationProbabilityMax.has_value() &&
        *precipitationProbabilityMax > 100.0) {
        return false;
    }
    // Detailed and seasonal values describe one forecast product, so their
    // min/mean/max values must be ordered. Climate scalars are averages over
    // independently available model fields; the per-model ordering is checked
    // below on each ClimateModelDailyValues object instead.
    if (source != WeatherDataSource::ClimateProjection &&
        source != WeatherDataSource::HistoricalClimatology) {
        if (temperatureMin.has_value() && temperatureMax.has_value() &&
            *temperatureMin > *temperatureMax) {
            return false;
        }
        if (temperatureMean.has_value() && temperatureMin.has_value() &&
            *temperatureMean < *temperatureMin) {
            return false;
        }
        if (temperatureMean.has_value() && temperatureMax.has_value() &&
            *temperatureMean > *temperatureMax) {
            return false;
        }
    }

    if (source == WeatherDataSource::DetailedForecast &&
        (seasonalModelPeriod.has_value() || !climateModels.empty())) {
        return false;
    }
    if (source == WeatherDataSource::SeasonalForecast &&
        (!seasonalModelPeriod.has_value() || !climateModels.empty())) {
        return false;
    }
    if (source == WeatherDataSource::ClimateProjection) {
        if (seasonalModelPeriod.has_value() || historicalClimatology.has_value()) {
            return false;
        }
        for (const auto& model : climateModels) {
            if (!model.isValid()) {
                return false;
            }
        }
    }
    if (source == WeatherDataSource::HistoricalClimatology) {
        if (seasonalModelPeriod.has_value() || !climateModels.empty() ||
            !historicalClimatology.has_value() || !historicalClimatology->isValid()) {
            return false;
        }
    } else if (historicalClimatology.has_value()) {
        return false;
    }
    return true;
}

std::string WeatherOutlookDay::sourceDescriptionRu() const {
    if (source == WeatherDataSource::DetailedForecast) {
        return "Подробный краткосрочный прогноз";
    }
    if (source == WeatherDataSource::SeasonalForecast) {
        const std::string modelName = seasonalModelPeriod == SeasonalModelPeriod::Ec46
            ? "EC46" : "SEAS5";
        return "Сезонная оценка " + modelName +
               "; региональная тенденция, не точный местный прогноз";
    }
    if (source == WeatherDataSource::ClimateProjection) {
        return "Климатическая проекция CMIP6 по нескольким моделям; не прогноз погоды на конкретный день";
    }
    return "Историческая климатическая норма ERA5 за 1991-2020 годы; не прогноз на выбранный год";
}

bool WeatherOutlook::isValid() const noexcept {
    if (!city.isValid() || !isValidDate(fromDate) || !isValidDate(toDate) ||
        fromDate > toDate || days.empty() || days.size() > 366 ||
        days.front().date != fromDate || days.back().date != toDate) {
        return false;
    }
    for (std::size_t index = 0; index < days.size(); ++index) {
        if (!days[index].isValid()) {
            return false;
        }
        if (index > 0 && days[index - 1].date >= days[index].date) {
            return false;
        }
    }
    return true;
}

} // namespace daypick::domain
