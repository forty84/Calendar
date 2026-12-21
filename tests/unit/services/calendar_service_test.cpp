#include "daypick/services/calendar_service.h"
#include "daypick/infrastructure/repositories/sqlite_event_repository.h"

#include <gtest/gtest.h>

#include <stdexcept>

using daypick::domain::Event;
using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteEventRepository;
using daypick::services::CalendarService;

class CalendarServiceTest : public ::testing::Test {
protected:
    SqliteDatabase database{":memory:"};
    SqliteEventRepository repository{database};
    CalendarService service{repository};
};

TEST_F(CalendarServiceTest, CreatesAndRetrievesEvent) {
    const Event created = service.createEvent(
        Event{"Birthday", "Dinner with friends", "2026-12-08T18:00", "2026-12-08T21:00"});

    ASSERT_GT(created.id(), 0);
    const auto found = service.getEvent(created.id());
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->title(), "Birthday");
}

TEST_F(CalendarServiceTest, DoesNotCreateInvalidEvent) {
    const Event invalid{"  ", "", "2026-12-08T18:00", "2026-12-08T21:00"};

    EXPECT_THROW((void)service.createEvent(invalid), std::invalid_argument);
    EXPECT_TRUE(service.getAllEvents().empty());
}

TEST_F(CalendarServiceTest, UpdatesEventUsingIdFromRequest) {
    const Event created = service.createEvent(
        Event{"Original", "", "2026-12-09T10:00", "2026-12-09T11:00"});
    const Event replacement{"Updated", "Changed details", "2026-12-09T12:00",
                            "2026-12-09T13:00", true, "Home", "#FFAA00"};

    EXPECT_TRUE(service.updateEvent(created.id(), replacement));

    const auto found = service.getEvent(created.id());
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->id(), created.id());
    EXPECT_EQ(found->title(), "Updated");
    EXPECT_TRUE(found->allDay());
    EXPECT_EQ(found->color(), "#FFAA00");
}

TEST_F(CalendarServiceTest, ReturnsFalseWhenUpdatingUnknownEvent) {
    const Event replacement{"Unknown", "", "2026-12-09T12:00", "2026-12-09T13:00"};

    EXPECT_FALSE(service.updateEvent(999, replacement));
}

TEST_F(CalendarServiceTest, DeletesEvent) {
    const Event created = service.createEvent(
        Event{"Temporary", "", "2026-12-10T10:00", "2026-12-10T11:00"});

    EXPECT_TRUE(service.deleteEvent(created.id()));
    EXPECT_FALSE(service.getEvent(created.id()).has_value());
}

TEST_F(CalendarServiceTest, RejectsInvalidId) {
    EXPECT_THROW((void)service.getEvent(0), std::invalid_argument);
    EXPECT_THROW((void)service.deleteEvent(-2), std::invalid_argument);
}


TEST_F(CalendarServiceTest, UpdateCanDisableEventReminders) {
    const Event created = service.createEvent(
        Event{"Original", "", "2026-12-12T10:00", "2026-12-12T11:00"});
    const Event replacement{"Updated", "", "2026-12-12T12:00", "2026-12-12T13:00",
                            false, "", "#4F7CAC", false};

    ASSERT_TRUE(service.updateEvent(created.id(), replacement));
    const auto updated = service.getEvent(created.id());
    ASSERT_TRUE(updated.has_value());
    EXPECT_FALSE(updated->remindersEnabled());
}
