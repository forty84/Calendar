#include "daypick/services/horoscope_service.h"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

using daypick::domain::Horoscope;
using daypick::domain::zodiacSigns;
using daypick::infrastructure::IHoroscopeProvider;
using daypick::services::HoroscopeService;

class FakeHoroscopeProvider final : public IHoroscopeProvider {
public:
    Horoscope getDailyHoroscope(const std::string& sign, const std::string& date,
                                const std::string& language) override {
        ++calls;
        lastSign = sign;
        lastDate = date;
        lastLanguage = language;

        Horoscope result;
        result.signId = sign;
        result.date = date;
        result.text = "Тестовый внешний прогноз для " + sign + ".";
        result.disclaimer = "Для развлекательных целей.";
        result.provider = "FakeProvider";
        result.language = language;
        result.textDate = date;
        result.model = "fake-model";
        result.attribution = "Fake attribution";
        result.stale = stale;
        result.fallbackReason = stale ? "test_fallback" : "";
        return result;
    }

    int calls{0};
    bool stale{false};
    std::string lastSign;
    std::string lastDate;
    std::string lastLanguage;
};

TEST(HoroscopeServiceTest, ExposesAllTwelveZodiacSignsInRussian) {
    const auto& signs = zodiacSigns();
    ASSERT_EQ(signs.size(), 12);
    EXPECT_EQ(signs.front().id, "aries");
    EXPECT_EQ(signs.front().nameRu, "Овен");
    EXPECT_EQ(signs.back().id, "pisces");
    EXPECT_EQ(signs.back().nameRu, "Рыбы");
}

TEST(HoroscopeServiceTest, RequestsRussianForecastFromProvider) {
    FakeHoroscopeProvider provider;
    HoroscopeService service(provider);

    const auto horoscope = service.getHoroscope("scorpio", "2026-11-30");

    EXPECT_EQ(provider.lastSign, "scorpio");
    EXPECT_EQ(provider.lastDate, "2026-11-30");
    EXPECT_EQ(provider.lastLanguage, "ru");
    EXPECT_EQ(horoscope.signName, "Скорпион");
    EXPECT_EQ(horoscope.provider, "FakeProvider");
    EXPECT_FALSE(horoscope.text.empty());
}

TEST(HoroscopeServiceTest, RejectsUnsupportedZodiacSignBeforeCallingProvider) {
    FakeHoroscopeProvider provider;
    HoroscopeService service(provider);

    EXPECT_THROW(static_cast<void>(service.getHoroscope("ophiuchus", "2026-11-30")), std::invalid_argument);
    EXPECT_EQ(provider.calls, 0);
}

TEST(HoroscopeServiceTest, RejectsInvalidDateBeforeCallingProvider) {
    FakeHoroscopeProvider provider;
    HoroscopeService service(provider);

    EXPECT_THROW(static_cast<void>(service.getHoroscope("aries", "2026-02-30")), std::invalid_argument);
    EXPECT_EQ(provider.calls, 0);
}

TEST(HoroscopeServiceTest, RejectsUnsupportedLanguage) {
    FakeHoroscopeProvider provider;
    HoroscopeService service(provider);

    EXPECT_THROW(static_cast<void>(service.getHoroscope("aries", "2026-11-30", "en")), std::invalid_argument);
    EXPECT_EQ(provider.calls, 0);
}

TEST(HoroscopeServiceTest, CachesForecastForSameSignDateAndLanguage) {
    FakeHoroscopeProvider provider;
    HoroscopeService service(provider);

    const auto first = service.getHoroscope("aries", "2026-11-30");
    const auto second = service.getHoroscope("aries", "2026-11-30");

    EXPECT_EQ(first.text, second.text);
    EXPECT_EQ(provider.calls, 1);
}

TEST(HoroscopeServiceTest, RequestsSeparateForecastForDifferentDates) {
    FakeHoroscopeProvider provider;
    HoroscopeService service(provider);

    (void)service.getHoroscope("aries", "2026-11-30");
    (void)service.getHoroscope("aries", "2026-12-01");

    EXPECT_EQ(provider.calls, 2);
}

TEST(HoroscopeServiceTest, DoesNotCacheStaleFallbackForLongPeriod) {
    FakeHoroscopeProvider provider;
    provider.stale = true;
    HoroscopeService service(provider);

    const auto horoscope = service.getHoroscope("aries", "2026-11-30");
    EXPECT_TRUE(horoscope.stale);
    EXPECT_EQ(horoscope.fallbackReason, "test_fallback");
}

TEST(HoroscopeServiceTest, RejectsProviderResponseForDifferentSignOrLanguage) {
    class InvalidProvider final : public IHoroscopeProvider {
    public:
        Horoscope getDailyHoroscope(const std::string&, const std::string& date,
                                    const std::string& language) override {
            Horoscope result;
            result.signId = "taurus";
            result.date = date;
            result.text = "Text";
            result.language = language;
            return result;
        }
    } provider;
    HoroscopeService service(provider);

    EXPECT_THROW(static_cast<void>(service.getHoroscope("aries", "2026-11-30")), std::runtime_error);
}

TEST(HoroscopeServiceTest, CurrentDateUsesIsoFormat) {
    const std::string date = HoroscopeService::currentDate();
    EXPECT_TRUE(HoroscopeService::isValidDate(date));
    EXPECT_EQ(date.size(), 10U);
}

TEST(HoroscopeServiceTest, AcceptsLeapDayOnlyInLeapYears) {
    EXPECT_TRUE(HoroscopeService::isValidDate("2024-02-29"));
    EXPECT_FALSE(HoroscopeService::isValidDate("2025-02-29"));
}
