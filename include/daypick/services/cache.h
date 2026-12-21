#pragma once

#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace daypick::services {

/**
 * @brief A small thread-safe in-memory cache with a time-to-live per entry.
 *
 * The template lets the same cache store different application data types,
 * such as city search results and weather forecasts.
 */
template <typename T>
class Cache {
public:
    using Clock = std::chrono::steady_clock;

    [[nodiscard]] std::optional<T> get(const std::string& key) const {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto iterator = entries_.find(key);
        if (iterator == entries_.end()) {
            return std::nullopt;
        }

        if (iterator->second.expiresAt <= Clock::now()) {
            entries_.erase(iterator);
            return std::nullopt;
        }
        return iterator->second.value;
    }

    void put(std::string key, T value, Clock::duration ttl) {
        if (ttl <= std::chrono::seconds::zero()) {
            return;
        }

        Entry entry{std::move(value), Clock::now() + ttl};
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.insert_or_assign(std::move(key), std::move(entry));
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.clear();
    }

private:
    struct Entry {
        T value;
        Clock::time_point expiresAt;
    };

    mutable std::mutex mutex_;
    mutable std::unordered_map<std::string, Entry> entries_;
};

} // namespace daypick::services
