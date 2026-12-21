#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace daypick::domain {

/** @brief Public information about one supported zodiac sign. */
struct ZodiacSignInfo {
    std::string_view id;
    std::string_view nameRu;
};

/** @brief Daily horoscope content returned by an external astrology provider. */
struct Horoscope {
    std::string signId;
    std::string signName;
    std::string date;
    std::string text;
    std::optional<std::string> general;
    std::optional<std::string> relationships;
    std::optional<std::string> work;
    std::optional<std::string> wellbeing;
    std::optional<std::string> finance;
    std::optional<std::string> advice;
    std::string disclaimer;
    std::string provider{"Astrology API"};
    std::string model;
    std::string language;
    std::string attribution;
    bool stale{false};
    std::string textDate;
    std::string fallbackReason;
};

/** @brief Returns the twelve supported signs in their conventional order. */
[[nodiscard]] const std::array<ZodiacSignInfo, 12>& zodiacSigns() noexcept;

} // namespace daypick::domain
