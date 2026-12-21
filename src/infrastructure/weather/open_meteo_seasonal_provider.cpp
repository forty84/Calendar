#include "daypick/infrastructure/weather/open_meteo_seasonal_provider.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace daypick::infrastructure {
namespace {

using Json = nlohmann::json;

constexpr int kMaximumForecastDays = 217;
constexpr int kEc46Days = 46;
constexpr const char* kSeasonalModel = "ecmwf_seasonal_ensemble_mean_seamless";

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

std::optional<double> optionalNumber(const Json& object, const char* key) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || iterator->is_null() || !iterator->is_number()) {
        return std::nullopt;
    }
    const double value = iterator->get<double>();
    return std::isfinite(value) ? std::optional<double>(value) : std::nullopt;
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
    if (!value.is_number()) {
        return std::nullopt;
    }
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < 0.0 || number > 99.0 ||
        std::floor(number) != number) {
        return std::nullopt;
    }
    return static_cast<int>(number);
}

std::string requiredArrayString(const Json& object,
                                const char* key,
                                std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size() ||
        !(*iterator)[index].is_string()) {
        throw WeatherProviderError(std::string("Open-Meteo Seasonal response is missing daily field '") +
                                   key + "'");
    }
    return (*iterator)[index].get<std::string>();
}

Json parseResponse(const HttpResponse& response) {
    if (response.statusCode != 200) {
        throw WeatherProviderError("Open-Meteo Seasonal returned HTTP " +
                                   std::to_string(response.statusCode));
    }

    Json body;
    try {
        body = Json::parse(response.body);
    } catch (const Json::parse_error&) {
        throw WeatherProviderError("Open-Meteo Seasonal returned invalid JSON");
    }

    if (!body.is_object()) {
        throw WeatherProviderError("Open-Meteo Seasonal returned an unexpected JSON structure");
    }

    const auto error = body.find("error");
    if (error != body.end() && error->is_boolean() && error->get<bool>()) {
        const auto reason = body.find("reason");
        const std::string message = reason != body.end() && reason->is_string()
            ? reason->get<std::string>() : "Open-Meteo Seasonal request failed";
        throw WeatherProviderError(message);
    }
    return body;
}

struct PrecipitationAccumulator {
    double sum{0.0};
    std::size_t count{0};
    bool complete{true};
};

std::map<std::string, double> dailyPrecipitation(const Json& body) {
    std::map<std::string, PrecipitationAccumulator> accumulators;
    const auto hourly = body.find("hourly");
    if (hourly == body.end() || !hourly->is_object()) {
        return {};
    }

    const auto times = hourly->find("time");
    const auto values = hourly->find("precipitation");
    if (times == hourly->end() || !times->is_array() ||
        values == hourly->end() || !values->is_array()) {
        return {};
    }

    for (std::size_t index = 0; index < times->size(); ++index) {
        if (!(*times)[index].is_string()) {
            continue;
        }
        const std::string timestamp = (*times)[index].get<std::string>();
        if (timestamp.size() < 10) {
            continue;
        }

        auto& accumulator = accumulators[timestamp.substr(0, 10)];
        ++accumulator.count;

        if (index >= values->size() || !(*values)[index].is_number()) {
            accumulator.complete = false;
            continue;
        }
        const double value = (*values)[index].get<double>();
        if (!std::isfinite(value) || value < 0.0) {
            accumulator.complete = false;
            continue;
        }
        accumulator.sum += value;
    }

    std::map<std::string, double> result;
    for (const auto& [date, accumulator] : accumulators) {
        // The Seasonal API returned four 6-hour precipitation periods per day
        // in the verified response. Do not publish a partial daily sum.
        if (accumulator.count == 4 && accumulator.complete) {
            result.emplace(date, accumulator.sum);
        }
    }
    return result;
}

std::map<std::string, double> eveningCloudCover(const Json& body) {
    std::map<std::string, double> result;
    const auto hourly = body.find("hourly");
    if (hourly == body.end() || !hourly->is_object()) {
        return result;
    }
    const auto times = hourly->find("time");
    const auto values = hourly->find("cloud_cover");
    if (times == hourly->end() || !times->is_array() ||
        values == hourly->end() || !values->is_array()) {
        return result;
    }
    for (std::size_t index = 0; index < times->size() && index < values->size(); ++index) {
        if (!(*times)[index].is_string() || !(*values)[index].is_number()) {
            continue;
        }
        const std::string timestamp = (*times)[index].get<std::string>();
        if (timestamp.size() < 16 || timestamp.substr(11, 5) != "18:00") {
            continue;
        }
        const double value = (*values)[index].get<double>();
        if (std::isfinite(value) && value >= 0.0 && value <= 100.0) {
            result[timestamp.substr(0, 10)] = value;
        }
    }
    return result;
}

} // namespace

OpenMeteoSeasonalProvider::OpenMeteoSeasonalProvider(IHttpTransport& transport)
    : transport_(transport) {}

domain::SeasonalWeatherOutlook OpenMeteoSeasonalProvider::getSeasonalOutlook(
    const domain::City& city, int forecastDays) {
    if (!city.isValid()) {
        throw std::invalid_argument("A valid city is required to request a seasonal outlook");
    }
    if (forecastDays < 1 || forecastDays > kMaximumForecastDays) {
        throw std::invalid_argument("Seasonal forecast days must be between 1 and 217");
    }

    std::ostringstream latitude;
    std::ostringstream longitude;
    latitude << std::fixed << std::setprecision(6) << city.latitude;
    longitude << std::fixed << std::setprecision(6) << city.longitude;

    const std::string timezone = city.timezone.empty() ? "auto" : city.timezone;
    const std::string path = "/v1/seasonal?latitude=" + latitude.str() +
        "&longitude=" + longitude.str() +
        "&daily=weather_code%2Ctemperature_2m_min%2Ctemperature_2m_mean%2C" +
        "temperature_2m_max%2Cwind_speed_10m_mean" +
        "&hourly=precipitation%2Ccloud_cover" +
        "&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm" +
        "&timezone=" + urlEncode(timezone) +
        "&forecast_days=" + std::to_string(forecastDays) +
        "&cell_selection=land&models=" + kSeasonalModel;

    constexpr const char* host = "seasonal-api.open-meteo.com";
    const Json body = parseResponse(transport_.get(host, path));

    const auto daily = body.find("daily");
    if (daily == body.end() || !daily->is_object()) {
        throw WeatherProviderError("Open-Meteo Seasonal response does not contain daily data");
    }
    const auto times = daily->find("time");
    if (times == daily->end() || !times->is_array() || times->empty()) {
        throw WeatherProviderError("Open-Meteo Seasonal response does not contain daily dates");
    }
    if (times->size() > static_cast<std::size_t>(forecastDays)) {
        throw WeatherProviderError("Open-Meteo Seasonal returned more dates than requested");
    }

    const auto responseLatitude = optionalNumber(body, "latitude");
    const auto responseLongitude = optionalNumber(body, "longitude");
    if (!responseLatitude.has_value() || !responseLongitude.has_value()) {
        throw WeatherProviderError("Open-Meteo Seasonal response is missing grid coordinates");
    }

    domain::SeasonalWeatherOutlook result;
    result.city = city;
    result.timezone = body.contains("timezone") && body["timezone"].is_string()
        ? body["timezone"].get<std::string>() : timezone;
    result.gridLatitude = *responseLatitude;
    result.gridLongitude = *responseLongitude;
    result.gridElevation = optionalNumber(body, "elevation");
    result.model = kSeasonalModel;

    const std::map<std::string, double> precipitation = dailyPrecipitation(body);
    const std::map<std::string, double> eveningCloud = eveningCloudCover(body);
    result.days.reserve(times->size());

    for (std::size_t index = 0; index < times->size(); ++index) {
        domain::DailyWeatherOutlook day;
        day.date = requiredArrayString(*daily, "time", index);
        day.weatherCode = optionalArrayInt(*daily, "weather_code", index);
        day.temperatureMin = optionalArrayNumber(*daily, "temperature_2m_min", index);
        day.temperatureMean = optionalArrayNumber(*daily, "temperature_2m_mean", index);
        day.temperatureMax = optionalArrayNumber(*daily, "temperature_2m_max", index);
        day.windSpeedMean = optionalArrayNumber(*daily, "wind_speed_10m_mean", index);
        const auto cloudIterator = eveningCloud.find(day.date);
        if (cloudIterator != eveningCloud.end()) {
            day.cloudCoverEveningSample = cloudIterator->second;
        }

        const auto precipitationIterator = precipitation.find(day.date);
        if (precipitationIterator != precipitation.end()) {
            day.precipitationSum = precipitationIterator->second;
        }

        day.modelPeriod = index < static_cast<std::size_t>(kEc46Days)
            ? domain::SeasonalModelPeriod::Ec46
            : domain::SeasonalModelPeriod::Seas5;

        if (!day.isValid()) {
            throw WeatherProviderError("Open-Meteo Seasonal returned invalid daily data");
        }
        result.days.push_back(std::move(day));
    }

    if (!result.isValid()) {
        throw WeatherProviderError("Open-Meteo Seasonal returned an incomplete outlook");
    }
    return result;
}

} // namespace daypick::infrastructure
