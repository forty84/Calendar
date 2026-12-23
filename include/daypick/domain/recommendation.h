#pragma once

#include "daypick/domain/horoscope.h"
#include "daypick/domain/weather_outlook.h"

#include <optional>
#include <string>
#include <vector>

namespace daypick::domain {

struct RecommendationRequest {
    std::string activity;
    std::string fromDate;
    std::string toDate;
    int limit{5};
};

/** @brief One scored weather factor; score/value remain empty when unavailable. */
struct RecommendationFactor {
    std::string id;
    std::optional<double> score;
    std::optional<double> value;
    std::string unit;
    int weightPercent{0};
    std::string explanation;
};

struct DayRecommendation {
    std::string date;
    std::string weekday;
    std::optional<int> score;
    std::optional<double> weatherScore;
    bool preferredWeekday{false};
    // True means all available key weather factors stayed within hard limits.
    // Empty means the available measurements are insufficient to decide.
    std::optional<bool> meetsHardWeatherLimits;
    int weatherWeightPercent{80};
    int weekdayWeightPercent{20};
    WeatherDataSource weatherSource{WeatherDataSource::DetailedForecast};
    std::string weatherSourceDescription;
    std::vector<RecommendationFactor> factors;
    std::vector<std::string> explanations;
    std::vector<std::string> warnings;
    std::optional<Horoscope> horoscope;
};

struct RecommendationResult {
    std::string activity;
    std::string activityName;
    std::string fromDate;
    std::string toDate;
    City city;
    std::vector<DayRecommendation> recommendations;
    // Empty means missing measurements prevent a period-wide conclusion.
    std::optional<bool> hasDatesMeetingHardLimits;
    std::vector<std::string> warnings;
};

} // namespace daypick::domain
