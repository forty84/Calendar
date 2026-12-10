#pragma once

#include "daypick/infrastructure/repositories/i_event_repository.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace daypick::services {

/**
 * @brief Coordinates validation and repository operations for the calendar.
 */
class CalendarService {
public:
    explicit CalendarService(infrastructure::IEventRepository& repository);

    /** @brief Validates and stores a new event. */
    [[nodiscard]] domain::Event createEvent(const domain::Event& event);

    /** @brief Returns an event by ID, or std::nullopt when it does not exist. */
    [[nodiscard]] std::optional<domain::Event> getEvent(std::int64_t id) const;

    /** @brief Returns all saved events. */
    [[nodiscard]] std::vector<domain::Event> getAllEvents() const;

    /** @brief Returns events overlapping [start, end). */
    [[nodiscard]] std::vector<domain::Event> getEventsBetween(
        const std::string& start, const std::string& end) const;

    /**
     * @brief Replaces an event's data while keeping the ID from the request path.
     * @throws std::invalid_argument when the ID or event data is invalid.
     */
    [[nodiscard]] bool updateEvent(std::int64_t id, const domain::Event& event);

    /** @brief Deletes an event by ID. */
    [[nodiscard]] bool deleteEvent(std::int64_t id);

private:
    infrastructure::IEventRepository& repository_;
};

} // namespace daypick::services
