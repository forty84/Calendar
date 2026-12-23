#include "daypick/domain/horoscope.h"
#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/horoscope/i_horoscope_provider.h"
#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"
#include "daypick/infrastructure/repositories/sqlite_horoscope_usage_repository.h"
#include "daypick/services/horoscope_service.h"

#include <gtest/gtest.h>

#include <string>

class CountingHoroscopeProvider final : public daypick::infrastructure::IHoroscopeProvider {
public:
    daypick::domain::Horoscope getDailyHoroscope(
        const std::string& sign, const std::string& date,
        const std::string& language) override {
        ++calls;
        daypick::domain::Horoscope result;
        result.signId = sign;
        result.date = date;
        result.text = "Test horoscope";
        result.language = language;
        return result;
    }

    int calls{0};
};

TEST(HoroscopeUsageLimitTest, CachedHoroscopeDoesNotReserveAnotherRequest) {
    daypick::infrastructure::SqliteDatabase database(":memory:");
    daypick::infrastructure::SqliteHoroscopeUsageRepository usageRepository(database);
    CountingHoroscopeProvider provider;
    const std::string date = daypick::services::HoroscopeService::currentDate();
    const std::string month = date.substr(0, 7);
    usageRepository.ensureMonth(month, 2);

    daypick::services::HoroscopeService service(provider, &usageRepository);
    static_cast<void>(service.getHoroscope("aquarius", date));
    static_cast<void>(service.getHoroscope("aquarius", date));

    EXPECT_EQ(provider.calls, 1);
    EXPECT_EQ(usageRepository.getRequestCount(month), 3);
}

TEST(HoroscopeUsageLimitTest, DoesNotCallProviderWhenMonthlyLimitIsReached) {
    daypick::infrastructure::SqliteDatabase database(":memory:");
    daypick::infrastructure::SqliteHoroscopeUsageRepository usageRepository(database);
    CountingHoroscopeProvider provider;
    const std::string date = daypick::services::HoroscopeService::currentDate();
    const std::string month = date.substr(0, 7);
    usageRepository.ensureMonth(month, 50);

    daypick::services::HoroscopeService service(provider, &usageRepository);
    EXPECT_THROW(static_cast<void>(service.getHoroscope("aquarius", date)),
                 daypick::services::HoroscopeQuotaExceededError);

    EXPECT_EQ(provider.calls, 0);
    EXPECT_EQ(usageRepository.getRequestCount(month), 50);
}


class FailingHoroscopeProvider final : public daypick::infrastructure::IHoroscopeProvider {
public:
    daypick::domain::Horoscope getDailyHoroscope(
        const std::string&, const std::string&, const std::string&) override {
        ++calls;
        throw daypick::infrastructure::HoroscopeProviderError("Simulated provider timeout");
    }

    int calls{0};
};

TEST(HoroscopeUsageLimitTest, FailedProviderAttemptStillConsumesOneUsage) {
    daypick::infrastructure::SqliteDatabase database(":memory:");
    daypick::infrastructure::SqliteHoroscopeUsageRepository usageRepository(database);
    FailingHoroscopeProvider provider;
    const std::string date = daypick::services::HoroscopeService::currentDate();
    const std::string month = date.substr(0, 7);
    usageRepository.ensureMonth(month, 5);

    daypick::services::HoroscopeService service(provider, &usageRepository);
    EXPECT_THROW(static_cast<void>(service.getHoroscope("aquarius", date)),
                 daypick::infrastructure::HoroscopeProviderError);

    EXPECT_EQ(provider.calls, 1);
    EXPECT_EQ(usageRepository.getRequestCount(month), 6);
}
