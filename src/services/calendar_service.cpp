#include "daypick/services/calendar_service.h"

#include <stdexcept>
#include <string>

namespace daypick::services {
namespace {

void validateEvent(const domain::Event& event) {
    std::string error;
    if (!event.isValid(&error)) {
        throw std::invalid_argument(error);
    }
}

void validateId(std::int64_t id) {
    if (id <= 0) {
        throw std::invalid_argument("Event ID must be a positive integer");
    }
}

} // namespace

CalendarService::CalendarService(infrastructure::IEventRepository& repository)
    : repository_(repository) {}

domain::Event CalendarService::createEvent(const domain::Event& event) {
    validateEvent(event);
    return repository_.add(event);
}

std::optional<domain::Event> CalendarService::getEvent(std::int64_t id) const {
    validateId(id);
    return repository_.getById(id);
}

std::vector<domain::Event> CalendarService::getAllEvents() const {
    return repository_.getAll();
}

std::vector<domain::Event> CalendarService::getEventsBetween(
    const std::string& start, const std::string& end) const {
    return repository_.getBetween(start, end);
}

bool CalendarService::updateEvent(std::int64_t id, const domain::Event& event) {
    validateId(id);
    validateEvent(event);

    domain::Event updatedEvent{
        event.title(), event.description(), event.start(), event.end(),
        event.allDay(), event.location(), event.color(), event.remindersEnabled()
    };
    updatedEvent.assignId(id);

    return repository_.update(updatedEvent);
}

bool CalendarService::deleteEvent(std::int64_t id) {
    validateId(id);
    return repository_.remove(id);
}

} // namespace daypick::services
