#include "daypick/infrastructure/repositories/sqlite_event_repository.h"
#include "daypick/infrastructure/repositories/sqlite_user_settings_repository.h"

#include <gtest/gtest.h>

#include <sqlite3.h>

#include <array>
#include <filesystem>
#include <stdexcept>
#include <string>

using daypick::domain::UserSettings;
using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteUserSettingsRepository;
using daypick::infrastructure::SqliteEventRepository;

TEST(SqliteUserSettingsRepository, ReturnsDefaultsForNewDatabase) {
    SqliteDatabase database(":memory:");
    SqliteUserSettingsRepository repository(database);

    const UserSettings settings = repository.get();

    EXPECT_TRUE(settings.city().empty());
    EXPECT_TRUE(settings.zodiacSign().empty());
    EXPECT_EQ(settings.preferredWeekdays(),
              (std::array<bool, 7>{true, true, true, true, true, true, true}));
}

TEST(SqliteUserSettingsRepository, SavesAndReplacesSettings) {
    SqliteDatabase database(":memory:");
    SqliteUserSettingsRepository repository(database);
    const std::array<bool, 7> weekdays{true, true, true, true, true, false, false};

    repository.save(UserSettings{"Manchester", "aries", weekdays});
    const UserSettings restored = repository.get();

    EXPECT_EQ(restored.city(), "Manchester");
    EXPECT_EQ(restored.zodiacSign(), "aries");
    EXPECT_EQ(restored.preferredWeekdays(), weekdays);

    repository.save(UserSettings{"London", "taurus"});
    EXPECT_EQ(repository.get().city(), "London");
    EXPECT_EQ(repository.get().zodiacSign(), "taurus");
}

TEST(SqliteUserSettingsRepository, PersistsSettingsAfterReopeningDatabase) {
    const auto databasePath = std::filesystem::temp_directory_path() /
                              "daypick_user_settings_persistence_test.db";
    std::filesystem::remove(databasePath);
    const std::array<bool, 7> weekdays{false, false, true, true, true, true, true};

    {
        SqliteDatabase database(databasePath.string());
        SqliteUserSettingsRepository repository(database);
        repository.save(UserSettings{"Bristol", "libra", weekdays});
    }

    {
        SqliteDatabase database(databasePath.string());
        SqliteUserSettingsRepository repository(database);
        const UserSettings restored = repository.get();
        EXPECT_EQ(restored.city(), "Bristol");
        EXPECT_EQ(restored.zodiacSign(), "libra");
        EXPECT_EQ(restored.preferredWeekdays(), weekdays);
    }

    std::filesystem::remove(databasePath);
}


TEST(SqliteUserSettingsRepository, AddsSettingsTableToAnExistingVersion03Database) {
    const auto databasePath = std::filesystem::temp_directory_path() /
                              "daypick_v03_migration_test.db";
    std::filesystem::remove(databasePath);

    sqlite3* oldConnection = nullptr;
    ASSERT_EQ(sqlite3_open(databasePath.string().c_str(), &oldConnection), SQLITE_OK);
    const char* oldSchema = R"sql(
        CREATE TABLE events (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            title TEXT NOT NULL,
            description TEXT NOT NULL DEFAULT '',
            start_datetime TEXT NOT NULL,
            end_datetime TEXT NOT NULL,
            all_day INTEGER NOT NULL DEFAULT 0,
            location TEXT NOT NULL DEFAULT '',
            color TEXT NOT NULL DEFAULT '#4F7CAC'
        );
        INSERT INTO events (title, description, start_datetime, end_datetime,
                            all_day, location, color)
        VALUES ('Existing event', '', '2026-12-01T10:00', '2026-12-01T11:00',
                0, '', '#4F7CAC');
    )sql";
    char* errorMessage = nullptr;
    const int schemaResult = sqlite3_exec(oldConnection, oldSchema, nullptr, nullptr,
                                          &errorMessage);
    const std::string schemaError = errorMessage == nullptr ? std::string{} : errorMessage;
    sqlite3_free(errorMessage);
    sqlite3_close(oldConnection);
    ASSERT_EQ(schemaResult, SQLITE_OK) << schemaError;

    {
        SqliteDatabase database(databasePath.string());
        SqliteUserSettingsRepository settingsRepository(database);
        SqliteEventRepository eventRepository(database);

        EXPECT_TRUE(settingsRepository.get().city().empty());
        const auto events = eventRepository.getAll();
        ASSERT_EQ(events.size(), 1U);
        EXPECT_EQ(events.front().title(), "Existing event");
    }

    std::filesystem::remove(databasePath);
}

TEST(SqliteUserSettingsRepository, RejectsInvalidSettings) {
    SqliteDatabase database(":memory:");
    SqliteUserSettingsRepository repository(database);

    EXPECT_THROW(repository.save(UserSettings{"London", "not-a-sign"}),
                 std::invalid_argument);
}
