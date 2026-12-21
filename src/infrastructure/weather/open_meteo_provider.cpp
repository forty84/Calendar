#include "daypick/infrastructure/weather/open_meteo_provider.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <string_view>
#include <utility>

namespace daypick::infrastructure {
namespace {

using Json = nlohmann::json;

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

std::string optionalString(const Json& object, const char* key) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_string()) {
        return {};
    }
    return iterator->get<std::string>();
}

double requiredNumber(const Json& object, const char* key) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_number()) {
        throw WeatherProviderError(std::string("Open-Meteo response is missing numeric field '") +
                                   key + "'");
    }
    const double value = iterator->get<double>();
    if (!std::isfinite(value)) {
        throw WeatherProviderError(std::string("Open-Meteo returned an invalid number for '") +
                                   key + "'");
    }
    return value;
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
    if (!std::isfinite(number)) {
        return std::nullopt;
    }
    return number;
}

std::string requiredArrayString(const Json& object,
                                const char* key,
                                std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size() ||
        !(*iterator)[index].is_string()) {
        throw WeatherProviderError(std::string("Open-Meteo response is missing daily field '") +
                                   key + "'");
    }
    return (*iterator)[index].get<std::string>();
}

int requiredArrayInt(const Json& object, const char* key, std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size() ||
        !(*iterator)[index].is_number_integer()) {
        throw WeatherProviderError(std::string("Open-Meteo response is missing daily field '") +
                                   key + "'");
    }
    return (*iterator)[index].get<int>();
}

int requiredObjectInt(const Json& object, const char* key) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_number_integer()) {
        throw WeatherProviderError(std::string("Open-Meteo response is missing current field '") +
                                   key + "'");
    }
    return iterator->get<int>();
}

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

std::map<std::string, double> nightlyCloudCover(const Json& body) {
    std::map<std::string, double> result;
    const auto daily = body.find("daily");
    const auto hourly = body.find("hourly");
    if (daily == body.end() || !daily->is_object() ||
        hourly == body.end() || !hourly->is_object()) {
        return result;
    }

    const auto dailyTimes = daily->find("time");
    const auto sunsets = daily->find("sunset");
    const auto sunrises = daily->find("sunrise");
    const auto hourlyTimes = hourly->find("time");
    const auto cloudValues = hourly->find("cloud_cover");
    if (dailyTimes == daily->end() || !dailyTimes->is_array() || dailyTimes->size() < 2 ||
        sunsets == daily->end() || !sunsets->is_array() ||
        sunrises == daily->end() || !sunrises->is_array() ||
        hourlyTimes == hourly->end() || !hourlyTimes->is_array() ||
        cloudValues == hourly->end() || !cloudValues->is_array()) {
        return result;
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

    for (std::size_t index = 0; index + 1 < dailyTimes->size(); ++index) {
        if (!(*dailyTimes)[index].is_string() || index >= sunsets->size() ||
            index + 1 >= sunrises->size() || !(*sunsets)[index].is_string() ||
            !(*sunrises)[index + 1].is_string()) {
            continue;
        }
        const auto sunset = parseLocalTimestamp((*sunsets)[index].get<std::string>());
        const auto sunrise = parseLocalTimestamp((*sunrises)[index + 1].get<std::string>());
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

        // The complete set of hourly values between local sunset and the next
        // sunrise is required. Partial nights remain unknown.
        if (complete && sampleCount > 0) {
            result.emplace((*dailyTimes)[index].get<std::string>(),
                           sum / static_cast<double>(sampleCount));
        }
    }
    return result;
}

Json parseResponse(const HttpResponse& response, const std::string& host) {
    if (response.statusCode != 200) {
        throw WeatherProviderError("Open-Meteo returned HTTP " +
                                   std::to_string(response.statusCode) + " from " + host);
    }

    Json body;
    try {
        body = Json::parse(response.body);
    } catch (const Json::parse_error&) {
        throw WeatherProviderError("Open-Meteo returned invalid JSON");
    }

    if (!body.is_object()) {
        throw WeatherProviderError("Open-Meteo returned an unexpected JSON structure");
    }
    const auto error = body.find("error");
    if (error != body.end() && error->is_boolean() && error->get<bool>()) {
        const auto reason = body.find("reason");
        const std::string message = reason != body.end() && reason->is_string()
            ? reason->get<std::string>() : "Open-Meteo request failed";
        throw WeatherProviderError(message);
    }
    return body;
}

} // namespace

OpenMeteoProvider::OpenMeteoProvider(IHttpTransport& transport)
    : transport_(transport) {}

std::vector<domain::City> OpenMeteoProvider::searchCities(const std::string& query,
                                                          std::size_t limit) {
    if (query.size() < 2) {
        return {};
    }
    const std::size_t safeLimit = std::clamp<std::size_t>(limit, 1, 10);
    const std::string path = "/v1/search?name=" + urlEncode(query) +
                             "&count=" + std::to_string(safeLimit) +
                             "&language=ru&format=json";
    constexpr const char* host = "geocoding-api.open-meteo.com";
    const Json body = parseResponse(transport_.get(host, path), host);

    std::vector<domain::City> cities;
    const auto results = body.find("results");
    if (results == body.end() || results->is_null()) {
        return cities;
    }
    if (!results->is_array()) {
        throw WeatherProviderError("Open-Meteo geocoding results must be an array");
    }

    cities.reserve(results->size());
    for (const auto& result : *results) {
        domain::City city;
        city.id = result.value("id", std::int64_t{0});
        city.name = optionalString(result, "name");
        city.country = optionalString(result, "country");
        city.countryCode = optionalString(result, "country_code");
        city.admin1 = optionalString(result, "admin1");
        city.latitude = requiredNumber(result, "latitude");
        city.longitude = requiredNumber(result, "longitude");
        city.timezone = optionalString(result, "timezone");
        if (city.timezone.empty()) {
            city.timezone = "auto";
        }
        if (city.isValid()) {
            cities.push_back(std::move(city));
        }
    }
    return cities;
}

domain::WeatherForecast OpenMeteoProvider::getForecast(const domain::City& city,
                                                        int forecastDays) {
    if (!city.isValid()) {
        throw std::invalid_argument("A valid city is required to request a forecast");
    }
    if (forecastDays < 1 || forecastDays > 16) {
        throw std::invalid_argument("Forecast days must be between 1 and 16");
    }

    std::ostringstream latitude;
    std::ostringstream longitude;
    latitude << std::fixed << std::setprecision(6) << city.latitude;
    longitude << std::fixed << std::setprecision(6) << city.longitude;

    const std::string timezone = city.timezone.empty() ? "auto" : city.timezone;
    const std::string path = "/v1/forecast?latitude=" + latitude.str() +
        "&longitude=" + longitude.str() +
        "&current=temperature_2m%2Capparent_temperature%2Cis_day%2Cprecipitation%2Cweather_code%2Cwind_speed_10m"
        "&daily=weather_code%2Ctemperature_2m_max%2Ctemperature_2m_min%2C"
        "precipitation_probability_max%2Cprecipitation_sum%2Cwind_speed_10m_max%2Csunrise%2Csunset" +
        "&hourly=cloud_cover" +
        "&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm" +
        "&timezone=" + urlEncode(timezone) +
        "&forecast_days=" + std::to_string(forecastDays);

    constexpr const char* host = "api.open-meteo.com";
    const Json body = parseResponse(transport_.get(host, path), host);
    const auto daily = body.find("daily");
    if (daily == body.end() || !daily->is_object()) {
        throw WeatherProviderError("Open-Meteo response does not contain daily forecast data");
    }

    const auto times = daily->find("time");
    if (times == daily->end() || !times->is_array()) {
        throw WeatherProviderError("Open-Meteo response does not contain daily forecast dates");
    }

    const auto current = body.find("current");
    if (current == body.end() || !current->is_object()) {
        throw WeatherProviderError("Open-Meteo response does not contain current weather data");
    }

    domain::WeatherForecast forecast;
    forecast.city = city;
    forecast.current.time = optionalString(*current, "time");
    forecast.current.weatherCode = requiredObjectInt(*current, "weather_code");
    const int isDay = requiredObjectInt(*current, "is_day");
    if (isDay != 0 && isDay != 1) {
        throw WeatherProviderError("Open-Meteo returned an invalid is_day value");
    }
    forecast.current.isDay = isDay != 0;
    const auto currentNumber = [current](const char* key) -> std::optional<double> {
        const auto value = current->find(key);
        if (value == current->end() || value->is_null() || !value->is_number()) {
            return std::nullopt;
        }
        const double number = value->get<double>();
        return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
    };
    forecast.current.temperature = currentNumber("temperature_2m");
    forecast.current.apparentTemperature = currentNumber("apparent_temperature");
    forecast.current.precipitation = currentNumber("precipitation");
    forecast.current.windSpeed = currentNumber("wind_speed_10m");
    forecast.days.reserve(times->size());
    const auto nightCloud = nightlyCloudCover(body);

    for (std::size_t index = 0; index < times->size(); ++index) {
        domain::DailyForecast day;
        day.date = requiredArrayString(*daily, "time", index);
        day.weatherCode = requiredArrayInt(*daily, "weather_code", index);
        day.temperatureMax = optionalArrayNumber(*daily, "temperature_2m_max", index);
        day.temperatureMin = optionalArrayNumber(*daily, "temperature_2m_min", index);
        day.precipitationProbabilityMax =
            optionalArrayNumber(*daily, "precipitation_probability_max", index);
        day.precipitationSum = optionalArrayNumber(*daily, "precipitation_sum", index);
        day.windSpeedMax = optionalArrayNumber(*daily, "wind_speed_10m_max", index);
        const auto cloudIt = nightCloud.find(day.date);
        if (cloudIt != nightCloud.end()) {
            day.cloudCoverNightMean = cloudIt->second;
        }
        day.sunrise = requiredArrayString(*daily, "sunrise", index);
        day.sunset = requiredArrayString(*daily, "sunset", index);
        forecast.days.push_back(std::move(day));
    }

    return forecast;
}

} // namespace daypick::infrastructure
