#include "daypick/services/recommendation_service.h"

#include "daypick/domain/activity_profile.h"
#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace daypick::services {
namespace {

using Date = std::chrono::year_month_day;
using Days = std::chrono::sys_days;

Date parseDate(const std::string& value) {
    if (!HoroscopeService::isValidDate(value)) {
        throw std::invalid_argument("Dates must be valid calendar dates in YYYY-MM-DD format");
    }

    const int year = std::stoi(value.substr(0, 4));
    const unsigned int month = static_cast<unsigned int>(std::stoi(value.substr(5, 2)));
    const unsigned int day = static_cast<unsigned int>(std::stoi(value.substr(8, 2)));
    return Date{std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}};
}

std::string formatDate(const Date& date) {
    const int year = static_cast<int>(date.year());
    const unsigned int month = static_cast<unsigned int>(date.month());
    const unsigned int day = static_cast<unsigned int>(date.day());

    const auto twoDigits = [](unsigned int value) {
        return value < 10 ? "0" + std::to_string(value) : std::to_string(value);
    };
    return std::to_string(year) + "-" + twoDigits(month) + "-" + twoDigits(day);
}

int weatherWeightPercent(domain::WeatherDataSource source) noexcept {
    switch (source) {
    case domain::WeatherDataSource::DetailedForecast:
        return 80;
    case domain::WeatherDataSource::SeasonalForecast:
        return 70;
    case domain::WeatherDataSource::ClimateProjection:
        return 60;
    case domain::WeatherDataSource::HistoricalClimatology:
        return 50;
    }
    return 50;
}

double rangeScore(double value,
                  double comfortMin,
                  double comfortMax,
                  double hardMin,
                  double hardMax) noexcept {
    if (value >= comfortMin && value <= comfortMax) {
        return 100.0;
    }
    if (value < comfortMin) {
        if (value <= hardMin) {
            return 0.0;
        }
        return 100.0 * (value - hardMin) / (comfortMin - hardMin);
    }
    if (value >= hardMax) {
        return 0.0;
    }
    return 100.0 * (hardMax - value) / (hardMax - comfortMax);
}

double upperLimitScore(double value, double zeroScoreAt) noexcept {
    if (value <= 0.0) {
        return 100.0;
    }
    if (value >= zeroScoreAt) {
        return 0.0;
    }
    return 100.0 * (1.0 - value / zeroScoreAt);
}

std::string weekdayName(unsigned int isoWeekday) {
    constexpr std::array<const char*, 7> names{
        "понедельник", "вторник", "среда", "четверг",
        "пятница", "суббота", "воскресенье"
    };
    return isoWeekday >= 1 && isoWeekday <= names.size()
        ? names[isoWeekday - 1] : std::string{};
}

struct WeatherEvaluation {
    std::optional<double> totalScore;
    std::optional<bool> meetsHardWeatherLimits;
    std::vector<domain::RecommendationFactor> factors;
    std::vector<std::string> explanations;
    std::vector<std::string> warnings;
    bool hasMissingFactor{false};
    bool hasApproximateFactor{false};
    bool hasHardLimitViolation{false};
};

WeatherEvaluation evaluateWeather(const domain::ActivityProfile& profile,
                                  const domain::WeatherOutlookDay& day) {
    WeatherEvaluation result;
    double weightedScore = 0.0;
    double availableWeight = 0.0;

    const auto addAvailableFactor = [&](std::string id,
                                        std::optional<double> value,
                                        std::string unit,
                                        double weight,
                                        double score,
                                        std::string explanation,
                                        bool countsAsHardLimit) {
        result.factors.push_back(domain::RecommendationFactor{
            std::move(id), score, value, std::move(unit),
            static_cast<int>(std::lround(weight * 100.0)), explanation
        });
        weightedScore += score * weight;
        availableWeight += weight;
        if (countsAsHardLimit && score <= 0.0) {
            result.hasHardLimitViolation = true;
        }
        result.explanations.push_back(std::move(explanation));
    };

    const auto addMissingFactor = [&](const std::string& id,
                                      double weight,
                                      const std::string& explanation) {
        result.hasMissingFactor = true;
        result.factors.push_back(domain::RecommendationFactor{
            id, std::nullopt, std::nullopt, {},
            static_cast<int>(std::lround(weight * 100.0)), explanation
        });
        result.warnings.push_back(explanation);
    };

    const auto* temperatureCriterion = domain::findActivityCriterion(profile, "temperature");
    if (temperatureCriterion != nullptr && temperatureCriterion->enabled) {
        std::optional<double> temperature = day.temperatureMean;
        if (!temperature.has_value() && day.temperatureMin.has_value() &&
            day.temperatureMax.has_value()) {
            temperature = (*day.temperatureMin + *day.temperatureMax) / 2.0;
        } else if (!temperature.has_value() && day.temperatureMin.has_value()) {
            temperature = day.temperatureMin;
        } else if (!temperature.has_value() && day.temperatureMax.has_value()) {
            temperature = day.temperatureMax;
        }

        if (temperature.has_value()) {
            const double score = rangeScore(*temperature,
                                            temperatureCriterion->comfortMin,
                                            temperatureCriterion->comfortMax,
                                            temperatureCriterion->hardMin,
                                            temperatureCriterion->hardMax);
            addAvailableFactor(
                "temperature", temperature, "°C", temperatureCriterion->weight, score,
                "Средняя температура " + std::to_string(*temperature) +
                    " °C; оценка комфорта " +
                    std::to_string(static_cast<int>(std::lround(score))) + "/100.", true);
            if (*temperature <= temperatureCriterion->hardMin) {
                result.warnings.push_back(
                    "Температура " + std::to_string(*temperature) +
                    " °C достигла или опустилась ниже минимального погодного порога " +
                    std::to_string(temperatureCriterion->hardMin) + " °C для активности «" +
                    profile.nameRu + "».");
            } else if (*temperature >= temperatureCriterion->hardMax) {
                result.warnings.push_back(
                    "Температура " + std::to_string(*temperature) +
                    " °C достигла или превысила максимальный погодный порог " +
                    std::to_string(temperatureCriterion->hardMax) + " °C для активности «" +
                    profile.nameRu + "».");
            }
        } else {
            addMissingFactor("temperature", temperatureCriterion->weight,
                             "Температура для этой даты отсутствует.");
        }
    }

    const auto* precipitationCriterion = domain::findActivityCriterion(profile, "precipitation");
    if (precipitationCriterion != nullptr && precipitationCriterion->enabled) {
        std::optional<double> precipitation;
        std::string precipitationUnit;
        std::string precipitationExplanation;
        double precipitationScore = 0.0;

        if (day.source == domain::WeatherDataSource::DetailedForecast &&
            day.precipitationProbabilityMax.has_value()) {
            precipitation = day.precipitationProbabilityMax;
            precipitationUnit = "%";
            precipitationScore = upperLimitScore(
                *precipitation, precipitationCriterion->detailedForecastLimit);
            precipitationExplanation = "Максимальная вероятность осадков " +
                std::to_string(*precipitation) + "%; оценка " +
                std::to_string(static_cast<int>(std::lround(precipitationScore))) + "/100.";
        } else if (day.source == domain::WeatherDataSource::HistoricalClimatology &&
                   day.historicalClimatology.has_value() &&
                   day.historicalClimatology->wetDayFrequencyPercent.has_value()) {
            precipitation = day.historicalClimatology->wetDayFrequencyPercent;
            precipitationUnit = "% исторических влажных дней";
            precipitationScore = upperLimitScore(
                *precipitation, precipitationCriterion->historicalWetDayFrequencyLimitPercent);
            precipitationExplanation = "В исторической базе влажные дни встречались в " +
                std::to_string(*precipitation) +
                "% наблюдений этого календарного дня; это частота в прошлом, а не вероятность дождя в выбранную дату. Предельная частота для профиля: " +
                std::to_string(precipitationCriterion->historicalWetDayFrequencyLimitPercent) + "%.";
        } else if (day.precipitationSum.has_value()) {
            precipitation = day.precipitationSum;
            precipitationUnit = "мм";
            precipitationScore = upperLimitScore(
                *precipitation, precipitationCriterion->longRangeLimit);
            precipitationExplanation = "Оценка по сумме осадков " +
                std::to_string(*precipitation) + " мм; это не вероятность дождя.";
        }

        if (precipitation.has_value()) {
            addAvailableFactor("precipitation", precipitation, precipitationUnit,
                               precipitationCriterion->weight, precipitationScore,
                               std::move(precipitationExplanation), true);
            if (precipitationScore <= 0.0) {
                result.warnings.push_back(
                    "Показатель осадков достиг предельного значения для активности «" +
                    profile.nameRu + "»; такая дата не проходит погодные ограничения.");
            }
        } else {
            addMissingFactor("precipitation", precipitationCriterion->weight,
                             "Показатель осадков для этой даты отсутствует.");
        }
    }

    const auto* windCriterion = domain::findActivityCriterion(profile, "wind");
    if (windCriterion != nullptr && windCriterion->enabled) {
        std::optional<double> wind;
        std::string windUnit;
        if (day.source == domain::WeatherDataSource::DetailedForecast) {
            wind = day.windSpeedMax;
            windUnit = "км/ч, максимум";
        } else {
            wind = day.windSpeedMean;
            windUnit = "км/ч, среднее";
        }

        if (wind.has_value()) {
            const double score = *wind <= windCriterion->comfortMax
                ? 100.0
                : (*wind >= windCriterion->hardMax
                    ? 0.0
                    : 100.0 * (windCriterion->hardMax - *wind) /
                          (windCriterion->hardMax - windCriterion->comfortMax));
            addAvailableFactor(
                "wind", wind, windUnit, windCriterion->weight, score,
                "Скорость ветра " + std::to_string(*wind) + " км/ч (" +
                    (day.source == domain::WeatherDataSource::DetailedForecast
                        ? "максимум" : "среднее") + "); оценка " +
                    std::to_string(static_cast<int>(std::lround(score))) + "/100.", true);
            if (score <= 0.0) {
                result.warnings.push_back(
                    "Скорость ветра достигла или превысила максимальный погодный порог " +
                    std::to_string(windCriterion->hardMax) + " км/ч для активности «" +
                    profile.nameRu + "».");
            }
        } else {
            addMissingFactor("wind", windCriterion->weight,
                             "Показатель скорости ветра для этой даты отсутствует.");
        }
    }

    const auto* cloudCriterion = domain::findActivityCriterion(profile, "cloud_cover");
    if (cloudCriterion != nullptr && cloudCriterion->enabled) {
        if (day.cloudCoverNightEstimate.has_value()) {
            const double value = *day.cloudCoverNightEstimate;
            const double score = value <= cloudCriterion->comfortMax
                ? 100.0
                : (value >= cloudCriterion->hardMax
                    ? 0.0
                    : 100.0 * (cloudCriterion->hardMax - value) /
                          (cloudCriterion->hardMax - cloudCriterion->comfortMax));
            const std::string description = day.cloudCoverDescription.empty()
                ? "Вечерняя облачность " + std::to_string(value) + "%"
                : day.cloudCoverDescription + " " + std::to_string(value) + "%";
            addAvailableFactor("cloud_cover", value, "%", cloudCriterion->weight,
                               score, description + "; оценка " +
                                   std::to_string(static_cast<int>(std::lround(score))) + "/100.",
                               !day.cloudCoverIsApproximate);
            if (day.cloudCoverIsApproximate) {
                result.hasApproximateFactor = true;
                result.warnings.push_back(
                    "Для активности «" + profile.nameRu +
                    "» облачность оценена по одному сезонному срезу около 18:00; "
                    "он не подтверждает условия на протяжении всей ночи.");
            }
            if (score <= 0.0) {
                if (day.cloudCoverIsApproximate) {
                    result.warnings.push_back(
                        "Вечерний срез облачности достиг предельного значения " +
                        std::to_string(cloudCriterion->hardMax) +
                        "%; это ухудшает ориентировочную оценку, но не подтверждает условия на всю ночь.");
                } else {
                    result.warnings.push_back(
                        "Облачность достигла предельного значения " +
                        std::to_string(cloudCriterion->hardMax) +
                        "% для активности «" + profile.nameRu + "».");
                }
            }
        } else {
            std::string explanation = "Ночная облачность для этой даты отсутствует.";
            if (day.source == domain::WeatherDataSource::ClimateProjection) {
                explanation = day.cloudCoverDailyMean.has_value()
                    ? "Среднесуточная облачность CMIP6 составляет " +
                          std::to_string(*day.cloudCoverDailyMean) +
                          "%, но этот показатель не заменяет ночную облачность."
                    : "Ночная облачность недоступна в виде среднесуточной климатической проекции.";
            } else if (day.source == domain::WeatherDataSource::SeasonalForecast) {
                explanation = "Подходящие данные об облачности для ночного периода сезонной модели отсутствуют.";
            }
            addMissingFactor("cloud_cover", cloudCriterion->weight, explanation);
        }
    }

    if (availableWeight > 0.0) {
        result.totalScore = weightedScore / availableWeight;
    } else {
        result.warnings.push_back("Недостаточно погодных данных для расчёта погодной оценки.");
    }

    if (!result.factors.empty() && result.hasMissingFactor && result.totalScore.has_value()) {
        result.warnings.push_back(
            "Погодная оценка рассчитана по доступным показателям; отсутствующие факторы не учитывались.");
    }

    if (result.hasHardLimitViolation) {
        result.meetsHardWeatherLimits = false;
    } else if (result.hasMissingFactor || result.hasApproximateFactor) {
        result.meetsHardWeatherLimits = std::nullopt;
    } else if (availableWeight > 0.0) {
        result.meetsHardWeatherLimits = true;
    }
    return result;
}

std::string sourceWarning(domain::WeatherDataSource source) {
    switch (source) {
    case domain::WeatherDataSource::DetailedForecast:
        return {};
    case domain::WeatherDataSource::SeasonalForecast:
        return "Сезонная модель показывает общие тенденции; это не точный локальный прогноз для конкретного места.";
    case domain::WeatherDataSource::ClimateProjection:
        return "Используется климатическая проекция CMIP6. Значения усредняют доступные модели и не являются прогнозом погоды на конкретный день.";
    case domain::WeatherDataSource::HistoricalClimatology:
        return "Используется историческая климатология ERA5 за 1991–2020 годы. Это типичные условия прошлого, а не прогноз на выбранную дату.";
    }
    return "Источник погодных данных имеет ограничения.";
}

} // namespace

RecommendationService::RecommendationService(WeatherService& weatherService,
                                             IWeatherOutlookService& weatherOutlookService,
                                             SettingsService& settingsService,
                                             HoroscopeService& horoscopeService)
    : RecommendationService(weatherService, weatherOutlookService, settingsService,
                            horoscopeService, nullptr) {}

RecommendationService::RecommendationService(WeatherService& weatherService,
                                             IWeatherOutlookService& weatherOutlookService,
                                             SettingsService& settingsService,
                                             HoroscopeService& horoscopeService,
                                             ActivityProfileService* activityProfileService)
    : weatherService_(weatherService),
      weatherOutlookService_(weatherOutlookService),
      settingsService_(settingsService),
      horoscopeService_(horoscopeService),
      activityProfileService_(activityProfileService) {}

domain::RecommendationResult RecommendationService::recommend(
    const domain::RecommendationRequest& request) {
    std::optional<domain::ActivityProfile> customProfile;
    const domain::ActivityProfile* profile = domain::findActivityProfile(request.activity);
    if (profile == nullptr && activityProfileService_ != nullptr) {
        customProfile = activityProfileService_->getProfile(request.activity);
        if (customProfile.has_value()) {
            profile = &*customProfile;
        }
    }
    if (profile == nullptr) {
        throw std::invalid_argument(
            "Select one of the five built-in activities or a saved custom activity profile");
    }

    if (request.limit < 1 || request.limit > 10) {
        throw std::invalid_argument("Recommendation limit must be from 1 to 10");
    }

    const Date from = parseDate(request.fromDate);
    const Date to = parseDate(request.toDate);
    if (Days{to} < Days{from}) {
        throw std::invalid_argument("The 'to' date must not be earlier than the 'from' date");
    }

    const std::string today = HoroscopeService::currentDate();
    if (Days{from} < Days{parseDate(today)}) {
        throw std::invalid_argument("Recommendation dates must not be in the past");
    }

    const auto numberOfDays = (Days{to} - Days{from}).count() + 1;
    if (numberOfDays > 366) {
        throw std::invalid_argument("A recommendation period must not exceed 366 days");
    }

    const domain::UserSettings settings = settingsService_.getSettings();
    if (settings.city().empty()) {
        throw std::invalid_argument("Select a city in user settings before requesting recommendations");
    }

    const auto cities = weatherService_.searchCities(settings.city(), 1);
    if (cities.empty()) {
        throw CityNotFoundError("The city saved in user settings could not be found");
    }

    const domain::City& city = cities.front();
    const domain::WeatherOutlook outlook = weatherOutlookService_.getOutlook(
        city, request.fromDate, request.toDate);

    domain::RecommendationResult result;
    result.activity = std::string(profile->id);
    result.activityName = profile->nameRu;
    result.fromDate = request.fromDate;
    result.toDate = request.toDate;
    result.city = city;

    const auto& preferredWeekdays = settings.preferredWeekdays();

    for (std::int64_t offset = 0; offset < numberOfDays; ++offset) {
        const Date currentDate{Days{from} + std::chrono::days{offset}};
        const std::string dateText = formatDate(currentDate);
        const auto weatherIt = std::find_if(
            outlook.days.begin(), outlook.days.end(),
            [&dateText](const domain::WeatherOutlookDay& day) { return day.date == dateText; });

        domain::WeatherOutlookDay weatherDay;
        weatherDay.date = dateText;
        if (weatherIt != outlook.days.end()) {
            weatherDay = *weatherIt;
        }

        const unsigned int isoWeekday = std::chrono::weekday{Days{currentDate}}.iso_encoding();
        const std::size_t weekdayIndex = static_cast<std::size_t>(isoWeekday - 1);
        domain::DayRecommendation recommendation;
        recommendation.date = dateText;
        recommendation.weekday = weekdayName(isoWeekday);
        recommendation.preferredWeekday = preferredWeekdays[weekdayIndex];
        recommendation.weatherSource = weatherDay.source;
        recommendation.weatherSourceDescription = weatherDay.sourceDescriptionRu();
        recommendation.weatherWeightPercent = weatherWeightPercent(weatherDay.source);
        recommendation.weekdayWeightPercent = 100 - recommendation.weatherWeightPercent;

        WeatherEvaluation weatherEvaluation = evaluateWeather(*profile, weatherDay);
        recommendation.weatherScore = weatherEvaluation.totalScore;
        recommendation.meetsHardWeatherLimits = weatherEvaluation.meetsHardWeatherLimits;
        recommendation.factors = std::move(weatherEvaluation.factors);
        recommendation.explanations = std::move(weatherEvaluation.explanations);
        recommendation.warnings = std::move(weatherEvaluation.warnings);

        recommendation.explanations.push_back(
            recommendation.preferredWeekday
                ? "Этот день недели отмечен как предпочтительный; оценка фактора дня недели — 100/100."
                : "Этот день недели не отмечен как предпочтительный; оценка фактора дня недели — 60/100.");
        recommendation.explanations.push_back(
            "В итоговой оценке вес погоды составляет " +
            std::to_string(recommendation.weatherWeightPercent) + "%, а предпочтения дня недели — " +
            std::to_string(recommendation.weekdayWeightPercent) + "%."
        );

        const std::string sourceNotice = sourceWarning(weatherDay.source);
        if (!sourceNotice.empty()) {
            recommendation.warnings.push_back(sourceNotice);
        }

        if (recommendation.weatherScore.has_value()) {
            const double weekdayScore = recommendation.preferredWeekday ? 100.0 : 60.0;
            const double weatherWeight =
                static_cast<double>(recommendation.weatherWeightPercent) / 100.0;
            const double weekdayWeight =
                static_cast<double>(recommendation.weekdayWeightPercent) / 100.0;
            const double totalScore = *recommendation.weatherScore * weatherWeight +
                                      weekdayScore * weekdayWeight;
            recommendation.score = static_cast<int>(std::lround(totalScore));
        } else {
            recommendation.warnings.push_back(
                "Итоговая оценка не рассчитана, так как погодных показателей недостаточно.");
        }

        result.recommendations.push_back(std::move(recommendation));
    }

    std::stable_sort(result.recommendations.begin(), result.recommendations.end(),
        [](const domain::DayRecommendation& left, const domain::DayRecommendation& right) {
            const auto suitabilityRank = [](const std::optional<bool>& value) {
                if (!value.has_value()) {
                    return 1; // Unknown suitability follows confirmed suitable dates.
                }
                return *value ? 0 : 2;
            };
            const int leftSuitability = suitabilityRank(left.meetsHardWeatherLimits);
            const int rightSuitability = suitabilityRank(right.meetsHardWeatherLimits);
            if (leftSuitability != rightSuitability) {
                return leftSuitability < rightSuitability;
            }
            if (left.score.has_value() != right.score.has_value()) {
                return left.score.has_value();
            }
            if (left.score.has_value() && right.score.has_value() &&
                left.score.value() != right.score.value()) {
                return left.score.value() > right.score.value();
            }
            return left.date < right.date;
        });

    const bool hasSuitableDate = std::any_of(
        result.recommendations.begin(), result.recommendations.end(),
        [](const domain::DayRecommendation& day) {
            return day.meetsHardWeatherLimits.has_value() && *day.meetsHardWeatherLimits;
        });
    const bool hasUnknownSuitability = std::any_of(
        result.recommendations.begin(), result.recommendations.end(),
        [](const domain::DayRecommendation& day) {
            return !day.meetsHardWeatherLimits.has_value();
        });

    if (hasSuitableDate) {
        result.hasDatesMeetingHardLimits = true;
    } else if (hasUnknownSuitability) {
        result.hasDatesMeetingHardLimits = std::nullopt;
        result.warnings.push_back(
            "Недостаточно погодных данных, чтобы подтвердить наличие подходящих дат для активности. "
            "Возвращённые варианты требуют дополнительной проверки.");
    } else {
        result.hasDatesMeetingHardLimits = false;
        result.warnings.push_back(
            "В выбранном периоде нет дат, прошедших жёсткие погодные ограничения для активности «" +
            std::string(profile->nameRu) + "». Ниже показаны наименее неблагоприятные варианты, "
            "но их не следует считать полностью подходящими для этой активности.");
    }

    if (result.recommendations.size() > static_cast<std::size_t>(request.limit)) {
        result.recommendations.resize(static_cast<std::size_t>(request.limit));
    }

    const std::string& zodiacSign = settings.zodiacSign();
    if (zodiacSign.empty()) {
        result.warnings.push_back(
            "Знак зодиака не настроен; гороскоп не добавлен к рекомендациям.");
    } else {
        const std::size_t horoscopeCount = std::min<std::size_t>(3, result.recommendations.size());
        for (std::size_t index = 0; index < horoscopeCount; ++index) {
            try {
                result.recommendations[index].horoscope = horoscopeService_.getHoroscope(
                    zodiacSign, result.recommendations[index].date, "ru");
            } catch (const infrastructure::HoroscopeProviderError&) {
                const std::string warning =
                    "Гороскоп временно недоступен; погодная рекомендация сохранена без него.";
                result.recommendations[index].warnings.push_back(warning);
                if (result.warnings.empty() || result.warnings.back() != warning) {
                    result.warnings.push_back(warning);
                }
            }
        }
        result.warnings.push_back(
            "Гороскоп показывается только как развлекательная информация и не влияет на числовую оценку.");
    }

    const bool containsLongRangeSource = std::any_of(
        result.recommendations.begin(), result.recommendations.end(),
        [](const domain::DayRecommendation& day) {
            return day.weatherSource != domain::WeatherDataSource::DetailedForecast;
        });
    if (containsLongRangeSource) {
        result.warnings.push_back(
            "Балл — эвристическая оценка пригодности даты, а не вероятность хорошей погоды или показатель точности источника.");
    }

    return result;
}

} // namespace daypick::services
