#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/notifications/i_event_reminder_notification_provider.h"
#include "daypick/infrastructure/repositories/sqlite_event_reminder_delivery_repository.h"
#include "daypick/infrastructure/repositories/sqlite_event_repository.h"
#include "daypick/services/event_reminder_service.h"

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <vector>

using daypick::domain::Event;
using daypick::infrastructure::EventReminderNotification;
using daypick::infrastructure::IEventReminderNotificationProvider;
using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteEventReminderDeliveryRepository;
using daypick::infrastructure::SqliteEventRepository;
using daypick::services::EventReminderService;

namespace {

std::chrono::local_time<std::chrono::minutes> localTime(
    int yearValue, unsigned monthValue, unsigned dayValue, int hourValue, int minuteValue = 0) {
    using namespace std::chrono;
    return local_days{year{yearValue} / month{monthValue} / day{dayValue}} +
           hours{hourValue} + minutes{minuteValue};
}

class FakeReminderNotificationProvider final : public IEventReminderNotificationProvider {
public:
    bool show(const EventReminderNotification& notification, std::string* error) override {
        if (shouldFail) {
            if (error != nullptr) {
                *error = "Fake notification failure";
            }
            return false;
        }
        notifications.push_back(notification);
        return true;
    }

    bool shouldFail{false};
    std::vector<EventReminderNotification> notifications;
};

class EventReminderServiceTest : public ::testing::Test {
protected:
    SqliteDatabase database{":memory:"};
    SqliteEventRepository events{database};
    SqliteEventReminderDeliveryRepository deliveries{database};
    FakeReminderNotificationProvider provider;
    EventReminderService service{events, deliveries, provider};
};

} // namespace

TEST_F(EventReminderServiceTest, SendsDayBeforeReminderAtTwentyFourHours) {
    const auto event = events.add(Event{"Dentist", "", "2026-12-10T14:30", "2026-12-10T15:00"});

    const auto result = service.processDueReminders(localTime(2026, 12, 9, 14, 30));

    EXPECT_EQ(result.sentCount, 1);
    ASSERT_EQ(provider.notifications.size(), 1U);
    EXPECT_EQ(provider.notifications[0].eventId, event.id());
    EXPECT_EQ(provider.notifications[0].reminderType, "day_before");
}

TEST_F(EventReminderServiceTest, SendsOneHourReminder) {
    events.add(Event{"Meeting", "", "2026-12-10T14:30", "2026-12-10T15:30"});

    const auto result = service.processDueReminders(localTime(2026, 12, 10, 13, 30));

    EXPECT_EQ(result.sentCount, 1);
    ASSERT_EQ(provider.notifications.size(), 1U);
    EXPECT_EQ(provider.notifications[0].reminderType, "hour_before");
}

TEST_F(EventReminderServiceTest, SendsReminderAtEventStart) {
    events.add(Event{"Call", "", "2026-12-10T14:30", "2026-12-10T15:00"});

    const auto result = service.processDueReminders(localTime(2026, 12, 10, 14, 30));

    EXPECT_EQ(result.sentCount, 1);
    ASSERT_EQ(provider.notifications.size(), 1U);
    EXPECT_EQ(provider.notifications[0].reminderType, "at_start");
}

TEST_F(EventReminderServiceTest, UsesNineAmForAllDayEvents) {
    events.add(Event{"Holiday", "", "2026-12-10T00:00", "2026-12-11T00:00", true});

    const auto dayBefore = service.processDueReminders(localTime(2026, 12, 9, 9, 0));
    ASSERT_EQ(dayBefore.sentCount, 1);
    ASSERT_EQ(provider.notifications.size(), 1U);
    EXPECT_EQ(provider.notifications[0].reminderType, "day_before");

    const auto atStart = service.processDueReminders(localTime(2026, 12, 10, 9, 0));
    EXPECT_EQ(atStart.sentCount, 1);
    ASSERT_EQ(provider.notifications.size(), 2U);
    EXPECT_EQ(provider.notifications[1].reminderType, "at_start");
}

TEST_F(EventReminderServiceTest, DoesNotSendRemindersForDisabledEvents) {
    events.add(Event{"Quiet", "", "2026-12-10T10:00", "2026-12-10T11:00",
                     false, "", "#4F7CAC", false});

    const auto result = service.processDueReminders(localTime(2026, 12, 10, 9, 0));

    EXPECT_EQ(result.sentCount, 0);
    EXPECT_TRUE(provider.notifications.empty());
}

TEST_F(EventReminderServiceTest, DoesNotRepeatReminderAfterWorkerRestarts) {
    events.add(Event{"Meeting", "", "2026-12-10T10:00", "2026-12-10T11:00"});

    const auto first = service.processDueReminders(localTime(2026, 12, 10, 9, 0));
    const auto second = service.processDueReminders(localTime(2026, 12, 10, 9, 1));

    EXPECT_EQ(first.sentCount, 1);
    EXPECT_EQ(second.sentCount, 0);
    EXPECT_EQ(provider.notifications.size(), 1U);
}

TEST_F(EventReminderServiceTest, SkipsReminderThatWasMissedByMoreThanGracePeriod) {
    events.add(Event{"Meeting", "", "2026-12-10T10:00", "2026-12-10T11:00"});

    const auto result = service.processDueReminders(localTime(2026, 12, 10, 10, 16));

    EXPECT_EQ(result.sentCount, 0);
    EXPECT_TRUE(provider.notifications.empty());
}

TEST_F(EventReminderServiceTest, RetriesReminderWhenNotificationProviderFails) {
    events.add(Event{"Meeting", "", "2026-12-10T10:00", "2026-12-10T11:00"});
    provider.shouldFail = true;

    const auto failed = service.processDueReminders(localTime(2026, 12, 10, 9, 0));
    EXPECT_EQ(failed.failedCount, 1);
    EXPECT_EQ(failed.sentCount, 0);
    EXPECT_FALSE(deliveries.wasDelivered(1, "2026-12-10T10:00", "hour_before"));

    provider.shouldFail = false;
    const auto retried = service.processDueReminders(localTime(2026, 12, 10, 9, 1));
    EXPECT_EQ(retried.sentCount, 1);
    EXPECT_EQ(provider.notifications.size(), 1U);
}
