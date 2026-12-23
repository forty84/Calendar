#include "daypick/services/event_reminder_service.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace daypick::services {
namespace {

using LocalTime = std::chrono::local_time<std::chrono::minutes>;
using namespace std::chrono;

enum class ReminderType {
    dayBefore,
    hourBefore,
    atStart
};

struct ReminderCandidate {
    ReminderType type;
    LocalTime scheduledAt;
    minutes allowedLateness;
};

bool parseNumber(std::string_view value, std::size_t position, int length, int& result) {
    result = 0;
    if (position + static_cast<std::size_t>(length) > value.size()) {
        return false;
    }
    for (int offset = 0; offset < length; ++offset) {
        const char character = value[position + static_cast<std::size_t>(offset)];
        if (character < '0' || character > '9') {
            return false;
        }
        result = result * 10 + (character - '0');
    }
    return true;
}

std::optional<LocalTime> parseLocalDateTime(std::string_view value) {
    if (value.size() != 16 || value[4] != '-' || value[7] != '-' ||
        value[10] != 'T' || value[13] != ':') {
        return std::nullopt;
    }

    int yearValue = 0;
    int monthValue = 0;
    int dayValue = 0;
    int hourValue = 0;
    int minuteValue = 0;
    if (!parseNumber(value, 0, 4, yearValue) ||
        !parseNumber(value, 5, 2, monthValue) ||
        !parseNumber(value, 8, 2, dayValue) ||
        !parseNumber(value, 11, 2, hourValue) ||
        !parseNumber(value, 14, 2, minuteValue)) {
        return std::nullopt;
    }

    const year_month_day date{year{yearValue}, month{static_cast<unsigned>(monthValue)},
                              day{static_cast<unsigned>(dayValue)}};
    if (!date.ok() || hourValue > 23 || minuteValue > 59) {
        return std::nullopt;
    }

    return local_days{date} + hours{hourValue} + minutes{minuteValue};
}

std::string formatLocalDateTime(LocalTime value) {
    const local_days day = floor<days>(value);
    const sys_days calendarDay{day.time_since_epoch()};
    const year_month_day date{calendarDay};
    const hh_mm_ss time{value - day};

    std::ostringstream output;
    output << std::setfill('0') << std::setw(4) << static_cast<int>(date.year()) << '-'
           << std::setw(2) << static_cast<unsigned>(date.month()) << '-'
           << std::setw(2) << static_cast<unsigned>(date.day()) << 'T'
           << std::setw(2) << time.hours().count() << ':'
           << std::setw(2) << time.minutes().count();
    return output.str();
}

const char* reminderTypeName(ReminderType type) {
    switch (type) {
    case ReminderType::dayBefore:
        return "day_before";
    case ReminderType::hourBefore:
        return "hour_before";
    case ReminderType::atStart:
        return "at_start";
    }
    return "at_start";
}

std::string reminderMessage(const domain::Event& event, ReminderType type) {
    std::string message;
    if (event.allDay()) {
        if (type == ReminderType::dayBefore) {
            message = "Завтра событие на весь день: " + event.title();
        } else {
            message = "Сегодня событие на весь день: " + event.title();
        }
    } else if (type == ReminderType::dayBefore) {
        message = "Напоминание о предстоящем событии: " + event.title();
    } else if (type == ReminderType::hourBefore) {
        message = "Скоро начнётся: " + event.title();
    } else {
        message = "Событие начинается сейчас: " + event.title();
    }

    if (!event.location().empty()) {
        message += "\nМесто: " + event.location();
    }
    return message;
}

std::vector<ReminderCandidate> candidatesFor(const domain::Event& event) {
    const auto parsedStart = parseLocalDateTime(event.start());
    if (!parsedStart.has_value()) {
        return {};
    }

    LocalTime start = *parsedStart;
    if (event.allDay()) {
        // All-day events are represented with a date and time in the existing
        // Event model. Use 09:00 as the user-facing reminder time instead of
        // sending an alert at midnight.
        start = floor<days>(start) + hours{9};
    }

    std::vector<ReminderCandidate> candidates;
    candidates.push_back({ReminderType::dayBefore, start - days{1}, hours{8}});
    if (!event.allDay()) {
        candidates.push_back({ReminderType::hourBefore, start - hours{1}, minutes{30}});
    }
    candidates.push_back({ReminderType::atStart, start, minutes{15}});
    return candidates;
}

bool isDue(LocalTime now, const ReminderCandidate& candidate) {
    return now >= candidate.scheduledAt &&
           now - candidate.scheduledAt <= candidate.allowedLateness;
}

} // namespace

EventReminderService::EventReminderService(
    infrastructure::IEventRepository& eventRepository,
    infrastructure::IEventReminderDeliveryRepository& deliveryRepository,
    infrastructure::IEventReminderNotificationProvider& notificationProvider)
    : eventRepository_(eventRepository),
      deliveryRepository_(deliveryRepository),
      notificationProvider_(notificationProvider) {}

EventReminderDispatchResult EventReminderService::processDueReminders(LocalTime now) const {
    EventReminderDispatchResult result;

    for (const auto& event : eventRepository_.getAll()) {
        if (!event.remindersEnabled()) {
            continue;
        }

        for (const auto& candidate : candidatesFor(event)) {
            if (!isDue(now, candidate)) {
                continue;
            }

            const std::string reminderType = reminderTypeName(candidate.type);
            try {
                if (deliveryRepository_.wasDelivered(event.id(), event.start(), reminderType)) {
                    continue;
                }

                infrastructure::EventReminderNotification notification{
                    event.id(),
                    event.start(),
                    reminderType,
                    "Напоминание DayPick",
                    reminderMessage(event, candidate.type)
                };

                std::string error;
                if (!notificationProvider_.show(notification, &error)) {
                    ++result.failedCount;
                    result.errors.push_back(
                        error.empty() ? "Windows did not accept the event reminder" : error);
                    continue;
                }

                if (deliveryRepository_.recordDelivery(
                        event.id(), event.start(), reminderType, formatLocalDateTime(now))) {
                    ++result.sentCount;
                }
            } catch (const std::exception& error) {
                ++result.failedCount;
                result.errors.push_back(error.what());
            }
        }
    }

    return result;
}

} // namespace daypick::services
