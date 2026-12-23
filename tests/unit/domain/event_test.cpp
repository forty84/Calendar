#include "daypick/domain/event.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <string>

using daypick::domain::Event;

TEST(EventValidation, AcceptsValidEvent) {
    const Event event{"Project meeting", "Discuss milestones", "2026-11-30T10:00",
                      "2026-11-30T11:00", false, "Room 12", "#4F7CAC"};

    EXPECT_TRUE(event.isValid());
}

TEST(EventValidation, RejectsEmptyTitle) {
    const Event event{"   ", "", "2026-11-30T10:00", "2026-11-30T11:00"};
    std::string error;

    EXPECT_FALSE(event.isValid(&error));
    EXPECT_EQ(error, "Event title must not be empty");
}

TEST(EventValidation, RejectsInvalidCalendarDate) {
    const Event event{"Meeting", "", "2026-02-30T10:00", "2026-02-30T11:00"};

    EXPECT_FALSE(event.isValid());
}

TEST(EventValidation, RejectsEndNotLaterThanStart) {
    const Event event{"Meeting", "", "2026-11-30T11:00", "2026-11-30T10:00"};

    EXPECT_FALSE(event.isValid());
}

TEST(EventValidation, RejectsInvalidColor) {
    const Event event{"Meeting", "", "2026-11-30T10:00", "2026-11-30T11:00",
                      false, "", "blue"};

    EXPECT_FALSE(event.isValid());
}

TEST(EventIdentity, AssignsOnlyPositiveIds) {
    Event event{"Meeting", "", "2026-11-30T10:00", "2026-11-30T11:00"};
    event.assignId(42);

    EXPECT_EQ(event.id(), 42);
}

TEST(EventIdentity, DoesNotAllowChangingAnAssignedId) {
    Event event{"Meeting", "", "2026-11-30T10:00", "2026-11-30T11:00"};
    event.assignId(15);

    EXPECT_THROW(event.assignId(16), std::logic_error);
    EXPECT_EQ(event.id(), 15);
}

TEST(EventIdentity, RejectsNonPositiveIds) {
    Event event{"Meeting", "", "2026-11-30T10:00", "2026-11-30T11:00"};

    EXPECT_THROW(event.assignId(0), std::invalid_argument);
    EXPECT_THROW(event.assignId(-1), std::invalid_argument);
}


TEST(EventReminders, AreEnabledByDefault) {
    const Event event{"Meeting", "", "2026-11-30T10:00", "2026-11-30T11:00"};
    EXPECT_TRUE(event.remindersEnabled());
}

TEST(EventReminders, CanBeDisabled) {
    const Event event{"Meeting", "", "2026-11-30T10:00", "2026-11-30T11:00",
                      false, "", "#4F7CAC", false};
    EXPECT_FALSE(event.remindersEnabled());
}
