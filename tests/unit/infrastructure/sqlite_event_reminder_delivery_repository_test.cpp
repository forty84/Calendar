#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/sqlite_event_reminder_delivery_repository.h"
#include "daypick/infrastructure/repositories/sqlite_event_repository.h"

#include <gtest/gtest.h>

#include <stdexcept>

using daypick::domain::Event;
using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteEventReminderDeliveryRepository;
using daypick::infrastructure::SqliteEventRepository;

TEST(SqliteEventReminderDeliveryRepository, RecordsAndFindsDelivery) {
    SqliteDatabase database{":memory:"};
    SqliteEventRepository events{database};
    SqliteEventReminderDeliveryRepository deliveries{database};
    const auto event = events.add(Event{"Meeting", "", "2026-12-10T10:00", "2026-12-10T11:00"});

    EXPECT_FALSE(deliveries.wasDelivered(event.id(), event.start(), "day_before"));
    EXPECT_TRUE(deliveries.recordDelivery(event.id(), event.start(), "day_before",
                                          "2026-12-09T10:00"));
    EXPECT_TRUE(deliveries.wasDelivered(event.id(), event.start(), "day_before"));
}

TEST(SqliteEventReminderDeliveryRepository, DoesNotInsertDuplicateDelivery) {
    SqliteDatabase database{":memory:"};
    SqliteEventRepository events{database};
    SqliteEventReminderDeliveryRepository deliveries{database};
    const auto event = events.add(Event{"Meeting", "", "2026-12-10T10:00", "2026-12-10T11:00"});

    EXPECT_TRUE(deliveries.recordDelivery(event.id(), event.start(), "at_start",
                                          "2026-12-10T10:00"));
    EXPECT_FALSE(deliveries.recordDelivery(event.id(), event.start(), "at_start",
                                           "2026-12-10T10:01"));
}

TEST(SqliteEventReminderDeliveryRepository, RejectsInvalidReminderKeys) {
    SqliteDatabase database{":memory:"};
    SqliteEventReminderDeliveryRepository deliveries{database};

    EXPECT_THROW((void)deliveries.wasDelivered(0, "2026-12-10T10:00", "day_before"),
                 std::invalid_argument);
    EXPECT_THROW((void)deliveries.wasDelivered(1, "2026-12-10T10:00", "tomorrow"),
                 std::invalid_argument);
}

TEST(SqliteEventReminderDeliveryRepository, RemovesDeliveryHistoryWhenEventIsDeleted) {
    SqliteDatabase database{":memory:"};
    SqliteEventRepository events{database};
    SqliteEventReminderDeliveryRepository deliveries{database};
    const auto event = events.add(Event{"Meeting", "", "2026-12-10T10:00", "2026-12-10T11:00"});
    ASSERT_TRUE(deliveries.recordDelivery(event.id(), event.start(), "day_before",
                                           "2026-12-09T10:00"));

    ASSERT_TRUE(events.remove(event.id()));
    EXPECT_FALSE(deliveries.wasDelivered(event.id(), event.start(), "day_before"));
}
