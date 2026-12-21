#pragma once

#include "daypick/domain/event.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace daypick::infrastructure {

/**
 * @brief Defines storage operations for calendar events.
 *
 * Services depend on this interface rather than on a specific database.
 */
class IEventRepository {
public:
    virtual ~IEventRepository() = default;

    /** @brief Stores a new event and returns a copy with its generated ID. */
    virtual domain::Event add(const domain::Event& event) = 0;

    /** @brief Finds one event by ID, or returns std::nullopt. */
    [[nodiscard]] virtual std::optional<domain::Event> getById(std::int64_t id) const = 0;

    /** @brief Returns all events ordered by start date and ID. */
    [[nodiscard]] virtual std::vector<domain::Event> getAll() const = 0;

    /**
     * @brief Returns events overlapping the half-open interval [start, end).
     *
     * An event is included when event.start < end and event.end > start.
     */
    [[nodiscard]] virtual std::vector<domain::Event> getBetween(
        const std::string& start, const std::string& end) const = 0;

    /** @brief Replaces an existing event. Returns false when its ID is absent. */
    virtual bool update(const domain::Event& event) = 0;

    /** @brief Deletes an event. Returns false when its ID is absent. */
    virtual bool remove(std::int64_t id) = 0;
};

} // namespace daypick::infrastructure
