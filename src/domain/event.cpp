#include "daypick/domain/event.h"

#include <chrono>
#include <cctype>
#include <stdexcept>
#include <optional>
#include <string_view>
#include <utility>

namespace daypick::domain {
namespace {

std::string trim(std::string_view value) {
    std::size_t first = 0;
    while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first]))) {
        ++first;
    }

    std::size_t last = value.size();
    while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1]))) {
        --last;
    }

    return std::string(value.substr(first, last - first));
}

bool isDigitAt(std::string_view value, std::size_t position) {
    return position < value.size() &&
           std::isdigit(static_cast<unsigned char>(value[position])) != 0;
}

bool parseNumber(std::string_view value, std::size_t position, int length, int& result) {
    result = 0;
    for (int offset = 0; offset < length; ++offset) {
        const std::size_t index = position + static_cast<std::size_t>(offset);
        if (!isDigitAt(value, index)) {
            return false;
        }
        result = result * 10 + (value[index] - '0');
    }
    return true;
}

std::optional<std::chrono::local_time<std::chrono::minutes>> parseLocalDateTime(
    std::string_view value) {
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

    using namespace std::chrono;
    const year_month_day date{year{yearValue}, month{static_cast<unsigned>(monthValue)},
                              day{static_cast<unsigned>(dayValue)}};

    if (!date.ok() || hourValue > 23 || minuteValue > 59) {
        return std::nullopt;
    }

    return local_days{date} + hours{hourValue} + minutes{minuteValue};
}

bool isHexColor(std::string_view value) {
    if (value.size() != 7 || value.front() != '#') {
        return false;
    }

    for (std::size_t index = 1; index < value.size(); ++index) {
        const unsigned char character = static_cast<unsigned char>(value[index]);
        if (!std::isxdigit(character)) {
            return false;
        }
    }
    return true;
}

} // namespace

Event::Event(std::string title,
             std::string description,
             std::string start,
             std::string end,
             bool allDay,
             std::string location,
             std::string color,
             bool remindersEnabled)
    : title_(std::move(title)),
      description_(std::move(description)),
      start_(std::move(start)),
      end_(std::move(end)),
      allDay_(allDay),
      location_(std::move(location)),
      color_(std::move(color)),
      remindersEnabled_(remindersEnabled) {}

std::int64_t Event::id() const noexcept { return id_; }
const std::string& Event::title() const noexcept { return title_; }
const std::string& Event::description() const noexcept { return description_; }
const std::string& Event::start() const noexcept { return start_; }
const std::string& Event::end() const noexcept { return end_; }
bool Event::allDay() const noexcept { return allDay_; }
const std::string& Event::location() const noexcept { return location_; }
const std::string& Event::color() const noexcept { return color_; }
bool Event::remindersEnabled() const noexcept { return remindersEnabled_; }

void Event::assignId(std::int64_t id) {
    if (id <= 0) {
        throw std::invalid_argument("Event ID must be a positive integer");
    }
    if (id_ != 0) {
        throw std::logic_error("Event ID has already been assigned");
    }
    id_ = id;
}

bool Event::isValid(std::string* error) const {
    const auto setError = [error](const char* message) {
        if (error != nullptr) {
            *error = message;
        }
    };

    if (trim(title_).empty()) {
        setError("Event title must not be empty");
        return false;
    }

    if (title_.size() > 120) {
        setError("Event title must not exceed 120 characters");
        return false;
    }

    if (description_.size() > 2000) {
        setError("Event description must not exceed 2000 characters");
        return false;
    }

    const auto parsedStart = parseLocalDateTime(start_);
    const auto parsedEnd = parseLocalDateTime(end_);

    if (!parsedStart.has_value() || !parsedEnd.has_value()) {
        setError("Event date-time must use YYYY-MM-DDTHH:MM and contain a valid date");
        return false;
    }

    if (*parsedEnd <= *parsedStart) {
        setError("Event end must be later than event start");
        return false;
    }

    if (location_.size() > 160) {
        setError("Event location must not exceed 160 characters");
        return false;
    }

    if (!isHexColor(color_)) {
        setError("Event color must use #RRGGBB format");
        return false;
    }

    if (error != nullptr) {
        error->clear();
    }
    return true;
}

} // namespace daypick::domain
