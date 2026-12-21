#include "daypick/services/horoscope_service.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>

namespace daypick::services {
namespace {

bool parseDateParts(const std::string& date, int& year, unsigned& month, unsigned& day) noexcept {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
        return false;
    }

    const auto parseNumber = [&date](std::size_t start, std::size_t length, int& result) {
        result = 0;
        for (std::size_t index = start; index < start + length; ++index) {
            const char character = date[index];
            if (character < '0' || character > '9') {
                return false;
            }
            result = result * 10 + (character - '0');
        }
        return true;
    };

    int monthNumber = 0;
    int dayNumber = 0;
    if (!parseNumber(0, 4, year) || !parseNumber(5, 2, monthNumber) ||
        !parseNumber(8, 2, dayNumber)) {
        return false;
    }
    if (year < 1900 || year > 9999 || monthNumber < 1 || monthNumber > 12 ||
        dayNumber < 1 || dayNumber > 31) {
        return false;
    }

    month = static_cast<unsigned>(monthNumber);
    day = static_cast<unsigned>(dayNumber);
    const std::chrono::year_month_day parsed{
        std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}
    };
    return parsed.ok();
}

} // namespace

HoroscopeService::HoroscopeService(
    infrastructure::IHoroscopeProvider& provider,
    infrastructure::IHoroscopeUsageRepository* usageRepository)
    : provider_(provider), usageRepository_(usageRepository) {}

bool HoroscopeService::isValidDate(const std::string& date) noexcept {
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    return parseDateParts(date, year, month, day);
}

std::string HoroscopeService::currentDate() {
    const std::time_t now = std::time(nullptr);
    std::tm localTime{};
#ifdef _WIN32
    if (localtime_s(&localTime, &now) != 0) {
        throw std::runtime_error("Could not determine the local calendar date");
    }
#else
    if (localtime_r(&now, &localTime) == nullptr) {
        throw std::runtime_error("Could not determine the local calendar date");
    }
#endif

    std::ostringstream result;
    result << std::setfill('0') << std::setw(4) << localTime.tm_year + 1900 << '-'
           << std::setw(2) << localTime.tm_mon + 1 << '-'
           << std::setw(2) << localTime.tm_mday;
    return result.str();
}

domain::Horoscope HoroscopeService::getHoroscope(
    const std::string& sign, const std::string& date, const std::string& language) {
    const auto& signs = domain::zodiacSigns();
    const auto signIterator = std::find_if(signs.begin(), signs.end(), [&sign](const auto& item) {
        return item.id == sign;
    });
    if (signIterator == signs.end()) {
        throw std::invalid_argument(
            "Zodiac sign must be one of the 12 supported lowercase identifiers");
    }
    if (!isValidDate(date)) {
        throw std::invalid_argument(
            "Date must be a valid calendar date in YYYY-MM-DD format");
    }
    if (language != "ru") {
        throw std::invalid_argument("DayPick currently supports Russian horoscope content only");
    }

    const std::string cacheKey = sign + "|" + date + "|" + language;
    if (const auto cached = horoscopeCache_.get(cacheKey); cached.has_value()) {
        return *cached;
    }

    if (usageRepository_ != nullptr) {
        const std::string currentMonth = currentDate().substr(0, 7);
        usageRepository_->ensureMonth(currentMonth, 0);
        if (!usageRepository_->tryReserveRequest(currentMonth, monthlyRequestLimit())) {
            throw HoroscopeQuotaExceededError(
                "The Astrology API monthly limit of 50 requests has been reached");
        }
    }

    domain::Horoscope horoscope = provider_.getDailyHoroscope(sign, date, language);
    if (horoscope.signId != sign || horoscope.date != date || horoscope.text.empty() ||
        horoscope.language != language) {
        throw std::runtime_error("Horoscope provider returned incomplete or mismatched data");
    }
    horoscope.signName = std::string(signIterator->nameRu);
    if (horoscope.textDate.empty()) {
        horoscope.textDate = date;
    }
    if (horoscope.disclaimer.empty()) {
        horoscope.disclaimer =
            "Гороскоп носит развлекательный характер и не является научным прогнозом.";
    }

    // Fresh forecasts are cached for most of a day; stale fallback text is retried sooner.
    const auto ttl = horoscope.stale ? std::chrono::minutes(5) : std::chrono::hours(20);
    horoscopeCache_.put(cacheKey, horoscope, ttl);
    return horoscope;
}

void HoroscopeService::clearCache() {
    horoscopeCache_.clear();
}

} // namespace daypick::services
