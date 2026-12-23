#pragma once

#include <cstdint>
#include <string>

namespace daypick::infrastructure {

/**
 * @brief Text and identity for one event reminder shown by the operating system.
 */
struct EventReminderNotification {
    std::int64_t eventId{0};
    std::string eventStart;
    std::string reminderType;
    std::string title;
    std::string message;
};

/**
 * @brief Platform boundary for displaying an event reminder.
 */
class IEventReminderNotificationProvider {
public:
    virtual ~IEventReminderNotificationProvider() = default;

    /**
     * @brief Displays one notification.
     * @param notification Notification content.
     * @param error Optional human-readable error details.
     * @return true when the operating system accepted the notification.
     */
    virtual bool show(const EventReminderNotification& notification,
                      std::string* error = nullptr) = 0;
};

} // namespace daypick::infrastructure
