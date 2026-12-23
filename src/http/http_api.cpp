#include "daypick/http/http_api.h"

#include "daypick/domain/event.h"
#include "daypick/domain/weather.h"
#include "daypick/domain/horoscope.h"
#include "daypick/domain/recommendation.h"
#include "daypick/domain/user_settings.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"
#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"

#include <nlohmann/json.hpp>

#include <array>
#include <charconv>
#include <cstdint>
#include <cmath>
#include <optional>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace daypick::http {
namespace {

using Json = nlohmann::json;

class ApiError : public std::runtime_error {
public:
    ApiError(int status, std::string code, std::string message)
        : std::runtime_error(std::move(message)), status_(status), code_(std::move(code)) {}

    [[nodiscard]] int status() const noexcept { return status_; }
    [[nodiscard]] const std::string& code() const noexcept { return code_; }

private:
    int status_;
    std::string code_;
};

void sendJson(httplib::Response& response, int status, const Json& body) {
    response.status = status;
    response.set_content(body.dump(2), "application/json; charset=utf-8");
}

void sendError(httplib::Response& response,
               int status,
               const std::string& code,
               const std::string& message) {
    sendJson(response, status, Json{
        {"error", {{"code", code}, {"message", message}}}
    });
}

Json parseRequestBody(const httplib::Request& request) {
    Json body;
    try {
        body = Json::parse(request.body);
    } catch (const Json::parse_error&) {
        throw ApiError(400, "invalid_json", "Request body must contain valid JSON");
    }

    if (!body.is_object()) {
        throw ApiError(400, "invalid_request", "Request body must be a JSON object");
    }
    return body;
}

std::string requiredString(const Json& body, const char* field) {
    const auto it = body.find(field);
    if (it == body.end() || !it->is_string()) {
        throw ApiError(400, "invalid_request",
                       std::string("Field '") + field + "' is required and must be a string");
    }
    return it->get<std::string>();
}

std::string optionalString(const Json& body, const char* field, std::string defaultValue = {}) {
    const auto it = body.find(field);
    if (it == body.end()) {
        return defaultValue;
    }
    if (!it->is_string()) {
        throw ApiError(400, "invalid_request",
                       std::string("Field '") + field + "' must be a string");
    }
    return it->get<std::string>();
}

double requiredNumber(const Json& body, const char* field) {
    const auto it = body.find(field);
    if (it == body.end() || !it->is_number()) {
        throw ApiError(400, "invalid_request",
                       std::string("Field '") + field + "' is required and must be a number");
    }
    const double value = it->get<double>();
    if (!std::isfinite(value)) {
        throw ApiError(400, "invalid_request",
                       std::string("Field '") + field + "' must be a finite number");
    }
    return value;
}

bool optionalBoolean(const Json& body, const char* field, bool defaultValue) {
    const auto it = body.find(field);
    if (it == body.end()) {
        return defaultValue;
    }
    if (!it->is_boolean()) {
        throw ApiError(400, "invalid_request",
                       std::string("Field '") + field + "' must be a boolean");
    }
    return it->get<bool>();
}


bool requiredBoolean(const Json& body, const char* field) {
    const auto it = body.find(field);
    if (it == body.end() || !it->is_boolean()) {
        throw ApiError(400, "invalid_request",
                       std::string("Field '") + field + "' is required and must be a boolean");
    }
    return it->get<bool>();
}

domain::UserSettings settingsFromJson(const Json& body) {
    const std::string city = requiredString(body, "city");
    const std::string zodiacSign = requiredString(body, "zodiacSign");

    const auto weekdaysIt = body.find("preferredWeekdays");
    if (weekdaysIt == body.end() || !weekdaysIt->is_object()) {
        throw ApiError(400, "invalid_request",
                       "Field 'preferredWeekdays' is required and must be an object");
    }

    constexpr std::array<const char*, 7> weekdayNames{
        "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"
    };
    std::array<bool, 7> preferredWeekdays{};
    for (std::size_t index = 0; index < weekdayNames.size(); ++index) {
        preferredWeekdays[index] = requiredBoolean(*weekdaysIt, weekdayNames[index]);
    }

    domain::UserSettings settings{city, zodiacSign, preferredWeekdays};
    std::string validationError;
    if (!settings.isValid(&validationError)) {
        throw ApiError(400, "validation_error", validationError);
    }
    return settings;
}

Json settingsToJson(const domain::UserSettings& settings) {
    constexpr std::array<const char*, 7> weekdayNames{
        "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"
    };

    Json weekdays = Json::object();
    for (std::size_t index = 0; index < weekdayNames.size(); ++index) {
        weekdays[weekdayNames[index]] = settings.preferredWeekdays()[index];
    }

    return Json{
        {"city", settings.city()},
        {"zodiacSign", settings.zodiacSign()},
        {"preferredWeekdays", std::move(weekdays)}
    };
}

domain::Event eventFromJson(const Json& body) {
    domain::Event event{
        requiredString(body, "title"),
        optionalString(body, "description"),
        requiredString(body, "start"),
        requiredString(body, "end"),
        optionalBoolean(body, "allDay", false),
        optionalString(body, "location"),
        optionalString(body, "color", "#4F7CAC"),
        optionalBoolean(body, "remindersEnabled", true)
    };

    std::string validationError;
    if (!event.isValid(&validationError)) {
        throw ApiError(400, "validation_error", validationError);
    }
    return event;
}

Json eventToJson(const domain::Event& event) {
    return Json{
        {"id", event.id()},
        {"title", event.title()},
        {"description", event.description()},
        {"start", event.start()},
        {"end", event.end()},
        {"allDay", event.allDay()},
        {"location", event.location()},
        {"color", event.color()},
        {"remindersEnabled", event.remindersEnabled()}
    };
}

Json eventsToJson(const std::vector<domain::Event>& events) {
    Json result = Json::array();
    for (const auto& event : events) {
        result.push_back(eventToJson(event));
    }
    return result;
}

Json activityCriterionToJson(const domain::ActivityCriterionProfile& criterion) {
    Json result{
        {"enabled", criterion.enabled},
        {"weightPercent", static_cast<int>(std::lround(criterion.weight * 100.0))},
        {"comfortMin", criterion.comfortMin},
        {"comfortMax", criterion.comfortMax},
        {"hardMin", criterion.hardMin},
        {"hardMax", criterion.hardMax},
        {"detailedForecastLimit", criterion.detailedForecastLimit},
        {"longRangeLimit", criterion.longRangeLimit},
        {"historicalWetDayFrequencyLimitPercent", criterion.historicalWetDayFrequencyLimitPercent}
    };
    return result;
}

Json activityProfileToJson(const domain::ActivityProfile& profile) {
    Json criteria = Json::object();
    for (const auto& criterion : profile.criteria) {
        criteria[criterion.id] = activityCriterionToJson(criterion);
    }
    return Json{
        {"id", profile.id},
        {"name", profile.nameRu},
        {"builtIn", profile.builtIn},
        {"criteria", std::move(criteria)}
    };
}

domain::ActivityCriterionProfile activityCriterionFromJson(
    const Json& criteria, const char* id) {
    const auto iterator = criteria.find(id);
    if (iterator == criteria.end() || !iterator->is_object()) {
        throw ApiError(400, "invalid_activity_criteria",
                       std::string("Criterion '") + id + "' is required and must be an object");
    }

    const Json& body = *iterator;
    domain::ActivityCriterionProfile result;
    result.id = id;
    result.enabled = requiredBoolean(body, "enabled");
    const double weightPercent = requiredNumber(body, "weightPercent");
    if (weightPercent < 0.0 || weightPercent > 100.0) {
        throw ApiError(400, "invalid_activity_criteria",
                       "Criterion weight must be between 0 and 100 percent");
    }
    result.weight = weightPercent / 100.0;
    result.comfortMin = requiredNumber(body, "comfortMin");
    result.comfortMax = requiredNumber(body, "comfortMax");
    result.hardMin = requiredNumber(body, "hardMin");
    result.hardMax = requiredNumber(body, "hardMax");
    result.detailedForecastLimit = requiredNumber(body, "detailedForecastLimit");
    result.longRangeLimit = requiredNumber(body, "longRangeLimit");
    result.historicalWetDayFrequencyLimitPercent =
        requiredNumber(body, "historicalWetDayFrequencyLimitPercent");
    return result;
}

domain::ActivityProfile activityProfileFromJson(const Json& body) {
    domain::ActivityProfile profile = domain::makeEmptyCustomActivityProfile();
    profile.nameRu = requiredString(body, "name");
    const auto criteria = body.find("criteria");
    if (criteria == body.end() || !criteria->is_object()) {
        throw ApiError(400, "invalid_activity_criteria",
                       "Field 'criteria' is required and must be an object");
    }
    profile.criteria = {
        activityCriterionFromJson(*criteria, "temperature"),
        activityCriterionFromJson(*criteria, "precipitation"),
        activityCriterionFromJson(*criteria, "wind"),
        activityCriterionFromJson(*criteria, "cloud_cover")
    };
    std::string validationError;
    if (!profile.isValid(&validationError)) {
        throw ApiError(400, "invalid_activity_profile", validationError);
    }
    return profile;
}

Json activityProfilesToJson(const std::vector<domain::ActivityProfile>& profiles) {
    Json activities = Json::array();
    for (const auto& profile : profiles) {
        activities.push_back(activityProfileToJson(profile));
    }

    Json catalog = Json::array();
    for (const auto& criterion : domain::activityCriterionCatalog()) {
        catalog.push_back(Json{
            {"id", std::string(criterion.id)},
            {"name", std::string(criterion.nameRu)},
            {"unit", std::string(criterion.unit)},
            {"description", std::string(criterion.descriptionRu)},
            {"supported", criterion.supported}
        });
    }
    return Json{
        {"activities", std::move(activities)},
        {"criteriaCatalog", std::move(catalog)}
    };
}

int parseForecastDays(const std::string& value) {
    int days = 0;
    const char* begin = value.data();
    const char* end = begin + value.size();
    const auto [position, error] = std::from_chars(begin, end, days);
    if (error != std::errc{} || position != end || days < 1 || days > 16) {
        throw ApiError(400, "invalid_forecast_days", "Forecast days must be an integer from 1 to 16");
    }
    return days;
}

double parseCoordinate(const std::string& value, const char* field) {
    try {
        std::size_t parsedLength = 0;
        const double coordinate = std::stod(value, &parsedLength);
        if (parsedLength != value.size() || !std::isfinite(coordinate)) {
            throw ApiError(400, "invalid_coordinates",
                           std::string("Query parameter '") + field + "' must be a finite number");
        }
        return coordinate;
    } catch (const ApiError&) {
        throw;
    } catch (const std::exception&) {
        throw ApiError(400, "invalid_coordinates",
                       std::string("Query parameter '") + field + "' must be a valid number");
    }
}

std::int64_t parseEventId(const std::string& value) {
    std::int64_t id = 0;
    const char* begin = value.data();
    const char* end = begin + value.size();
    const auto [position, error] = std::from_chars(begin, end, id);
    if (error != std::errc{} || position != end || id <= 0) {
        throw ApiError(400, "invalid_event_id", "Event ID must be a positive integer");
    }
    return id;
}

Json cityToJson(const domain::City& city) {
    return Json{
        {"id", city.id},
        {"name", city.name},
        {"country", city.country},
        {"countryCode", city.countryCode},
        {"admin1", city.admin1},
        {"displayName", city.displayName()},
        {"latitude", city.latitude},
        {"longitude", city.longitude},
        {"timezone", city.timezone}
    };
}

Json optionalNumberToJson(const std::optional<double>& value) {
    return value.has_value() ? Json(*value) : Json(nullptr);
}

Json horoscopeToJson(const domain::Horoscope& horoscope) {
    const auto optionalText = [](const std::optional<std::string>& value) -> Json {
        return value.has_value() ? Json(*value) : Json(nullptr);
    };

    return Json{
        {"sign", {{"id", horoscope.signId}, {"name", horoscope.signName}}},
        {"date", horoscope.date},
        {"text", horoscope.text},
        {"sections", {
            {"general", optionalText(horoscope.general)},
            {"relationships", optionalText(horoscope.relationships)},
            {"work", optionalText(horoscope.work)},
            {"wellbeing", optionalText(horoscope.wellbeing)},
            {"finance", optionalText(horoscope.finance)},
            {"advice", optionalText(horoscope.advice)}
        }},
        {"source", horoscope.provider},
        {"model", horoscope.model},
        {"language", horoscope.language},
        {"disclaimer", horoscope.disclaimer},
        {"attribution", horoscope.attribution},
        {"stale", horoscope.stale},
        {"textDate", horoscope.textDate},
        {"fallbackReason", horoscope.fallbackReason}
    };
}

Json zodiacSignsToJson() {
    Json result = Json::array();
    for (const auto& sign : domain::zodiacSigns()) {
        result.push_back(Json{{"id", std::string(sign.id)},
                              {"name", std::string(sign.nameRu)}});
    }
    return result;
}

Json recommendationFactorToJson(const domain::RecommendationFactor& factor) {
    return Json{
        {"id", factor.id},
        {"score", optionalNumberToJson(factor.score)},
        {"value", optionalNumberToJson(factor.value)},
        {"unit", factor.unit},
        {"weightPercent", factor.weightPercent},
        {"explanation", factor.explanation}
    };
}

const char* weatherSourceToString(domain::WeatherDataSource source) {
    switch (source) {
    case domain::WeatherDataSource::DetailedForecast: return "detailed_forecast";
    case domain::WeatherDataSource::SeasonalForecast: return "seasonal_forecast";
    case domain::WeatherDataSource::ClimateProjection: return "climate_projection";
    case domain::WeatherDataSource::HistoricalClimatology: return "historical_climatology";
    }
    return "unknown";
}

Json recommendationToJson(const domain::DayRecommendation& recommendation) {
    Json factors = Json::array();
    for (const auto& factor : recommendation.factors) {
        factors.push_back(recommendationFactorToJson(factor));
    }

    Json horoscope = nullptr;
    if (recommendation.horoscope.has_value()) {
        horoscope = horoscopeToJson(*recommendation.horoscope);
    }

    return Json{
        {"date", recommendation.date},
        {"weekday", recommendation.weekday},
        {"score", recommendation.score.has_value() ? Json(*recommendation.score) : Json(nullptr)},
        {"weatherScore", optionalNumberToJson(recommendation.weatherScore)},
        {"preferredWeekday", recommendation.preferredWeekday},
        {"meetsHardWeatherLimits", recommendation.meetsHardWeatherLimits.has_value()
            ? Json(*recommendation.meetsHardWeatherLimits) : Json(nullptr)},
        {"weights", {{"weather", recommendation.weatherWeightPercent},
                      {"weekday", recommendation.weekdayWeightPercent}}},
        {"weatherSource", weatherSourceToString(recommendation.weatherSource)},
        {"weatherSourceDescription", recommendation.weatherSourceDescription},
        {"factors", std::move(factors)},
        {"explanations", recommendation.explanations},
        {"warnings", recommendation.warnings},
        {"horoscope", std::move(horoscope)}
    };
}

Json recommendationResultToJson(const domain::RecommendationResult& result) {
    Json recommendations = Json::array();
    for (const auto& recommendation : result.recommendations) {
        recommendations.push_back(recommendationToJson(recommendation));
    }
    return Json{
        {"activity", result.activity},
        {"activityName", result.activityName},
        {"period", {{"from", result.fromDate}, {"to", result.toDate}}},
        {"city", cityToJson(result.city)},
        {"scoreMeaning", "Итоговый балл — эвристическая оценка; он не является вероятностью хорошей погоды или точностью прогноза. Даты, не прошедшие жёсткие погодные ограничения активности, не следует считать подходящими независимо от балла. Веса зависят от источника погодных данных."},
        {"hasDatesMeetingHardLimits", result.hasDatesMeetingHardLimits.has_value()
            ? Json(*result.hasDatesMeetingHardLimits) : Json(nullptr)},
        {"recommendations", std::move(recommendations)},
        {"warnings", result.warnings}
    };
}

Json forecastToJson(const domain::WeatherForecast& forecast) {
    const auto& current = forecast.current;
    const Json currentJson{
        {"time", current.time},
        {"weatherCode", current.weatherCode},
        {"description", current.descriptionRu()},
        {"isDay", current.isDay},
        {"temperature", optionalNumberToJson(current.temperature)},
        {"apparentTemperature", optionalNumberToJson(current.apparentTemperature)},
        {"precipitation", optionalNumberToJson(current.precipitation)},
        {"windSpeed", optionalNumberToJson(current.windSpeed)}
    };

    Json days = Json::array();
    for (const auto& day : forecast.days) {
        days.push_back(Json{
            {"date", day.date},
            {"weatherCode", day.weatherCode},
            {"description", day.descriptionRu()},
            {"temperatureMax", optionalNumberToJson(day.temperatureMax)},
            {"temperatureMin", optionalNumberToJson(day.temperatureMin)},
            {"precipitationProbabilityMax", optionalNumberToJson(day.precipitationProbabilityMax)},
            {"precipitationSum", optionalNumberToJson(day.precipitationSum)},
            {"windSpeedMax", optionalNumberToJson(day.windSpeedMax)},
            {"cloudCoverNightMean", optionalNumberToJson(day.cloudCoverNightMean)},
            {"sunrise", day.sunrise},
            {"sunset", day.sunset}
        });
    }
    return Json{
        {"city", cityToJson(forecast.city)},
        {"current", currentJson},
        {"days", std::move(days)}
    };
}

template <typename Handler>
void handleApiErrors(httplib::Response& response, Handler&& handler) {
    try {
        handler();
    } catch (const ApiError& error) {
        sendError(response, error.status(), error.code(), error.what());
    } catch (const services::CityNotFoundError& error) {
        sendError(response, 404, "city_not_found", error.what());
    } catch (const infrastructure::WeatherProviderError& error) {
        sendError(response, 502, "weather_provider_error", error.what());
    } catch (const infrastructure::HoroscopeProviderError& error) {
        sendError(response, 502, "horoscope_provider_error", error.what());
    } catch (const services::HoroscopeQuotaExceededError& error) {
        sendError(response, 429, "horoscope_monthly_limit_reached", error.what());
    } catch (const std::invalid_argument& error) {
        sendError(response, 400, "validation_error", error.what());
    } catch (const std::exception&) {
        sendError(response, 500, "internal_error", "An internal server error occurred");
    } catch (...) {
        sendError(response, 500, "internal_error", "An unknown server error occurred");
    }
}

} // namespace

HttpApi::HttpApi(httplib::Server& server,
                 services::CalendarService& calendarService,
                 services::SettingsService& settingsService,
                 services::WeatherService& weatherService,
                 services::HoroscopeService& horoscopeService)
    : server_(server),
      calendarService_(calendarService),
      settingsService_(settingsService),
      weatherService_(weatherService),
      horoscopeService_(horoscopeService) {}

HttpApi::HttpApi(httplib::Server& server,
                 services::CalendarService& calendarService,
                 services::SettingsService& settingsService,
                 services::WeatherService& weatherService,
                 services::HoroscopeService& horoscopeService,
                 services::RecommendationService& recommendationService)
    : server_(server),
      calendarService_(calendarService),
      settingsService_(settingsService),
      weatherService_(weatherService),
      horoscopeService_(horoscopeService),
      recommendationService_(&recommendationService) {}

HttpApi::HttpApi(httplib::Server& server,
                 services::CalendarService& calendarService,
                 services::SettingsService& settingsService,
                 services::WeatherService& weatherService,
                 services::HoroscopeService& horoscopeService,
                 services::RecommendationService& recommendationService,
                 services::ActivityProfileService& activityProfileService)
    : server_(server),
      calendarService_(calendarService),
      settingsService_(settingsService),
      weatherService_(weatherService),
      horoscopeService_(horoscopeService),
      recommendationService_(&recommendationService),
      activityProfileService_(&activityProfileService) {}

void HttpApi::registerRoutes() {
    // Capture the service directly: route handlers may outlive this adapter object.
    auto* calendarService = &calendarService_;
    auto* settingsService = &settingsService_;
    auto* weatherService = &weatherService_;
    auto* horoscopeService = &horoscopeService_;
    auto* recommendationService = recommendationService_;
    auto* activityProfileService = activityProfileService_;

    server_.Get("/", [](const httplib::Request&, httplib::Response& response) {
        // Search upward from the current working directory. This supports both
        // launching the server from the project root and running HTTP tests
        // from the build directory.
        std::filesystem::path directory = std::filesystem::current_path();
        std::filesystem::path indexPath;
        for (int depth = 0; depth < 6 && !directory.empty(); ++depth) {
            const auto candidate = directory / "web" / "index.html";
            if (std::filesystem::is_regular_file(candidate)) {
                indexPath = candidate;
                break;
            }
            const auto parent = directory.parent_path();
            if (parent == directory) {
                break;
            }
            directory = parent;
        }

        if (indexPath.empty()) {
            sendError(response, 503, "frontend_not_found",
                      "Frontend files were not found. Start DayPick from the project directory.");
            return;
        }

        std::ifstream file(indexPath, std::ios::binary);
        if (!file) {
            sendError(response, 500, "frontend_read_error",
                      "The frontend entry page could not be read.");
            return;
        }

        const std::string page{std::istreambuf_iterator<char>(file),
                               std::istreambuf_iterator<char>()};
        response.set_content(page, "text/html; charset=utf-8");
    });

    server_.Get("/api/health", [](const httplib::Request&, httplib::Response& response) {
        sendJson(response, 200, Json{{"status", "ok"}, {"application", "DayPick"}});
    });


    server_.Get("/api/settings", [settingsService](const httplib::Request&,
                                                     httplib::Response& response) {
        handleApiErrors(response, [&] {
            sendJson(response, 200, settingsToJson(settingsService->getSettings()));
        });
    });

    server_.Put("/api/settings", [settingsService](const httplib::Request& request,
                                                    httplib::Response& response) {
        handleApiErrors(response, [&] {
            const Json body = parseRequestBody(request);
            const domain::UserSettings settings = settingsFromJson(body);
            settingsService->updateSettings(settings);
            sendJson(response, 200, settingsToJson(settings));
        });
    });


    server_.Get("/api/horoscope/signs", [](const httplib::Request&,
                                               httplib::Response& response) {
        sendJson(response, 200, zodiacSignsToJson());
    });

    server_.Get("/api/horoscope", [horoscopeService, settingsService](
        const httplib::Request& request, httplib::Response& response) {
        handleApiErrors(response, [&] {
            const std::string sign = request.has_param("sign")
                ? request.get_param_value("sign") : settingsService->getSettings().zodiacSign();
            if (sign.empty()) {
                throw ApiError(400, "zodiac_sign_not_configured",
                               "Select a zodiac sign in user settings or provide the 'sign' parameter");
            }
            if (!domain::UserSettings::isSupportedZodiacSign(sign)) {
                throw ApiError(400, "unsupported_zodiac_sign",
                               "Zodiac sign must be one of the 12 supported lowercase identifiers");
            }

            const std::string date = request.has_param("date")
                ? request.get_param_value("date") : services::HoroscopeService::currentDate();
            if (!services::HoroscopeService::isValidDate(date)) {
                throw ApiError(400, "invalid_horoscope_date",
                               "Date must be a valid calendar date in YYYY-MM-DD format");
            }

            sendJson(response, 200, horoscopeToJson(horoscopeService->getHoroscope(sign, date)));
        });
    });

    server_.Get("/api/weather/cities", [weatherService](const httplib::Request& request,
                                                         httplib::Response& response) {
        handleApiErrors(response, [&] {
            if (!request.has_param("name")) {
                throw ApiError(400, "missing_city_query", "Query parameter 'name' is required");
            }
            const std::string name = request.get_param_value("name");
            std::size_t limit = 5;
            if (request.has_param("limit")) {
                const std::string value = request.get_param_value("limit");
                int parsedLimit = 0;
                const auto [position, error] = std::from_chars(
                    value.data(), value.data() + value.size(), parsedLimit);
                if (error != std::errc{} || position != value.data() + value.size() ||
                    parsedLimit < 1 || parsedLimit > 10) {
                    throw ApiError(400, "invalid_city_limit", "City search limit must be from 1 to 10");
                }
                limit = static_cast<std::size_t>(parsedLimit);
            }

            const auto cities = weatherService->searchCities(name, limit);
            Json result = Json::array();
            for (const auto& city : cities) {
                result.push_back(cityToJson(city));
            }
            sendJson(response, 200, result);
        });
    });

    server_.Get("/api/weather/forecast", [weatherService, settingsService](
        const httplib::Request& request, httplib::Response& response) {
        handleApiErrors(response, [&] {
            const int days = request.has_param("days")
                ? parseForecastDays(request.get_param_value("days")) : 7;

            const bool hasLatitude = request.has_param("latitude");
            const bool hasLongitude = request.has_param("longitude");
            if (hasLatitude != hasLongitude) {
                throw ApiError(400, "invalid_coordinates",
                               "Both 'latitude' and 'longitude' parameters are required together");
            }

            domain::WeatherForecast forecast;
            if (hasLatitude && hasLongitude) {
                domain::City selectedCity;
                selectedCity.name = request.has_param("city")
                    ? request.get_param_value("city") : "Selected location";
                selectedCity.country = request.has_param("country")
                    ? request.get_param_value("country") : std::string{};
                selectedCity.admin1 = request.has_param("admin1")
                    ? request.get_param_value("admin1") : std::string{};
                selectedCity.latitude = parseCoordinate(request.get_param_value("latitude"), "latitude");
                selectedCity.longitude = parseCoordinate(request.get_param_value("longitude"), "longitude");
                selectedCity.timezone = request.has_param("timezone")
                    ? request.get_param_value("timezone") : "auto";
                if (!selectedCity.isValid()) {
                    throw ApiError(400, "invalid_coordinates",
                                   "Coordinates must be within latitude/longitude ranges");
                }
                forecast = weatherService->getForecast(selectedCity, days);
            } else {
                std::string city = request.has_param("city")
                    ? request.get_param_value("city") : settingsService->getSettings().city();
                if (city.empty()) {
                    throw ApiError(400, "city_not_configured",
                                   "Select a city in user settings or provide the 'city' parameter");
                }
                forecast = weatherService->getForecast(city, days);
            }
            sendJson(response, 200, forecastToJson(forecast));
        });
    });

    if (activityProfileService != nullptr) {
        server_.Get("/api/activities", [activityProfileService](
            const httplib::Request&, httplib::Response& response) {
            handleApiErrors(response, [&] {
                sendJson(response, 200,
                         activityProfilesToJson(activityProfileService->getAllProfiles()));
            });
        });

        server_.Post("/api/activities", [activityProfileService](
            const httplib::Request& request, httplib::Response& response) {
            handleApiErrors(response, [&] {
                const Json body = parseRequestBody(request);
                const auto profile = activityProfileService->createCustomProfile(
                    activityProfileFromJson(body));
                sendJson(response, 201, activityProfileToJson(profile));
            });
        });

        server_.Put(R"(/api/activities/(custom_\d+))", [activityProfileService](
            const httplib::Request& request, httplib::Response& response) {
            handleApiErrors(response, [&] {
                const std::string id = request.matches[1].str();
                const Json body = parseRequestBody(request);
                auto profile = activityProfileFromJson(body);
                if (!activityProfileService->updateCustomProfile(id, std::move(profile))) {
                    sendError(response, 404, "activity_not_found", "Custom activity was not found");
                    return;
                }
                const auto updated = activityProfileService->getProfile(id);
                if (!updated.has_value()) {
                    sendError(response, 404, "activity_not_found", "Custom activity was not found");
                    return;
                }
                sendJson(response, 200, activityProfileToJson(*updated));
            });
        });

        server_.Delete(R"(/api/activities/(custom_\d+))", [activityProfileService](
            const httplib::Request& request, httplib::Response& response) {
            handleApiErrors(response, [&] {
                const std::string id = request.matches[1].str();
                if (!activityProfileService->deleteCustomProfile(id)) {
                    sendError(response, 404, "activity_not_found", "Custom activity was not found");
                    return;
                }
                response.status = 204;
            });
        });
    }

    if (recommendationService != nullptr) {
        server_.Post("/api/recommendations", [recommendationService](
            const httplib::Request& request, httplib::Response& response) {
            handleApiErrors(response, [&] {
                const Json body = parseRequestBody(request);
                domain::RecommendationRequest recommendationRequest;
                recommendationRequest.activity = requiredString(body, "activity");
                recommendationRequest.fromDate = requiredString(body, "from");
                recommendationRequest.toDate = requiredString(body, "to");

                const auto limitIt = body.find("limit");
                if (limitIt != body.end()) {
                    if (!limitIt->is_number_integer()) {
                        throw ApiError(400, "invalid_recommendation_limit",
                                       "Field 'limit' must be an integer from 1 to 10");
                    }
                    if (limitIt->is_number_unsigned()) {
                        const auto parsedLimit = limitIt->get<std::uint64_t>();
                        if (parsedLimit < 1 || parsedLimit > 10) {
                            throw ApiError(400, "invalid_recommendation_limit",
                                           "Field 'limit' must be an integer from 1 to 10");
                        }
                        recommendationRequest.limit = static_cast<int>(parsedLimit);
                    } else {
                        const auto parsedLimit = limitIt->get<std::int64_t>();
                        if (parsedLimit < 1 || parsedLimit > 10) {
                            throw ApiError(400, "invalid_recommendation_limit",
                                           "Field 'limit' must be an integer from 1 to 10");
                        }
                        recommendationRequest.limit = static_cast<int>(parsedLimit);
                    }
                }

                const auto result = recommendationService->recommend(recommendationRequest);
                sendJson(response, 200, recommendationResultToJson(result));
            });
        });
    }

    server_.Get("/api/events", [calendarService](const httplib::Request& request,
                                                 httplib::Response& response) {
        handleApiErrors(response, [&] {
            if (!request.has_param("from") || !request.has_param("to")) {
                throw ApiError(400, "missing_date_range",
                               "Both 'from' and 'to' query parameters are required");
            }

            const std::string from = request.get_param_value("from");
            const std::string to = request.get_param_value("to");
            const auto events = calendarService->getEventsBetween(from, to);
            sendJson(response, 200, eventsToJson(events));
        });
    });

    server_.Get(R"(/api/events/(\d+))", [calendarService](const httplib::Request& request,
                                                  httplib::Response& response) {
        handleApiErrors(response, [&] {
            const std::int64_t id = parseEventId(request.matches[1].str());
            const auto event = calendarService->getEvent(id);
            if (!event.has_value()) {
                sendError(response, 404, "event_not_found", "Event was not found");
                return;
            }
            sendJson(response, 200, eventToJson(*event));
        });
    });

    server_.Post("/api/events", [calendarService](const httplib::Request& request,
                                                  httplib::Response& response) {
        handleApiErrors(response, [&] {
            const Json body = parseRequestBody(request);
            const domain::Event event = eventFromJson(body);
            const domain::Event created = calendarService->createEvent(event);
            sendJson(response, 201, eventToJson(created));
        });
    });

    server_.Put(R"(/api/events/(\d+))", [calendarService](const httplib::Request& request,
                                                  httplib::Response& response) {
        handleApiErrors(response, [&] {
            const std::int64_t id = parseEventId(request.matches[1].str());
            const Json body = parseRequestBody(request);
            domain::Event replacement = eventFromJson(body);
            if (!calendarService->updateEvent(id, replacement)) {
                sendError(response, 404, "event_not_found", "Event was not found");
                return;
            }
            replacement.assignId(id);
            sendJson(response, 200, eventToJson(replacement));
        });
    });

    server_.Delete(R"(/api/events/(\d+))", [calendarService](const httplib::Request& request,
                                                     httplib::Response& response) {
        handleApiErrors(response, [&] {
            const std::int64_t id = parseEventId(request.matches[1].str());
            if (!calendarService->deleteEvent(id)) {
                sendError(response, 404, "event_not_found", "Event was not found");
                return;
            }
            response.status = 204;
        });
    });

    server_.set_error_handler([](const httplib::Request&, httplib::Response& response) {
        // A route may already have produced a detailed JSON 404 (for example,
        // event_not_found). Only create the generic body when none exists.
        if (response.status == 404 && response.body.empty()) {
            sendError(response, 404, "route_not_found", "API route was not found");
        }
    });
}

} // namespace daypick::http
