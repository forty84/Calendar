#include "daypick/infrastructure/weather/open_meteo_historical_provider.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <map>
#include <numeric>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace daypick::infrastructure {
namespace {

using Json = nlohmann::json;

constexpr const char* kHistoricalHost = "archive-api.open-meteo.com";
constexpr const char* kBaselineStart = "1991-01-01";
constexpr const char* kBaselineEnd = "2020-12-31";

std::string urlEncode(const std::string& value) {
    std::ostringstream encoded;
    encoded << std::uppercase << std::hex;
    for (const unsigned char character : value) {
        if ((character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') ||
            character == '-' || character == '_' || character == '.' || character == '~') {
            encoded << static_cast<char>(character);
        } else {
            encoded << '%' << std::setw(2) << std::setfill('0')
                    << static_cast<int>(character);
        }
    }
    return encoded.str();
}

std::optional<double> optionalArrayNumber(const Json& object,
                                          const char* key,
                                          std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size()) {
        return std::nullopt;
    }
    const auto& value = (*iterator)[index];
    if (value.is_null() || !value.is_number()) {
        return std::nullopt;
    }
    const double number = value.get<double>();
    return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
}

std::optional<int> optionalArrayInt(const Json& object,
                                    const char* key,
                                    std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size()) {
        return std::nullopt;
    }
    const auto& value = (*iterator)[index];
    if (value.is_null() || !value.is_number_integer()) {
        return std::nullopt;
    }
    const int code = value.get<int>();
    return code >= 0 && code <= 99 ? std::optional<int>(code) : std::nullopt;
}

std::string requiredArrayString(const Json& object,
                                const char* key,
                                std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size() ||
        !(*iterator)[index].is_string()) {
        throw WeatherProviderError(
            std::string("Open-Meteo Historical response is missing daily field '") + key + "'");
    }
    return (*iterator)[index].get<std::string>();
}

bool isBaselineDate(const std::string& date) {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
        return false;
    }
    for (std::size_t index = 0; index < date.size(); ++index) {
        if (index != 4 && index != 7 && (date[index] < '0' || date[index] > '9')) {
            return false;
        }
    }
    const int year = std::stoi(date.substr(0, 4));
    const unsigned month = static_cast<unsigned>(std::stoi(date.substr(5, 2)));
    const unsigned day = static_cast<unsigned>(std::stoi(date.substr(8, 2)));
    return year >= 1991 && year <= 2020 &&
        std::chrono::year_month_day{
            std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}
        }.ok();
}

Json parseResponse(const HttpResponse& response) {
    if (response.statusCode != 200) {
        throw WeatherProviderError("Open-Meteo Historical returned HTTP " +
                                   std::to_string(response.statusCode));
    }

    Json body;
    try {
        body = Json::parse(response.body);
    } catch (const Json::parse_error&) {
        throw WeatherProviderError("Open-Meteo Historical returned invalid JSON");
    }
    if (!body.is_object()) {
        throw WeatherProviderError(
            "Open-Meteo Historical returned an unexpected JSON structure");
    }
    const auto error = body.find("error");
    if (error != body.end() && error->is_boolean() && error->get<bool>()) {
        const auto reason = body.find("reason");
        const std::string message = reason != body.end() && reason->is_string()
            ? reason->get<std::string>() : "Open-Meteo Historical request failed";
        throw WeatherProviderError(message);
    }
    return body;
}

struct NumberAccumulator {
    double sum{0.0};
    int count{0};
    std::optional<double> minimum;
    std::optional<double> maximum;

    void add(double value) {
        sum += value;
        ++count;
        if (!minimum.has_value() || value < *minimum) {
            minimum = value;
        }
        if (!maximum.has_value() || value > *maximum) {
            maximum = value;
        }
    }

    [[nodiscard]] std::optional<double> average() const {
        if (count == 0) {
            return std::nullopt;
        }
        return sum / static_cast<double>(count);
    }
};

struct DayAccumulator {
    int sampleCount{0};
    NumberAccumulator temperatureMin;
    NumberAccumulator temperatureMean;
    NumberAccumulator temperatureMax;
    NumberAccumulator precipitation;
    NumberAccumulator windSpeed;
    NumberAccumulator cloudCoverNight;
    int wetDayCount{0};
    std::map<int, int> weatherCodes;

    void add(const Json& daily, std::size_t index) {
        ++sampleCount;
        const auto min = optionalArrayNumber(daily, "temperature_2m_min", index);
        const auto mean = optionalArrayNumber(daily, "temperature_2m_mean", index);
        const auto max = optionalArrayNumber(daily, "temperature_2m_max", index);
        const auto precipitationValue = optionalArrayNumber(daily, "precipitation_sum", index);
        const auto wind = optionalArrayNumber(daily, "wind_speed_10m_mean", index);
        const auto code = optionalArrayInt(daily, "weather_code", index);

        if (min.has_value()) temperatureMin.add(*min);
        if (mean.has_value()) temperatureMean.add(*mean);
        if (max.has_value()) temperatureMax.add(*max);
        if (precipitationValue.has_value()) {
            precipitation.add(*precipitationValue);
            // A day with more than 0.1 mm is counted as a wet day. This is a
            // transparent threshold for a frequency statistic, not a rain forecast.
            if (*precipitationValue > 0.1) {
                ++wetDayCount;
            }
        }
        if (wind.has_value()) windSpeed.add(*wind);
        if (code.has_value()) {
            ++weatherCodes[*code];
        }
    }

    [[nodiscard]] domain::DailyHistoricalClimatology toDomain(
        const std::string& monthDay) const {
        domain::DailyHistoricalClimatology result;
        result.monthDay = monthDay;
        result.sampleCount = sampleCount;
        result.temperatureMinSampleCount = temperatureMin.count;
        result.temperatureMeanSampleCount = temperatureMean.count;
        result.temperatureMaxSampleCount = temperatureMax.count;
        result.precipitationSampleCount = precipitation.count;
        result.windSpeedSampleCount = windSpeed.count;
        result.weatherCodeSampleCount = static_cast<int>(std::accumulate(
            weatherCodes.begin(), weatherCodes.end(), 0,
            [](int total, const auto& item) { return total + item.second; }));
        result.commonWeatherCode.reset();
        int mostFrequentCount = 0;
        for (const auto& [code, count] : weatherCodes) {
            if (count > mostFrequentCount) {
                mostFrequentCount = count;
                result.commonWeatherCode = code;
            }
        }
        result.temperatureMinAverage = temperatureMin.average();
        result.temperatureMeanAverage = temperatureMean.average();
        result.temperatureMaxAverage = temperatureMax.average();
        result.temperatureMeanObservedMin = temperatureMean.minimum;
        result.temperatureMeanObservedMax = temperatureMean.maximum;
        result.precipitationAverage = precipitation.average();
        if (precipitation.count > 0) {
            result.wetDayFrequencyPercent =
                100.0 * static_cast<double>(wetDayCount) /
                static_cast<double>(precipitation.count);
        }
        result.windSpeedMeanAverage = windSpeed.average();
        result.cloudCoverNightSampleCount = cloudCoverNight.count;
        result.cloudCoverNightMeanAverage = cloudCoverNight.average();
        return result;
    }
};

using LocalTimestamp = std::chrono::sys_time<std::chrono::minutes>;

std::optional<LocalTimestamp> parseLocalTimestamp(const std::string& value) {
    if (value.size() != 16 || value[10] != 'T' || value[4] != '-' ||
        value[7] != '-' || value[13] != ':') {
        return std::nullopt;
    }
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (index == 4 || index == 7 || index == 10 || index == 13) {
            continue;
        }
        if (value[index] < '0' || value[index] > '9') {
            return std::nullopt;
        }
    }
    const int year = std::stoi(value.substr(0, 4));
    const unsigned month = static_cast<unsigned>(std::stoi(value.substr(5, 2)));
    const unsigned day = static_cast<unsigned>(std::stoi(value.substr(8, 2)));
    const int hour = std::stoi(value.substr(11, 2));
    const int minute = std::stoi(value.substr(14, 2));
    const std::chrono::year_month_day date{
        std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}
    };
    if (!date.ok() || hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        return std::nullopt;
    }
    return std::chrono::sys_days{date} + std::chrono::hours{hour} +
           std::chrono::minutes{minute};
}

std::string formatLocalHour(std::chrono::sys_time<std::chrono::hours> value) {
    const auto day = std::chrono::floor<std::chrono::days>(value);
    const std::chrono::year_month_day date{day};
    const auto hour = (value - day).count();
    std::ostringstream result;
    result << std::setfill('0') << std::setw(4) << static_cast<int>(date.year())
           << '-' << std::setw(2) << static_cast<unsigned>(date.month())
           << '-' << std::setw(2) << static_cast<unsigned>(date.day())
           << 'T' << std::setw(2) << hour << ":00";
    return result.str();
}

std::optional<std::string> optionalArrayString(const Json& object,
                                               const char* key,
                                               std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size() ||
        !(*iterator)[index].is_string()) {
        return std::nullopt;
    }
    return (*iterator)[index].get<std::string>();
}

void addHistoricalNightCloud(const Json& daily,
                             const Json& hourly,
                             std::map<std::string, DayAccumulator>& dailyAccumulators) {
    const auto dates = daily.find("time");
    const auto hourlyTimes = hourly.find("time");
    const auto cloudValues = hourly.find("cloud_cover");
    if (dates == daily.end() || !dates->is_array() || dates->size() < 2 ||
        hourlyTimes == hourly.end() || !hourlyTimes->is_array() ||
        cloudValues == hourly.end() || !cloudValues->is_array()) {
        return;
    }

    std::map<std::string, std::optional<double>> hourlyCloud;
    for (std::size_t index = 0; index < hourlyTimes->size(); ++index) {
        if (!(*hourlyTimes)[index].is_string()) {
            continue;
        }
        std::optional<double> value;
        if (index < cloudValues->size() && (*cloudValues)[index].is_number()) {
            const double parsed = (*cloudValues)[index].get<double>();
            if (std::isfinite(parsed) && parsed >= 0.0 && parsed <= 100.0) {
                value = parsed;
            }
        }
        const std::string timestamp = (*hourlyTimes)[index].get<std::string>();
        const auto [iterator, inserted] = hourlyCloud.emplace(timestamp, value);
        if (!inserted) {
            // A repeated local hour (for example, during the autumn DST switch)
            // is ambiguous in a wall-clock map. Treat it as unknown instead of
            // silently selecting one of the two values.
            iterator->second.reset();
        }
    }

    for (std::size_t index = 0; index + 1 < dates->size(); ++index) {
        if (!(*dates)[index].is_string()) {
            continue;
        }
        const auto sunsetText = optionalArrayString(daily, "sunset", index);
        const auto nextSunriseText = optionalArrayString(daily, "sunrise", index + 1);
        if (!sunsetText.has_value() || !nextSunriseText.has_value()) {
            continue;
        }
        const auto sunset = parseLocalTimestamp(*sunsetText);
        const auto sunrise = parseLocalTimestamp(*nextSunriseText);
        if (!sunset.has_value() || !sunrise.has_value() || *sunset >= *sunrise) {
            continue;
        }

        auto sampleTime = std::chrono::ceil<std::chrono::hours>(*sunset);
        const auto lastSampleTime = std::chrono::ceil<std::chrono::hours>(*sunrise) -
                                    std::chrono::hours{1};
        double sum = 0.0;
        std::size_t sampleCount = 0;
        bool complete = true;
        for (; sampleTime <= lastSampleTime; sampleTime += std::chrono::hours{1}) {
            const auto sample = hourlyCloud.find(formatLocalHour(sampleTime));
            if (sample == hourlyCloud.end() || !sample->second.has_value()) {
                complete = false;
                break;
            }
            sum += *sample->second;
            ++sampleCount;
        }

        if (complete && sampleCount > 0) {
            const std::string monthDay = (*dates)[index].get<std::string>().substr(5, 5);
            dailyAccumulators[monthDay].cloudCoverNight.add(
                sum / static_cast<double>(sampleCount));
        }
    }
}

} // namespace

OpenMeteoHistoricalProvider::OpenMeteoHistoricalProvider(IHttpTransport& transport)
    : transport_(transport) {}

domain::HistoricalWeatherClimatology OpenMeteoHistoricalProvider::getClimatology(
    const domain::City& city) {
    if (!city.isValid()) {
        throw std::invalid_argument("A valid city is required to request historical climatology");
    }

    std::ostringstream latitude;
    std::ostringstream longitude;
    latitude << std::fixed << std::setprecision(6) << city.latitude;
    longitude << std::fixed << std::setprecision(6) << city.longitude;
    const std::string timezone = city.timezone.empty() ? "auto" : city.timezone;

    const std::string path = "/v1/archive?latitude=" + latitude.str() +
        "&longitude=" + longitude.str() +
        "&start_date=" + kBaselineStart +
        "&end_date=" + kBaselineEnd +
        "&daily=weather_code%2Ctemperature_2m_mean%2Ctemperature_2m_min%2C" +
        "temperature_2m_max%2Cprecipitation_sum%2Cwind_speed_10m_mean%2Csunrise%2Csunset" +
        "&hourly=cloud_cover" +
        "&models=era5&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm" +
        "&timezone=" + urlEncode(timezone);

    const Json body = parseResponse(transport_.get(kHistoricalHost, path));
    const auto daily = body.find("daily");
    if (daily == body.end() || !daily->is_object()) {
        throw WeatherProviderError(
            "Open-Meteo Historical response does not contain daily data");
    }
    const auto times = daily->find("time");
    if (times == daily->end() || !times->is_array() || times->empty()) {
        throw WeatherProviderError(
            "Open-Meteo Historical response does not contain daily dates");
    }

    const auto responseLatitude = body.find("latitude");
    const auto responseLongitude = body.find("longitude");
    if (responseLatitude == body.end() || !responseLatitude->is_number() ||
        responseLongitude == body.end() || !responseLongitude->is_number()) {
        throw WeatherProviderError(
            "Open-Meteo Historical response is missing grid coordinates");
    }

    std::map<std::string, DayAccumulator> accumulators;
    std::string previousDate;
    for (std::size_t index = 0; index < times->size(); ++index) {
        const std::string date = requiredArrayString(*daily, "time", index);
        if (!isBaselineDate(date) || (!previousDate.empty() && date <= previousDate)) {
            throw WeatherProviderError(
                "Open-Meteo Historical returned invalid or unordered baseline dates");
        }
        previousDate = date;
        accumulators[date.substr(5, 5)].add(*daily, index);
    }
    const auto hourly = body.find("hourly");
    if (hourly != body.end() && hourly->is_object()) {
        addHistoricalNightCloud(*daily, *hourly, accumulators);
    }

    domain::HistoricalWeatherClimatology result;
    result.city = city;
    const auto timezoneValue = body.find("timezone");
    result.timezone = timezoneValue != body.end() && timezoneValue->is_string()
        ? timezoneValue->get<std::string>() : timezone;
    result.gridLatitude = responseLatitude->get<double>();
    result.gridLongitude = responseLongitude->get<double>();
    const auto elevation = body.find("elevation");
    if (elevation != body.end() && elevation->is_number()) {
        const double value = elevation->get<double>();
        if (std::isfinite(value)) result.gridElevation = value;
    }
    result.baselineStartDate = kBaselineStart;
    result.baselineEndDate = kBaselineEnd;
    result.days.reserve(accumulators.size());
    for (const auto& [monthDay, accumulator] : accumulators) {
        result.days.push_back(accumulator.toDomain(monthDay));
    }

    if (!result.isValid()) {
        throw WeatherProviderError(
            "Open-Meteo Historical returned an incomplete climatology baseline");
    }
    return result;
}

} // namespace daypick::infrastructure
