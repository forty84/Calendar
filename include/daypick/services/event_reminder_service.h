#pragma once

#include "daypick/infrastructure/notifications/i_event_reminder_notification_provider.h"
#include "daypick/infrastructure/repositories/i_event_reminder_delivery_repository.h"
#include "daypick/infrastructure/repositories/i_event_repository.h"

#include <chrono>
#include <string>
#include <vector>

namespace daypick::services {

struct EventReminderDispatchResult {
    int sentCount{0};
    int failedCount{0};
    std::vector<std::string> errors;
};

/**
 * @brief Calculates and dispatches reminders for events stored in the calendar.
 *
 * Event date-times are local wall-clock values. The caller supplies the current
 * local time from the operating system, so this service does not assume a time
 * zone or make network requests.
 */
class EventReminderService {
public:
    EventReminderService(infrastructure::IEventRepository& eventRepository,
                         infrastructure::IEventReminderDeliveryRepository& deliveryRepository,
                         infrastructure::IEventReminderNotificationProvider& notificationProvider);

    /**
     * @brief Sends reminders that are due at the supplied local time.
     *
     * The scheduler uses a short grace period so that a reminder is not shown
     * hours late after a computer wakes from sleep. Successful deliveries are
     * persisted before the next polling cycle, preventing duplicates on restart.
     */
    [[nodiscard]] EventReminderDispatchResult processDueReminders(
        std::chrono::local_time<std::chrono::minutes> now) const;

private:
    infrastructure::IEventRepository& eventRepository_;
    infrastructure::IEventReminderDeliveryRepository& deliveryRepository_;
    infrastructure::IEventReminderNotificationProvider& notificationProvider_;
};

} // namespace daypick::services
