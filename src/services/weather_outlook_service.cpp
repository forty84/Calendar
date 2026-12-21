#include "daypick/services/weather_outlook_service.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <numeric>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace daypick::services {
namespace {

constexpr std::chrono::days kDetailedForecastDays{16};
constexpr std::chrono::days kSeasonalForecastDays{217};
constexpr std::size_t kMaximumOutlookDays = 366;
constexpr const char* kClimateLastDate = "2050-12-31";

std::chrono::sys_days parseDate(const std::string& value, const char* fieldName) {
    const bool hasValidShape = value.size() == 10 && value[4] == '-' && value[7] == '-';
    if (!hasValidShape) {
        throw std::invalid_argument(std::string("'") + fieldName +
                                    "' must be a valid date in YYYY-MM-DD format");
    }
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (index != 4 && index != 7 && (value[index] < '0' || value[index] > '9')) {
            throw std::invalid_argument(std::string("'") + fieldName +
                                        "' must be a valid date in YYYY-MM-DD format");
        }
    }
    const int year = std::stoi(value.substr(0, 4));
    const unsigned month = static_cast<unsigned>(std::stoi(value.substr(5, 2)));
    const unsigned day = static_cast<unsigned>(std::stoi(value.substr(8, 2)));
    const std::chrono::year_month_day parsed{
        std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}
    };
    if (!parsed.ok()) {
        throw std::invalid_argument(std::string("'") + fieldName +
                                    "' must be a valid date in YYYY-MM-DD format");
    }
    return std::chrono::sys_days{parsed};
}

std::string formatDate(std::chrono::sys_days value) {
    const std::chrono::year_month_day date{value};
    std::ostringstream result;
    result << std::setfill('0') << std::setw(4) << static_cast<int>(date.year())
           << '-' << std::setw(2) << static_cast<unsigned>(date.month())
           << '-' << std::setw(2) << static_cast<unsigned>(date.day());
    return result.str();
}

std::string monthDay(const std::string& date) {
    return date.substr(5, 5);
}

domain::WeatherOutlookDay fromDetailedForecast(const domain::DailyForecast& source) {
    domain::WeatherOutlookDay result;
    result.date = source.date;
    result.source = domain::WeatherDataSource::DetailedForecast;
    result.weatherCode = source.weatherCode;
    result.temperatureMin = source.temperatureMin;
    result.temperatureMax = source.temperatureMax;
    result.precipitationProbabilityMax = source.precipitationProbabilityMax;
    result.precipitationSum = source.precipitationSum;
    result.windSpeedMax = source.windSpeedMax;
    result.cloudCoverNightEstimate = source.cloudCoverNightMean;
    if (result.cloudCoverNightEstimate.has_value()) {
        result.cloudCoverDescription =
            "Средняя облачность за местную ночь от заката до следующего восхода по почасовому прогнозу.";
    }
    return result;
}

domain::WeatherOutlookDay fromSeasonalForecast(const domain::DailyWeatherOutlook& source) {
    domain::WeatherOutlookDay result;
    result.date = source.date;
    result.source = domain::WeatherDataSource::SeasonalForecast;
    result.weatherCode = source.weatherCode;
    result.temperatureMin = source.temperatureMin;
    result.temperatureMean = source.temperatureMean;
    result.temperatureMax = source.temperatureMax;
    result.precipitationSum = source.precipitationSum;
    result.windSpeedMean = source.windSpeedMean;
    result.cloudCoverNightEstimate = source.cloudCoverEveningSample;
    if (result.cloudCoverNightEstimate.has_value()) {
        result.cloudCoverIsApproximate = true;
        result.cloudCoverDescription =
            "Приближённая оценка облачности по 6-часовой сезонной модели (срез около 18:00 местного времени); это не среднее за всю ночь.";
    } else {
        result.cloudCoverDescription =
            "Сезонный показатель облачности отсутствует для этой даты.";
    }
    result.seasonalModelPeriod = source.modelPeriod;
    return result;
}

template <typename Member>
std::optional<double> averageModelValue(
    const std::vector<domain::ClimateModelDailyValues>& models,
    Member member) {
    double sum = 0.0;
    std::size_t count = 0;
    for (const auto& model : models) {
        const auto& value = model.*member;
        if (value.has_value()) {
            sum += *value;
            ++count;
        }
    }
    if (count == 0) {
        return std::nullopt;
    }
    return sum / static_cast<double>(count);
}

domain::WeatherOutlookDay fromClimateProjection(
    const domain::DailyClimateProjection& source) {
    domain::WeatherOutlookDay result;
    result.date = source.date;
    result.source = domain::WeatherDataSource::ClimateProjection;
    result.climateModels = source.models;
    result.temperatureMin = averageModelValue(
        source.models, &domain::ClimateModelDailyValues::temperatureMin);
    result.temperatureMean = averageModelValue(
        source.models, &domain::ClimateModelDailyValues::temperatureMean);
    result.temperatureMax = averageModelValue(
        source.models, &domain::ClimateModelDailyValues::temperatureMax);
    result.precipitationSum = averageModelValue(
        source.models, &domain::ClimateModelDailyValues::precipitationSum);
    result.windSpeedMean = averageModelValue(
        source.models, &domain::ClimateModelDailyValues::windSpeedMean);
    result.cloudCoverDailyMean = averageModelValue(
        source.models, &domain::ClimateModelDailyValues::cloudCoverMean);
    result.cloudCoverDescription = result.cloudCoverDailyMean.has_value()
        ? "Среднесуточная облачность CMIP6 составляет " +
              std::to_string(*result.cloudCoverDailyMean) +
              "%; она не используется как вечерняя или ночная оценка."
        : "CMIP6 предоставляет только среднесуточную облачность; для вечерней оценки данных нет.";
    return result;
}

domain::WeatherOutlookDay unavailableClimateDay(const std::string& date) {
    domain::WeatherOutlookDay result;
    result.date = date;
    result.source = domain::WeatherDataSource::ClimateProjection;
    return result;
}

domain::WeatherOutlookDay fromHistoricalClimatology(
    const std::string& date,
    const domain::DailyHistoricalClimatology& source) {
    domain::WeatherOutlookDay result;
    result.date = date;
    result.source = domain::WeatherDataSource::HistoricalClimatology;
    result.weatherCode = source.commonWeatherCode;
    result.temperatureMin = source.temperatureMinAverage;
    result.temperatureMean = source.temperatureMeanAverage;
    result.temperatureMax = source.temperatureMaxAverage;
    result.precipitationSum = source.precipitationAverage;
    result.windSpeedMean = source.windSpeedMeanAverage;
    result.cloudCoverNightEstimate = source.cloudCoverNightMeanAverage;
    result.cloudCoverDescription = source.cloudCoverNightMeanAverage.has_value()
        ? "Средняя облачность за местную ночь от заката до следующего восхода по ERA5, климатическая норма 1991–2020."
        : "В исторической базе недостаточно вечерних почасовых данных об облачности.";
    result.historicalClimatology = source;
    return result;
}

domain::WeatherOutlookDay unavailableHistoricalDay(const std::string& date) {
    domain::DailyHistoricalClimatology empty;
    empty.monthDay = monthDay(date);
    return fromHistoricalClimatology(date, empty);
}

} // namespace

WeatherOutlookService::WeatherOutlookService(
    WeatherService& weatherService,
    infrastructure::ISeasonalWeatherProvider& seasonalProvider,
    infrastructure::IClimateWeatherProvider& climateProvider,
    infrastructure::IHistoricalClimateProvider& historicalProvider)
    : weatherService_(weatherService),
      seasonalProvider_(seasonalProvider),
      climateProvider_(climateProvider),
      historicalProvider_(historicalProvider) {}

std::string WeatherOutlookService::seasonalCacheKey(
    const domain::City& city, const std::string& startDate) {
    std::ostringstream key;
    key << std::fixed << std::setprecision(6)
        << city.latitude << '|' << city.longitude << '|'
        << (city.timezone.empty() ? "auto" : city.timezone) << '|' << startDate;
    return key.str();
}

std::string WeatherOutlookService::climateCacheKey(
    const domain::City& city,
    const std::string& fromDate,
    const std::string& toDate) {
    std::ostringstream key;
    key << std::fixed << std::setprecision(6)
        << city.latitude << '|' << city.longitude << '|'
        << (city.timezone.empty() ? "auto" : city.timezone) << '|'
        << fromDate << '|' << toDate;
    return key.str();
}

std::string WeatherOutlookService::historicalCacheKey(const domain::City& city) {
    std::ostringstream key;
    key << std::fixed << std::setprecision(6)
        << city.latitude << '|' << city.longitude << '|'
        << (city.timezone.empty() ? "auto" : city.timezone);
    return key.str();
}

domain::SeasonalWeatherOutlook WeatherOutlookService::getSeasonalOutlook(
    const domain::City& city, const std::string& startDate) {
    const std::string key = seasonalCacheKey(city, startDate);
    if (const auto cached = seasonalCache_.get(key); cached.has_value()) {
        return *cached;
    }

    auto outlook = seasonalProvider_.getSeasonalOutlook(city, 217);
    if (!outlook.isValid()) {
        throw std::runtime_error("Seasonal weather provider returned an invalid outlook");
    }
    seasonalCache_.put(key, outlook, std::chrono::minutes(360));
    return outlook;
}

domain::ClimateWeatherProjection WeatherOutlookService::getClimateProjection(
    const domain::City& city,
    const std::string& fromDate,
    const std::string& toDate) {
    const std::string key = climateCacheKey(city, fromDate, toDate);
    if (const auto cached = climateCache_.get(key); cached.has_value()) {
        return *cached;
    }

    auto projection = climateProvider_.getClimateProjection(city, fromDate, toDate);
    if (!projection.isValid()) {
        throw std::runtime_error("Climate weather provider returned an invalid projection");
    }
    climateCache_.put(key, projection, std::chrono::hours(24));
    return projection;
}

domain::HistoricalWeatherClimatology WeatherOutlookService::getHistoricalClimatology(
    const domain::City& city) {
    const std::string key = historicalCacheKey(city);
    if (const auto cached = historicalCache_.get(key); cached.has_value()) {
        return *cached;
    }

    auto climatology = historicalProvider_.getClimatology(city);
    if (!climatology.isValid()) {
        throw std::runtime_error("Historical climate provider returned an invalid climatology");
    }
    // The 1991-2020 baseline is stable; cache the complete 365/366-day table
    // for 30 days so future date lookups do not download 30 years repeatedly.
    historicalCache_.put(key, climatology, std::chrono::hours(24 * 30));
    return climatology;
}

domain::WeatherOutlook WeatherOutlookService::getOutlook(
    const domain::City& city,
    const std::string& fromDate,
    const std::string& toDate) {
    if (!city.isValid()) {
        throw std::invalid_argument("A valid city is required to request weather information");
    }

    const auto requestedFrom = parseDate(fromDate, "fromDate");
    const auto requestedTo = parseDate(toDate, "toDate");
    if (requestedFrom > requestedTo) {
        throw std::invalid_argument("fromDate must be on or before toDate");
    }
    const auto requestedDayCount = (requestedTo - requestedFrom).count() + 1;
    if (requestedDayCount > static_cast<std::chrono::days::rep>(kMaximumOutlookDays)) {
        throw std::invalid_argument("A single weather outlook request cannot exceed 366 days");
    }

    // Use the selected city's local forecast date instead of the server timezone.
    const auto detailed = weatherService_.getForecast(city, 16);
    if (detailed.days.empty()) {
        throw std::runtime_error("Weather service returned an empty detailed forecast");
    }
    const auto today = parseDate(detailed.days.front().date, "forecast start date");
    if (requestedFrom < today) {
        throw std::invalid_argument("Weather outlook currently supports today and future dates only");
    }

    const auto climateLast = parseDate(kClimateLastDate, "Climate API last date");
    const auto firstDetailedDay = today;
    const auto firstSeasonalDay = today + kDetailedForecastDays;
    const auto firstClimateDay = today + kSeasonalForecastDays;
    const auto firstHistoricalDay = climateLast + std::chrono::days{1};

    const bool needsSeasonal = requestedTo >= firstSeasonalDay &&
                               requestedFrom < firstClimateDay;
    std::optional<domain::SeasonalWeatherOutlook> seasonal;
    if (needsSeasonal) {
        seasonal = getSeasonalOutlook(city, detailed.days.front().date);
    }

    const auto climateFrom = std::max(requestedFrom, firstClimateDay);
    const auto climateTo = std::min(requestedTo, climateLast);
    const bool needsClimate = climateFrom <= climateTo;
    std::optional<domain::ClimateWeatherProjection> climate;
    if (needsClimate) {
        climate = getClimateProjection(city, formatDate(climateFrom), formatDate(climateTo));
    }

    const auto historicalFrom = std::max(
        requestedFrom, std::max(firstClimateDay, firstHistoricalDay));
    const bool needsHistorical = historicalFrom <= requestedTo;
    std::optional<domain::HistoricalWeatherClimatology> historical;
    if (needsHistorical) {
        historical = getHistoricalClimatology(city);
    }

    domain::WeatherOutlook result;
    result.city = city;
    result.fromDate = fromDate;
    result.toDate = toDate;
    result.days.reserve(static_cast<std::size_t>(requestedDayCount));

    for (auto date = requestedFrom; date <= requestedTo; date += std::chrono::days{1}) {
        const std::string dateText = formatDate(date);

        if (date >= firstDetailedDay && date < firstSeasonalDay) {
            const auto detailedDay = std::find_if(
                detailed.days.begin(), detailed.days.end(), [&dateText](const auto& day) {
                    return day.date == dateText;
                });
            if (detailedDay != detailed.days.end()) {
                result.days.push_back(fromDetailedForecast(*detailedDay));
            } else {
                domain::WeatherOutlookDay unavailable;
                unavailable.date = dateText;
                unavailable.source = domain::WeatherDataSource::DetailedForecast;
                result.days.push_back(std::move(unavailable));
            }
            continue;
        }

        if (date >= firstSeasonalDay && date < firstClimateDay && seasonal.has_value()) {
            const auto seasonalDay = std::find_if(
                seasonal->days.begin(), seasonal->days.end(), [&dateText](const auto& day) {
                    return day.date == dateText;
                });
            if (seasonalDay != seasonal->days.end()) {
                result.days.push_back(fromSeasonalForecast(*seasonalDay));
            } else {
                domain::WeatherOutlookDay unavailable;
                unavailable.date = dateText;
                unavailable.source = domain::WeatherDataSource::SeasonalForecast;
                const auto offset = (date - today).count();
                unavailable.seasonalModelPeriod = offset < 46
                    ? domain::SeasonalModelPeriod::Ec46 : domain::SeasonalModelPeriod::Seas5;
                result.days.push_back(std::move(unavailable));
            }
            continue;
        }

        if (date >= firstClimateDay && date <= climateLast && climate.has_value()) {
            const auto climateDay = std::find_if(
                climate->days.begin(), climate->days.end(), [&dateText](const auto& day) {
                    return day.date == dateText;
                });
            result.days.push_back(climateDay != climate->days.end()
                ? fromClimateProjection(*climateDay) : unavailableClimateDay(dateText));
            continue;
        }

        if (date >= firstHistoricalDay && historical.has_value()) {
            const std::string key = monthDay(dateText);
            const auto historicalDay = std::find_if(
                historical->days.begin(), historical->days.end(), [&key](const auto& day) {
                    return day.monthDay == key;
                });
            result.days.push_back(historicalDay != historical->days.end()
                ? fromHistoricalClimatology(dateText, *historicalDay)
                : unavailableHistoricalDay(dateText));
            continue;
        }

        domain::WeatherOutlookDay unavailable;
        unavailable.date = dateText;
        unavailable.source = date < firstClimateDay
            ? domain::WeatherDataSource::SeasonalForecast
            : domain::WeatherDataSource::ClimateProjection;
        result.days.push_back(std::move(unavailable));
    }

    if (!result.isValid()) {
        throw std::runtime_error("Weather outlook service produced an invalid date range");
    }
    return result;
}

void WeatherOutlookService::clearCache() {
    seasonalCache_.clear();
    climateCache_.clear();
    historicalCache_.clear();
    weatherService_.clearCache();
}

} // namespace daypick::services
