#include "daypick/infrastructure/horoscope/astrology_api_horoscope_provider.h"

#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return value;
}

std::string stringValue(const Json& object, const char* key) {
    if (!object.is_object()) {
        return {};
    }
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_string()) {
        return {};
    }
    return trim(iterator->get<std::string>());
}

std::optional<std::string> sectionValue(const Json& object,
                                        const char* primary,
                                        const char* alternate = nullptr) {
    if (!object.is_object()) {
        return std::nullopt;
    }

    std::string value = stringValue(object, primary);
    if (value.empty() && alternate != nullptr) {
        value = stringValue(object, alternate);
    }
    if (value.empty()) {
        return std::nullopt;
    }
    return value;
}

const Json& horoscopePayload(const Json& root) {
    static const Json empty = Json::object();
    if (!root.is_object()) {
        return empty;
    }

    const auto direct = root.find("horoscope");
    if (direct != root.end() && direct->is_object()) {
        return *direct;
    }

    const auto data = root.find("data");
    if (data != root.end() && data->is_object()) {
        const auto nested = data->find("horoscope");
        if (nested != data->end() && nested->is_object()) {
            return *nested;
        }
        return *data;
    }

    const auto result = root.find("result");
    if (result != root.end() && result->is_object()) {
        const auto nested = result->find("horoscope");
        if (nested != result->end() && nested->is_object()) {
            return *nested;
        }
        return *result;
    }

    return root;
}

std::string providerMessage(const Json& root) {
    if (!root.is_object()) {
        return {};
    }

    const auto error = root.find("error");
    if (error != root.end()) {
        if (error->is_string()) {
            return trim(error->get<std::string>());
        }
        if (error->is_object()) {
            std::string message = stringValue(*error, "message");
            if (message.empty()) {
                message = stringValue(*error, "detail");
            }
            const std::string code = stringValue(*error, "code");
            if (!code.empty()) {
                message = code + (message.empty() ? std::string{} : ": " + message);
            }
            return message;
        }
    }

    std::string detail = stringValue(root, "detail");
    if (detail.empty()) {
        detail = stringValue(root, "message");
    }
    return detail;
}

void appendSection(std::ostringstream& output, bool& hasContent, const char* label,
                   const std::optional<std::string>& value) {
    if (!value.has_value()) {
        return;
    }
    if (hasContent) {
        output << "\n\n";
    }
    output << label << ": " << *value;
    hasContent = true;
}

std::string composeText(const Json& textObject,
                        const std::optional<std::string>& general,
                        const std::optional<std::string>& love,
                        const std::optional<std::string>& career,
                        const std::optional<std::string>& health,
                        const std::optional<std::string>& finance) {
    if (textObject.is_string()) {
        return trim(textObject.get<std::string>());
    }

    std::ostringstream output;
    bool hasContent = false;
    appendSection(output, hasContent, "Общий прогноз", general);
    appendSection(output, hasContent, "Отношения", love);
    appendSection(output, hasContent, "Работа и карьера", career);
    appendSection(output, hasContent, "Самочувствие", health);
    appendSection(output, hasContent, "Финансы", finance);

    if (textObject.is_object()) {
        static const std::vector<std::pair<const char*, const char*>> extraSections{
            {"family", "Семья"},
            {"friends", "Друзья"},
            {"education", "Обучение"},
            {"travel", "Путешествия"},
            {"spirituality", "Духовность"},
            {"creativity", "Творчество"},
            {"personal_growth", "Личное развитие"},
            {"advice", "Совет"}
        };
        for (const auto& [key, label] : extraSections) {
            const std::string value = stringValue(textObject, key);
            if (!value.empty()) {
                if (hasContent) {
                    output << "\n\n";
                }
                output << label << ": " << value;
                hasContent = true;
            }
        }
    }
    return trim(output.str());
}

std::string httpErrorMessage(const HttpResponse& response) {
    std::string detail;
    try {
        const Json root = Json::parse(response.body);
        detail = providerMessage(root);
    } catch (const Json::parse_error&) {
        // Keep a concise status message if the provider or gateway returned HTML.
    }

    std::string message = "Astrology API returned HTTP " +
                          std::to_string(response.statusCode);
    if (!detail.empty()) {
        message += ": " + detail;
    }

    if (response.statusCode == 401) {
        message += ". Check ASTROLOGY_API_KEY in the server environment.";
    } else if (response.statusCode == 403) {
        message += ". The API key may not have access to this endpoint or plan.";
    } else if (response.statusCode == 429) {
        message += ". The monthly request limit may have been reached.";
    }
    return message;
}

} // namespace

AstrologyApiHoroscopeProvider::AstrologyApiHoroscopeProvider(IHttpTransport& transport,
                                                             std::string apiKey)
    : transport_(transport), apiKey_(std::move(apiKey)) {}

domain::Horoscope AstrologyApiHoroscopeProvider::getDailyHoroscope(
    const std::string& sign, const std::string& date, const std::string& language) {
    if (apiKey_.empty()) {
        throw HoroscopeProviderError(
            "ASTROLOGY_API_KEY is not configured. Set the environment variable before requesting a horoscope.");
    }
    if (language != "ru") {
        throw std::invalid_argument("DayPick currently requests horoscope content in Russian");
    }

    // The official Astrology API v3 client sends sign/date and report options in JSON.
    const Json requestBody{
        {"sign", sign},
        {"date", date},
        {"language", language},
        {"tradition", "universal"},
        {"format", "paragraph"},
        {"emoji", false}
    };
    const HttpHeaders headers{
        {"Authorization", "Bearer " + apiKey_},
        {"Accept", "application/json"}
    };

    constexpr const char* host = "api.astrology-api.io";
    constexpr const char* path = "/api/v3/horoscope/sign/daily/text";
    HttpResponse response;
    try {
        response = transport_.postJson(host, path, requestBody.dump(), headers);
    } catch (const WeatherProviderError& error) {
        throw HoroscopeProviderError(
            "Astrology API HTTPS transport failed: " + std::string(error.what()));
    }

    if (response.statusCode != 200) {
        throw HoroscopeProviderError(httpErrorMessage(response));
    }

    Json root;
    try {
        root = Json::parse(response.body);
    } catch (const Json::parse_error&) {
        throw HoroscopeProviderError("Astrology API returned invalid JSON");
    }
    if (!root.is_object()) {
        throw HoroscopeProviderError("Astrology API returned an unexpected JSON structure");
    }

    const std::string status = lower(stringValue(root, "status"));
    const std::string error = providerMessage(root);
    const auto errorField = root.find("error");
    const bool hasProviderError = errorField != root.end() && !errorField->is_null() &&
                                  !(errorField->is_string() && errorField->get<std::string>().empty());
    if (status == "error" || hasProviderError) {
        throw HoroscopeProviderError(error.empty()
            ? "Astrology API reported an unsuccessful horoscope request" : error);
    }
    if (!status.empty() && status != "ok" && status != "success") {
        throw HoroscopeProviderError("Astrology API returned an unexpected status: " + status);
    }

    const Json* payloadPointer = nullptr;

    // Новый формат Astrology API:
    // { "success": true, "data": { "text": "...", ... } }
    const auto dataIterator = root.find("data");

    if (dataIterator != root.end() && dataIterator->is_object()) {
        const auto textIterator = dataIterator->find("text");

        if (textIterator != dataIterator->end() && textIterator->is_string()) {
            payloadPointer = &(*dataIterator);
        }
    }

    // Поддержка старого структурированного формата
    if (payloadPointer == nullptr) {
        payloadPointer = &horoscopePayload(root);
    }

    const Json& payload = *payloadPointer;
    if (!payload.is_object()) {
        throw HoroscopeProviderError("Astrology API response does not contain horoscope data");
    }

    const std::string returnedSign = lower(stringValue(payload, "sign"));
    if (!returnedSign.empty() && returnedSign != lower(sign)) {
        throw HoroscopeProviderError("Astrology API returned a horoscope for a different zodiac sign");
    }

    const std::string returnedDate = stringValue(payload, "date");
    const std::string returnedLanguage = lower(
        !stringValue(payload, "lang").empty()
            ? stringValue(payload, "lang")
            : (!stringValue(payload, "language").empty()
                ? stringValue(payload, "language") : language));
    if (returnedLanguage != language) {
        throw HoroscopeProviderError(
            "Astrology API did not return Russian content; check language availability for this endpoint");
    }

    const Json textIterator = payload.value("text", Json::object());
    const std::optional<std::string> general = sectionValue(textIterator, "general", "overview");
    const std::optional<std::string> love = sectionValue(textIterator, "love", "relationships");
    const std::optional<std::string> career = sectionValue(textIterator, "career", "work");
    const std::optional<std::string> health = sectionValue(textIterator, "health", "wellbeing");
    const std::optional<std::string> finance = sectionValue(textIterator, "finance");
    const std::optional<std::string> advice = sectionValue(textIterator, "advice");

    domain::Horoscope result;
    result.signId = sign;
    result.date = date;
    result.general = general;
    result.relationships = love;
    result.work = career;
    result.wellbeing = health;
    result.finance = finance;
    result.advice = advice;
    result.text = composeText(textIterator, general, love, career, health, finance);

    if (result.text.empty()) {
        result.text = stringValue(payload, "summary");
    }
    if (result.text.empty()) {
        result.text = stringValue(payload, "description");
    }
    if (result.text.empty()) {
        throw HoroscopeProviderError("Astrology API returned an empty horoscope");
    }

    result.disclaimer =
        "Гороскоп предоставлен для развлекательных и информационных целей. "
        "Он не является научным прогнозом и не должен служить основанием для важных решений.";
    result.provider = "Astrology API";
    result.language = returnedLanguage;
    result.attribution = "Источник: Astrology API (astrology-api.io)";
    result.textDate = returnedDate.empty() ? date : returnedDate;
    if (!returnedDate.empty() && returnedDate != date) {
        result.stale = true;
        result.fallbackReason = "provider_date_mismatch";
    }
    return result;
}

} // namespace daypick::infrastructure
