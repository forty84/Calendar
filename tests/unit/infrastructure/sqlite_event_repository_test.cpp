#include "daypick/infrastructure/repositories/sqlite_event_repository.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <sqlite3.h>

using daypick::domain::Event;
using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteEventRepository;

class SqliteEventRepositoryTest : public ::testing::Test {
protected:
    SqliteDatabase database{":memory:"};
    SqliteEventRepository repository{database};
};

TEST_F(SqliteEventRepositoryTest, AddsEventAndReturnsGeneratedId) {
    const Event event{"Team meeting", "Sprint planning", "2026-12-01T10:00",
                      "2026-12-01T11:00", false, "Office", "#4F7CAC"};

    const Event saved = repository.add(event);

    EXPECT_GT(saved.id(), 0);
    EXPECT_EQ(saved.title(), "Team meeting");
    EXPECT_EQ(saved.location(), "Office");
    EXPECT_TRUE(saved.remindersEnabled());
}

TEST_F(SqliteEventRepositoryTest, FindsSavedEventById) {
    const Event saved = repository.add(
        Event{"Dentist", "Check-up", "2026-12-02T09:00", "2026-12-02T10:00"});

    const auto found = repository.getById(saved.id());

    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->id(), saved.id());
    EXPECT_EQ(found->title(), "Dentist");
}

TEST_F(SqliteEventRepositoryTest, ReturnsEmptyWhenEventDoesNotExist) {
    EXPECT_FALSE(repository.getById(999).has_value());
}

TEST_F(SqliteEventRepositoryTest, ReturnsEventsInStartTimeOrder) {
    repository.add(Event{"Later", "", "2026-12-03T12:00", "2026-12-03T13:00"});
    repository.add(Event{"Earlier", "", "2026-12-03T09:00", "2026-12-03T10:00"});

    const auto events = repository.getAll();

    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events[0].title(), "Earlier");
    EXPECT_EQ(events[1].title(), "Later");
}

TEST_F(SqliteEventRepositoryTest, FindsEventsThatOverlapRequestedPeriod) {
    repository.add(Event{"Before", "", "2026-12-04T08:00", "2026-12-04T09:00"});
    repository.add(Event{"Overlaps start", "", "2026-12-04T09:30", "2026-12-04T10:30"});
    repository.add(Event{"Inside", "", "2026-12-04T10:45", "2026-12-04T11:15"});
    repository.add(Event{"Overlaps end", "", "2026-12-04T11:45", "2026-12-04T12:30"});
    repository.add(Event{"After", "", "2026-12-04T13:00", "2026-12-04T14:00"});

    const auto events = repository.getBetween("2026-12-04T10:00", "2026-12-04T12:00");

    ASSERT_EQ(events.size(), 3U);
    EXPECT_EQ(events[0].title(), "Overlaps start");
    EXPECT_EQ(events[1].title(), "Inside");
    EXPECT_EQ(events[2].title(), "Overlaps end");
}

TEST_F(SqliteEventRepositoryTest, RejectsInvalidEvent) {
    const Event invalid{"", "", "2026-12-01T10:00", "2026-12-01T11:00"};

    EXPECT_THROW(repository.add(invalid), std::invalid_argument);
}

TEST_F(SqliteEventRepositoryTest, UpdatesExistingEvent) {
    const Event saved = repository.add(
        Event{"Old title", "Old description", "2026-12-05T10:00", "2026-12-05T11:00"});
    Event updated{"New title", "New description", "2026-12-05T12:00", "2026-12-05T13:00"};
    updated.assignId(saved.id());

    EXPECT_TRUE(repository.update(updated));

    const auto result = repository.getById(saved.id());
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->title(), "New title");
    EXPECT_EQ(result->description(), "New description");
    EXPECT_EQ(result->start(), "2026-12-05T12:00");
    EXPECT_TRUE(result->remindersEnabled());
}

TEST_F(SqliteEventRepositoryTest, ReturnsFalseWhenUpdatingMissingEvent) {
    Event event{"Missing", "", "2026-12-05T12:00", "2026-12-05T13:00"};
    event.assignId(999);

    EXPECT_FALSE(repository.update(event));
}

TEST_F(SqliteEventRepositoryTest, RemovesExistingEvent) {
    const Event saved = repository.add(
        Event{"To remove", "", "2026-12-06T10:00", "2026-12-06T11:00"});

    EXPECT_TRUE(repository.remove(saved.id()));
    EXPECT_FALSE(repository.getById(saved.id()).has_value());
}

TEST_F(SqliteEventRepositoryTest, ReturnsFalseWhenRemovingMissingEvent) {
    EXPECT_FALSE(repository.remove(999));
}

TEST_F(SqliteEventRepositoryTest, RejectsInvalidIds) {
    EXPECT_THROW((void)repository.getById(0), std::invalid_argument);
    EXPECT_THROW(repository.remove(-1), std::invalid_argument);
}

TEST_F(SqliteEventRepositoryTest, RejectsInvalidDateRange) {
    EXPECT_THROW((void)repository.getBetween("2026-12-07T12:00", "2026-12-07T10:00"),
                 std::invalid_argument);
}

TEST(SqliteDatabase, PersistsEventsAfterReopeningDatabase) {
    const auto databasePath = std::filesystem::temp_directory_path() /
                              "daypick_persistence_test.db";
    std::filesystem::remove(databasePath);

    std::int64_t savedId = 0;
    {
        SqliteDatabase database(databasePath.string());
        SqliteEventRepository repository(database);
        const Event saved = repository.add(
            Event{"Persistent event", "", "2026-12-08T10:00", "2026-12-08T11:00"});
        savedId = saved.id();
    }

    {
        SqliteDatabase database(databasePath.string());
        SqliteEventRepository repository(database);
        const auto restored = repository.getById(savedId);
        ASSERT_TRUE(restored.has_value());
        EXPECT_EQ(restored->title(), "Persistent event");
    }

    std::filesystem::remove(databasePath);
}


TEST_F(SqliteEventRepositoryTest, PersistsDisabledReminders) {
    const Event saved = repository.add(
        Event{"Quiet event", "", "2026-12-09T10:00", "2026-12-09T11:00",
              false, "", "#4F7CAC", false});

    const auto loaded = repository.getById(saved.id());
    ASSERT_TRUE(loaded.has_value());
    EXPECT_FALSE(loaded->remindersEnabled());
}

TEST_F(SqliteEventRepositoryTest, AddsRemindersColumnToAnExistingDatabase) {
    const auto databasePath = std::filesystem::temp_directory_path() /
                              "daypick_legacy_events_migration_test.db";
    std::filesystem::remove(databasePath);

    sqlite3* rawDatabase = nullptr;
    ASSERT_EQ(sqlite3_open(databasePath.string().c_str(), &rawDatabase), SQLITE_OK);
    const char* legacySchema = R"sql(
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
        INSERT INTO events (title, start_datetime, end_datetime)
        VALUES ('Legacy event', '2026-12-10T10:00', '2026-12-10T11:00');
    )sql";
    char* errorMessage = nullptr;
    const int createResult = sqlite3_exec(rawDatabase, legacySchema, nullptr, nullptr, &errorMessage);
    const std::string createError = errorMessage != nullptr ? errorMessage : "";
    sqlite3_free(errorMessage);
    sqlite3_close(rawDatabase);
    ASSERT_EQ(createResult, SQLITE_OK) << createError;

    {
        SqliteDatabase legacyDatabase{databasePath.string()};
        SqliteEventRepository legacyRepository{legacyDatabase};
        const auto legacyEvent = legacyRepository.getById(1);
        ASSERT_TRUE(legacyEvent.has_value());
        EXPECT_EQ(legacyEvent->title(), "Legacy event");
        EXPECT_TRUE(legacyEvent->remindersEnabled());
    }

    std::filesystem::remove(databasePath);
}
