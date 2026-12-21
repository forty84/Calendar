#include "daypick/infrastructure/horoscope/astroway_horoscope_provider.h"

#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <utility>

namespace daypick::infrastructure {
namespace {

using Json = nlohmann::json;

std::string trim(std::string value) {
    const auto isSpace = [](unsigned char character) {
        return std::isspace(character) != 0;
    };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), isSpace));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), isSpace).base(), value.end());
    return value;
}

std::string optionalString(const Json& object, const char* key) {
    if (!object.is_object()) {
        return {};
    }
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_string()) {
        return {};
    }
    return iterator->get<std::string>();
}

std::optional<std::string> optionalSection(const Json& sections,
                                           const char* key) {
    if (!sections.is_object()) {
        return std::nullopt;
    }
    const auto iterator = sections.find(key);
    if (iterator == sections.end() || !iterator->is_string()) {
        return std::nullopt;
    }
    const std::string value = trim(iterator->get<std::string>());
    if (value.empty()) {
        return std::nullopt;
    }
    return value;
}

const Json& findFallback(const Json& root, const Json& data) {
    static const Json empty = Json::object();
    const auto rootFallback = root.find("fallback");
    if (rootFallback != root.end() && rootFallback->is_object()) {
        return *rootFallback;
    }
    const auto dataFallback = data.find("fallback");
    if (dataFallback != data.end() && dataFallback->is_object()) {
        return *dataFallback;
    }
    return empty;
}

std::string providerErrorMessage(const Json& root, const std::string& fallback) {
    const auto error = root.find("error");
    const std::string message = error == root.end()
        ? std::string{} : optionalString(*error, "message");
    return message.empty() ? fallback : message;
}

std::string httpErrorMessage(const HttpResponse& response) {
    std::string code;
    std::string message;
    std::string requestId;

    try {
        const Json root = Json::parse(response.body);
        const auto error = root.find("error");
        if (error != root.end() && error->is_object()) {
            code = optionalString(*error, "code");
            message = optionalString(*error, "message");
            requestId = optionalString(*error, "request_id");
        }
    } catch (const Json::parse_error&) {
        // The provider may return a non-JSON proxy or gateway error page.
    }

    std::string result = "AstroWay returned HTTP " + std::to_string(response.statusCode);
    if (!code.empty()) {
        result += " (" + code + ")";
    }
    if (!message.empty()) {
        result += ": " + message;
    }

    if (response.statusCode == 403) {
        if (code == "ENDPOINT_NOT_IN_SCOPE") {
            result += ". Enable the 'horoscope/daily' endpoint in the API key's allowed_endpoints scope.";
        } else if (code == "ORIGIN_FORBIDDEN") {
            result += ". This server-only key received an Origin or Referer header; use it only from the DayPick backend.";
        } else if (code == "ORIGIN_REQUIRED") {
            result += ". This is a publishable browser key (pk_). Use a server key (aw_live_ or aw_test_) for DayPick's backend.";
        } else if (code == "ORIGIN_NOT_ALLOWED") {
            result += ". The request origin is not in this key's allowed origins. DayPick should use a server-only key.";
        } else if (code == "PUBLISHABLE_KEY_UNBOUNDED") {
            result += ". A publishable key requires both a credit budget and an endpoint scope; preferably use a server-only key for DayPick.";
        } else if (code.empty()) {
            result += ". Check that this is a server key (aw_live_ or aw_test_) and that its endpoint scope allows 'horoscope/daily'.";
        }
    }

    if (!requestId.empty()) {
        result += " Request ID: " + requestId;
    }
    return result;
}

} // namespace

AstroWayHoroscopeProvider::AstroWayHoroscopeProvider(IHttpTransport& transport,
                                                     std::string apiKey)
    : transport_(transport), apiKey_(std::move(apiKey)) {}

domain::Horoscope AstroWayHoroscopeProvider::getDailyHoroscope(
    const std::string& sign, const std::string& date, const std::string& language) {
    if (apiKey_.empty()) {
        throw HoroscopeProviderError(
            "ASTROWAY_API_KEY is not configured. Set the environment variable before requesting a horoscope.");
    }
    if (language != "ru") {
        throw std::invalid_argument("DayPick currently requests horoscope content in Russian");
    }

    const Json requestBody{
        {"sign", sign},
        {"date", date},
        {"language", language},
        {"style", "plain"},
        {"length", "medium"},
        {"topics", Json::array({"overview", "love", "career", "health", "finance", "advice"})}
    };
    const HttpHeaders headers{
        {"X-Api-Key", apiKey_},
        {"Accept", "application/json"},
        {"Accept-Language", "ru"}
    };

    constexpr const char* host = "api.astroway.info";
    constexpr const char* path = "/v1/horoscope/daily";
    const HttpResponse response = transport_.postJson(
        host, path, requestBody.dump(), headers);

    if (response.statusCode == 401) {
        throw HoroscopeProviderError(
            "AstroWay API rejected the key. Check ASTROWAY_API_KEY.");
    }
    if (response.statusCode == 429) {
        throw HoroscopeProviderError(
            "AstroWay API request limit or credit allowance has been reached.");
    }
    if (response.statusCode != 200) {
        throw HoroscopeProviderError(httpErrorMessage(response));
    }

    Json root;
    try {
        root = Json::parse(response.body);
    } catch (const Json::parse_error&) {
        throw HoroscopeProviderError("AstroWay returned invalid JSON");
    }
    if (!root.is_object()) {
        throw HoroscopeProviderError("AstroWay returned an unexpected JSON structure");
    }
    const auto ok = root.find("ok");
    if (ok == root.end() || !ok->is_boolean() || !ok->get<bool>()) {
        throw HoroscopeProviderError(providerErrorMessage(
            root, "AstroWay reported an unsuccessful horoscope request"));
    }

    const auto dataIterator = root.find("data");
    if (dataIterator == root.end() || !dataIterator->is_object()) {
        throw HoroscopeProviderError("AstroWay response does not contain horoscope data");
    }
    const Json& data = *dataIterator;

    const std::string returnedSign = optionalString(data, "sign");
    if (!returnedSign.empty() && returnedSign != sign) {
        throw HoroscopeProviderError("AstroWay returned a horoscope for a different zodiac sign");
    }

    const Json& fallback = findFallback(root, data);
    const std::string fallbackLanguage = optionalString(fallback, "textLanguage");
    const std::string returnedLanguage = fallbackLanguage.empty()
        ? optionalString(data, "language") : fallbackLanguage;
    if (returnedLanguage != "ru") {
        throw HoroscopeProviderError(
            "AstroWay did not return Russian content; check language availability");
    }

    domain::Horoscope result;
    result.signId = sign;
    result.date = date;
    result.text = trim(optionalString(data, "horoscope"));
    if (result.text.empty()) {
        throw HoroscopeProviderError("AstroWay returned an empty horoscope");
    }

    const Json sections = data.value("sections", Json::object());
    result.general = optionalSection(sections, "overview");
    result.relationships = optionalSection(sections, "love");
    result.work = optionalSection(sections, "career");
    result.wellbeing = optionalSection(sections, "health");
    result.finance = optionalSection(sections, "finance");
    result.advice = optionalSection(sections, "advice");
    if (!result.general.has_value() && !result.relationships.has_value() &&
        !result.work.has_value() && !result.wellbeing.has_value() &&
        !result.finance.has_value() && !result.advice.has_value()) {
        result.general = result.text;
    }

    result.disclaimer =
        "Гороскоп создан с помощью ИИ и предназначен только для развлечения. "
        "Он не является научным прогнозом и не должен служить основанием для важных решений.";
    result.model = optionalString(data, "model");
    result.language = returnedLanguage;
    result.attribution = "Источник: AstroWay API";
    result.provider = "AstroWay";

    result.stale = !fallback.empty();
    result.textDate = optionalString(fallback, "textDate");
    if (result.textDate.empty()) {
        result.textDate = date;
    }
    result.fallbackReason = optionalString(fallback, "reason");

    const std::string returnedDate = optionalString(data, "date");
    if (!returnedDate.empty() && returnedDate != date && result.textDate == date) {
        result.stale = true;
        result.textDate = returnedDate;
        result.fallbackReason = "provider_date_mismatch";
    }

    return result;
}

} // namespace daypick::infrastructure
