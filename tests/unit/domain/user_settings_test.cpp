#include "daypick/domain/user_settings.h"

#include <gtest/gtest.h>

#include <array>
#include <string>

using daypick::domain::UserSettings;

TEST(UserSettingsValidation, AcceptsUnconfiguredDefaults) {
    const UserSettings settings;

    EXPECT_TRUE(settings.isValid());
    EXPECT_TRUE(settings.city().empty());
    EXPECT_TRUE(settings.zodiacSign().empty());
    EXPECT_EQ(settings.preferredWeekdays(),
              (std::array<bool, 7>{true, true, true, true, true, true, true}));
}

TEST(UserSettingsValidation, AcceptsSupportedZodiacSignAndCity) {
    const UserSettings settings{"London", "scorpio"};

    EXPECT_TRUE(settings.isValid());
    EXPECT_EQ(settings.city(), "London");
    EXPECT_EQ(settings.zodiacSign(), "scorpio");
}

TEST(UserSettingsValidation, RejectsUnsupportedZodiacSign) {
    const UserSettings settings{"London", "ophiuchus"};
    std::string error;

    EXPECT_FALSE(settings.isValid(&error));
    EXPECT_FALSE(error.empty());
}

TEST(UserSettingsValidation, RejectsCityContainingOnlyWhitespace) {
    const UserSettings settings{"   ", "aries"};

    EXPECT_FALSE(settings.isValid());
}

TEST(UserSettingsValidation, RejectsCityLongerThanOneHundredCharacters) {
    const UserSettings settings{std::string(101, 'a'), "aries"};

    EXPECT_FALSE(settings.isValid());
}
