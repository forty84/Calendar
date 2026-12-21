#pragma once

#include <array>
#include <string>

namespace daypick::domain {

/**
 * @brief Stores the single local user's location and planning preferences.
 *
 * Weekdays are ordered Monday through Sunday. An empty city or zodiac sign
 * means that the user has not configured that value yet.
 */
class UserSettings {
public:
    UserSettings(std::string city = {},
                 std::string zodiacSign = {},
                 std::array<bool, 7> preferredWeekdays = {true, true, true, true,
                                                          true, true, true});

    [[nodiscard]] const std::string& city() const noexcept;
    [[nodiscard]] const std::string& zodiacSign() const noexcept;
    [[nodiscard]] const std::array<bool, 7>& preferredWeekdays() const noexcept;

    /** @brief Checks city and zodiac sign constraints. */
    [[nodiscard]] bool isValid(std::string* error = nullptr) const;

    /** @brief Returns whether the supplied zodiac sign is supported. */
    [[nodiscard]] static bool isSupportedZodiacSign(const std::string& sign) noexcept;

private:
    std::string city_;
    std::string zodiacSign_;
    std::array<bool, 7> preferredWeekdays_;
};

} // namespace daypick::domain
