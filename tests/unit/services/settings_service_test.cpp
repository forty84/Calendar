#include "daypick/infrastructure/repositories/sqlite_user_settings_repository.h"
#include "daypick/services/settings_service.h"

#include <gtest/gtest.h>

#include <array>
#include <stdexcept>

using daypick::domain::UserSettings;
using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteUserSettingsRepository;
using daypick::services::SettingsService;

class SettingsServiceTest : public ::testing::Test {
protected:
    SqliteDatabase database{":memory:"};
    SqliteUserSettingsRepository repository{database};
    SettingsService service{repository};
};

TEST_F(SettingsServiceTest, ReturnsDefaultSettings) {
    const UserSettings settings = service.getSettings();

    EXPECT_TRUE(settings.city().empty());
    EXPECT_TRUE(settings.zodiacSign().empty());
}

TEST_F(SettingsServiceTest, UpdatesAndReturnsSettings) {
    const std::array<bool, 7> weekdays{true, true, true, true, true, false, false};
    service.updateSettings(UserSettings{"London", "scorpio", weekdays});

    const UserSettings settings = service.getSettings();
    EXPECT_EQ(settings.city(), "London");
    EXPECT_EQ(settings.zodiacSign(), "scorpio");
    EXPECT_EQ(settings.preferredWeekdays(), weekdays);
}

TEST_F(SettingsServiceTest, RejectsInvalidSettingsWithoutChangingStoredValues) {
    service.updateSettings(UserSettings{"London", "aries"});

    EXPECT_THROW(service.updateSettings(UserSettings{"Paris", "invalid"}),
                 std::invalid_argument);
    EXPECT_EQ(service.getSettings().city(), "London");
    EXPECT_EQ(service.getSettings().zodiacSign(), "aries");
}
