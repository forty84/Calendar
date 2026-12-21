#include "daypick/services/cache.h"

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <thread>
#include <thread>

using daypick::services::Cache;

TEST(Cache, ReturnsPreviouslyStoredValue) {
    Cache<std::string> cache;
    cache.put("city", "London", std::chrono::seconds(10));

    const auto value = cache.get("city");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, "London");
}

TEST(Cache, ReturnsNoValueForUnknownKey) {
    Cache<int> cache;
    EXPECT_FALSE(cache.get("missing").has_value());
}

TEST(Cache, ExpiredEntryIsNotReturned) {
    Cache<int> cache;
    cache.put("short-lived", 42, std::chrono::milliseconds(2));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    EXPECT_FALSE(cache.get("short-lived").has_value());
}

TEST(Cache, ReplacesExistingValue) {
    Cache<int> cache;
    cache.put("count", 1, std::chrono::seconds(10));
    cache.put("count", 2, std::chrono::seconds(10));

    ASSERT_TRUE(cache.get("count").has_value());
    EXPECT_EQ(*cache.get("count"), 2);
}

TEST(Cache, ClearRemovesAllEntries) {
    Cache<int> cache;
    cache.put("first", 1, std::chrono::seconds(10));
    cache.put("second", 2, std::chrono::seconds(10));
    cache.clear();

    EXPECT_FALSE(cache.get("first").has_value());
    EXPECT_FALSE(cache.get("second").has_value());
}
