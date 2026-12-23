#include "daypick/infrastructure/weather/open_meteo_climate_provider.h"

#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace daypick::infrastructure {
namespace {

using Json = nlohmann::json;

constexpr std::array<const char*, 7> kClimateModels{
    "CMCC_CM2_VHR4",
    "FGOALS_f3_H",
    "HiRAM_SIT_HR",
    "MRI_AGCM3_2_S",
    "EC_Earth3P_HR",
    "MPI_ESM1_2_XR",
    "NICAM16_8S"
};

constexpr const char* kClimateHost = "climate-api.open-meteo.com";
constexpr const char* kClimateFirstDate = "1950-01-01";
// The current Climate API specification supports dates through 2050-12-31.
// Dates after this day use the historical climatology baseline.
constexpr const char* kClimateLastDate = "2050-12-31";

std::chrono::sys_days parseDate(const std::string& value, const char* fieldName) {
    const bool validShape = value.size() == 10 && value[4] == '-' && value[7] == '-';
    if (!validShape) {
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
    const std::chrono::year_month_day date{
        std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}
    };
    if (!date.ok()) {
        throw std::invalid_argument(std::string("'") + fieldName +
                                    "' must be a valid date in YYYY-MM-DD format");
    }
    return std::chrono::sys_days{date};
}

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
                                          const std::string& key,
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

std::string requiredArrayString(const Json& object,
                                const char* key,
                                std::size_t index) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_array() || index >= iterator->size() ||
        !(*iterator)[index].is_string()) {
        throw WeatherProviderError(std::string("Open-Meteo Climate response is missing daily field '") +
                                   key + "'");
    }
    return (*iterator)[index].get<std::string>();
}

Json parseResponse(const HttpResponse& response) {
    if (response.statusCode != 200) {
        throw WeatherProviderError("Open-Meteo Climate returned HTTP " +
                                   std::to_string(response.statusCode));
    }

    Json body;
    try {
        body = Json::parse(response.body);
    } catch (const Json::parse_error&) {
        throw WeatherProviderError("Open-Meteo Climate returned invalid JSON");
    }

    if (!body.is_object()) {
        throw WeatherProviderError("Open-Meteo Climate returned an unexpected JSON structure");
    }

    const auto error = body.find("error");
    if (error != body.end() && error->is_boolean() && error->get<bool>()) {
        const auto reason = body.find("reason");
        const std::string message = reason != body.end() && reason->is_string()
            ? reason->get<std::string>() : "Open-Meteo Climate request failed";
        throw WeatherProviderError(message);
    }
    return body;
}

std::string modelsParameter() {
    std::ostringstream result;
    for (std::size_t index = 0; index < kClimateModels.size(); ++index) {
        if (index > 0) {
            result << ',';
        }
        result << kClimateModels[index];
    }
    return urlEncode(result.str());
}

} // namespace

OpenMeteoClimateProvider::OpenMeteoClimateProvider(IHttpTransport& transport)
    : transport_(transport) {}

domain::ClimateWeatherProjection OpenMeteoClimateProvider::getClimateProjection(
    const domain::City& city,
    const std::string& fromDate,
    const std::string& toDate) {
    if (!city.isValid()) {
        throw std::invalid_argument("A valid city is required to request a climate projection");
    }

    const auto from = parseDate(fromDate, "fromDate");
    const auto to = parseDate(toDate, "toDate");
    if (from > to) {
        throw std::invalid_argument("fromDate must be on or before toDate");
    }
    if (fromDate < kClimateFirstDate || toDate > kClimateLastDate) {
        throw std::invalid_argument(
            "Open-Meteo Climate supports dates from 1950-01-01 through 2050-12-31; "
            "later dates require a historical climatology estimate");
    }
    const auto dayCount = (to - from).count() + 1;
    if (dayCount > 366) {
        throw std::invalid_argument("A single climate projection request cannot exceed 366 days");
    }

    std::ostringstream latitude;
    std::ostringstream longitude;
    latitude << std::fixed << std::setprecision(6) << city.latitude;
    longitude << std::fixed << std::setprecision(6) << city.longitude;

    const std::string timezone = city.timezone.empty() ? "auto" : city.timezone;
    const std::string path = "/v1/climate?latitude=" + latitude.str() +
        "&longitude=" + longitude.str() +
        "&start_date=" + fromDate +
        "&end_date=" + toDate +
        "&models=" + modelsParameter() +
        "&daily=temperature_2m_mean%2Ctemperature_2m_min%2Ctemperature_2m_max%2C" +
        "precipitation_sum%2Cwind_speed_10m_mean%2Ccloud_cover_mean" +
        "&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm" +
        "&timezone=" + urlEncode(timezone) + "&cell_selection=land";

    const Json body = parseResponse(transport_.get(kClimateHost, path));
    const auto daily = body.find("daily");
    if (daily == body.end() || !daily->is_object()) {
        throw WeatherProviderError("Open-Meteo Climate response does not contain daily data");
    }
    const auto times = daily->find("time");
    if (times == daily->end() || !times->is_array() || times->empty()) {
        throw WeatherProviderError("Open-Meteo Climate response does not contain daily dates");
    }
    if (times->size() > static_cast<std::size_t>(dayCount)) {
        throw WeatherProviderError("Open-Meteo Climate returned more dates than requested");
    }

    const auto responseLatitude = optionalNumber(body, "latitude");
    const auto responseLongitude = optionalNumber(body, "longitude");
    if (!responseLatitude.has_value() || !responseLongitude.has_value()) {
        throw WeatherProviderError("Open-Meteo Climate response is missing grid coordinates");
    }

    domain::ClimateWeatherProjection result;
    result.city = city;
    const auto responseTimezone = body.find("timezone");
    result.timezone = responseTimezone != body.end() && responseTimezone->is_string()
        ? responseTimezone->get<std::string>() : timezone;
    result.gridLatitude = *responseLatitude;
    result.gridLongitude = *responseLongitude;
    result.gridElevation = optionalNumber(body, "elevation");
    result.fromDate = fromDate;
    result.toDate = toDate;
    result.requestedModels.reserve(kClimateModels.size());
    for (const char* model : kClimateModels) {
        result.requestedModels.emplace_back(model);
    }

    result.days.reserve(times->size());
    for (std::size_t index = 0; index < times->size(); ++index) {
        domain::DailyClimateProjection day;
        day.date = requiredArrayString(*daily, "time", index);
        const auto dayDate = parseDate(day.date, "Climate API date");
        if (dayDate < from || dayDate > to) {
            throw WeatherProviderError("Open-Meteo Climate returned a date outside the requested range");
        }

        day.models.reserve(kClimateModels.size());
        for (const char* modelName : kClimateModels) {
            const std::string model(modelName);
            domain::ClimateModelDailyValues values;
            values.model = model;
            values.temperatureMin = optionalArrayNumber(
                *daily, "temperature_2m_min_" + model, index);
            values.temperatureMean = optionalArrayNumber(
                *daily, "temperature_2m_mean_" + model, index);
            values.temperatureMax = optionalArrayNumber(
                *daily, "temperature_2m_max_" + model, index);
            values.precipitationSum = optionalArrayNumber(
                *daily, "precipitation_sum_" + model, index);
            values.windSpeedMean = optionalArrayNumber(
                *daily, "wind_speed_10m_mean_" + model, index);
            values.cloudCoverMean = optionalArrayNumber(
                *daily, "cloud_cover_mean_" + model, index);
            if (!values.isValid()) {
                throw WeatherProviderError("Open-Meteo Climate returned invalid values for model " + model);
            }
            day.models.push_back(std::move(values));
        }
        if (!day.isValid()) {
            throw WeatherProviderError("Open-Meteo Climate returned invalid daily data");
        }
        result.days.push_back(std::move(day));
    }

    if (!result.isValid()) {
        throw WeatherProviderError("Open-Meteo Climate returned an incomplete projection");
    }
    return result;
}

} // namespace daypick::infrastructure
