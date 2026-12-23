#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/sqlite_horoscope_usage_repository.h"

#include <gtest/gtest.h>

#include <filesystem>

using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteHoroscopeUsageRepository;

TEST(SqliteHoroscopeUsageRepositoryTest, PreservesInitialUsageAndEnforcesMonthlyLimit) {
    SqliteDatabase database(":memory:");
    SqliteHoroscopeUsageRepository repository(database);

    repository.ensureMonth("2026-11", 2);
    EXPECT_EQ(repository.getRequestCount("2026-11"), 2);

    repository.ensureMonth("2026-11", 0);
    EXPECT_EQ(repository.getRequestCount("2026-11"), 2);

    for (int request = 0; request < 48; ++request) {
        EXPECT_TRUE(repository.tryReserveRequest("2026-11", 50));
    }

    EXPECT_EQ(repository.getRequestCount("2026-11"), 50);
    EXPECT_FALSE(repository.tryReserveRequest("2026-11", 50));
    EXPECT_EQ(repository.getRequestCount("2026-11"), 50);
}

TEST(SqliteHoroscopeUsageRepositoryTest, KeepsCountersSeparateForDifferentMonths) {
    SqliteDatabase database(":memory:");
    SqliteHoroscopeUsageRepository repository(database);

    repository.ensureMonth("2026-11", 2);
    repository.ensureMonth("2026-12", 0);

    EXPECT_TRUE(repository.tryReserveRequest("2026-12", 50));
    EXPECT_EQ(repository.getRequestCount("2026-11"), 2);
    EXPECT_EQ(repository.getRequestCount("2026-12"), 1);
}

TEST(SqliteHoroscopeUsageRepositoryTest, RejectsInvalidMonthAndInitialUsage) {
    SqliteDatabase database(":memory:");
    SqliteHoroscopeUsageRepository repository(database);

    EXPECT_THROW(repository.ensureMonth("2026-13", 0), std::invalid_argument);
    EXPECT_THROW(repository.ensureMonth("2026-11", 51), std::invalid_argument);
}


TEST(SqliteHoroscopeUsageRepositoryTest, PersistsCounterAfterReopeningDatabase) {
    const auto databasePath = std::filesystem::temp_directory_path() /
                              "daypick_horoscope_usage_persistence_test.db";
    std::filesystem::remove(databasePath);

    {
        SqliteDatabase database(databasePath.string());
        SqliteHoroscopeUsageRepository repository(database);
        repository.ensureMonth("2026-12", 5);
        ASSERT_TRUE(repository.tryReserveRequest("2026-12", 50));
        EXPECT_EQ(repository.getRequestCount("2026-12"), 6);
    }

    {
        SqliteDatabase database(databasePath.string());
        SqliteHoroscopeUsageRepository repository(database);
        repository.ensureMonth("2026-12", 0);
        EXPECT_EQ(repository.getRequestCount("2026-12"), 6);
        EXPECT_TRUE(repository.tryReserveRequest("2026-12", 50));
        EXPECT_EQ(repository.getRequestCount("2026-12"), 7);
    }

    std::filesystem::remove(databasePath);
}
