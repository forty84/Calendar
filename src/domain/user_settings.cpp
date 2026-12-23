#include "daypick/domain/user_settings.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <string_view>
#include <utility>

namespace daypick::domain {
namespace {

constexpr std::array<std::string_view, 12> ZODIAC_SIGNS{
    "aries", "taurus", "gemini", "cancer", "leo", "virgo",
    "libra", "scorpio", "sagittarius", "capricorn", "aquarius", "pisces"
};

bool isWhitespaceOnly(std::string_view value) {
    return std::all_of(value.begin(), value.end(), [](unsigned char character) {
        return std::isspace(character) != 0;
    });
}

} // namespace

UserSettings::UserSettings(std::string city,
                           std::string zodiacSign,
                           std::array<bool, 7> preferredWeekdays)
    : city_(std::move(city)),
      zodiacSign_(std::move(zodiacSign)),
      preferredWeekdays_(preferredWeekdays) {}

const std::string& UserSettings::city() const noexcept { return city_; }
const std::string& UserSettings::zodiacSign() const noexcept { return zodiacSign_; }
const std::array<bool, 7>& UserSettings::preferredWeekdays() const noexcept {
    return preferredWeekdays_;
}

bool UserSettings::isValid(std::string* error) const {
    const auto setError = [error](const char* message) {
        if (error != nullptr) {
            *error = message;
        }
    };

    if (city_.size() > 100) {
        setError("City must not exceed 100 characters");
        return false;
    }

    if (!city_.empty() && isWhitespaceOnly(city_)) {
        setError("City must not contain only whitespace");
        return false;
    }

    if (!zodiacSign_.empty() && !isSupportedZodiacSign(zodiacSign_)) {
        setError("Zodiac sign must be one of the 12 supported lowercase identifiers");
        return false;
    }

    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool UserSettings::isSupportedZodiacSign(const std::string& sign) noexcept {
    return std::find(ZODIAC_SIGNS.begin(), ZODIAC_SIGNS.end(), sign) != ZODIAC_SIGNS.end();
}

} // namespace daypick::domain
