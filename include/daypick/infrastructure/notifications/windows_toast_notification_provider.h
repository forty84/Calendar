#pragma once

#include "daypick/infrastructure/notifications/i_event_reminder_notification_provider.h"

#include <filesystem>
#include <string>

namespace daypick::infrastructure {

/**
 * @brief Displays native Windows desktop toast notifications.
 */
class WindowsToastNotificationProvider final : public IEventReminderNotificationProvider {
public:
    bool show(const EventReminderNotification& notification,
              std::string* error = nullptr) override;
};

/**
 * @brief Creates the Start Menu shortcut required by classic Win32 toast notifications.
 *
 * The shortcut receives the same AppUserModelID used by WindowsToastNotificationProvider.
 */
[[nodiscard]] bool installDayPickNotificationShortcut(
    const std::filesystem::path& databasePath,
    std::string* error = nullptr);

} // namespace daypick::infrastructure
