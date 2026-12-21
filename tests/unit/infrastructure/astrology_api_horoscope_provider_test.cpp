#include "daypick/infrastructure/horoscope/astrology_api_horoscope_provider.h"
#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

using daypick::infrastructure::AstrologyApiHoroscopeProvider;
using daypick::infrastructure::HttpResponse;
using daypick::infrastructure::IHttpTransport;
using daypick::infrastructure::HoroscopeProviderError;
using daypick::infrastructure::HttpHeaders;

class FakeAstrologyApiTransport final : public IHttpTransport {
public:
    HttpResponse get(const std::string&, const std::string&) override {
        ADD_FAILURE() << "AstrologyApiHoroscopeProvider must use authenticated POST";
        return {};
    }

    HttpResponse postJson(const std::string& host, const std::string& path,
                          const std::string& body, const HttpHeaders& headers) override {
        ++calls;
        lastHost = host;
        lastPath = path;
        lastBody = body;
        lastHeaders = headers;
        return response;
    }

    HttpResponse response{200,
        R"({"status":"OK","horoscope":{"sign":"scorpio","period":"daily","date":"2026-11-30","lang":"ru","text":{"general":"День подходит для спокойного планирования.","love":"В отношениях важен диалог.","career":"Завершайте текущие задачи.","health":"Не забывайте об отдыхе.","finance":"Проверяйте расходы.","advice":"Действуйте последовательно."},"ratings":{"overall":8}}})"};
    int calls{0};
    std::string lastHost;
    std::string lastPath;
    std::string lastBody;
    HttpHeaders lastHeaders;
};

TEST(AstrologyApiHoroscopeProviderTest, SendsAuthenticatedRussianDailyHoroscopeRequest) {
    FakeAstrologyApiTransport transport;
    AstrologyApiHoroscopeProvider provider(transport, "test-astrology-key");

    const auto result = provider.getDailyHoroscope("scorpio", "2026-11-30", "ru");

    EXPECT_EQ(transport.lastHost, "api.astrology-api.io");
    EXPECT_EQ(transport.lastPath, "/api/v3/horoscope/sign/daily/text");
    EXPECT_NE(transport.lastBody.find("\"sign\":\"scorpio\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"date\":\"2026-11-30\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"language\":\"ru\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"tradition\":\"universal\""), std::string::npos);
    ASSERT_NE(transport.lastHeaders.find("Authorization"), transport.lastHeaders.end());
    EXPECT_EQ(transport.lastHeaders.at("Authorization"), "Bearer test-astrology-key");
    ASSERT_NE(transport.lastHeaders.find("Accept"), transport.lastHeaders.end());
    EXPECT_EQ(transport.lastHeaders.at("Accept"), "application/json");
    EXPECT_EQ(result.signId, "scorpio");
    EXPECT_EQ(result.date, "2026-11-30");
    EXPECT_EQ(result.language, "ru");
    EXPECT_EQ(transport.lastBody.find("\"options\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"format\":\"paragraph\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"emoji\":false"), std::string::npos);
    EXPECT_EQ(result.provider, "Astrology API");
    EXPECT_EQ(result.attribution, "Источник: Astrology API (astrology-api.io)");
    EXPECT_FALSE(result.text.empty());
}

TEST(AstrologyApiHoroscopeProviderTest, ParsesTextEndpointDataEnvelope) {
    FakeAstrologyApiTransport transport;

    transport.response.body = R"({
        "success": true,
        "data": {
            "text": "Daily text horoscope from Astrology API.",
            "format": "paragraph",
            "word_count": 7,
            "sign": "Scorpio",
            "timeframe": "daily",
            "date": "2026-11-30",
            "language": "ru",
            "has_emoji": false
        }
    })";

    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    const auto result =
        provider.getDailyHoroscope("scorpio", "2026-11-30");

    EXPECT_EQ(result.signId, "scorpio");
    EXPECT_EQ(result.date, "2026-11-30");
    EXPECT_EQ(result.language, "ru");
    EXPECT_EQ(result.provider, "Astrology API");

    EXPECT_EQ(
        result.text,
        "Daily text horoscope from Astrology API."
    );

    EXPECT_FALSE(result.text.empty());
}

TEST(AstrologyApiHoroscopeProviderTest, ParsesStructuredRussianSections) {
    FakeAstrologyApiTransport transport;
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    const auto result = provider.getDailyHoroscope("scorpio", "2026-11-30");

    ASSERT_TRUE(result.general.has_value());
    ASSERT_TRUE(result.relationships.has_value());
    ASSERT_TRUE(result.work.has_value());
    ASSERT_TRUE(result.wellbeing.has_value());
    ASSERT_TRUE(result.finance.has_value());
    ASSERT_TRUE(result.advice.has_value());
    EXPECT_EQ(*result.general, "День подходит для спокойного планирования.");
    EXPECT_EQ(*result.relationships, "В отношениях важен диалог.");
    EXPECT_EQ(*result.work, "Завершайте текущие задачи.");
    EXPECT_EQ(*result.wellbeing, "Не забывайте об отдыхе.");
    EXPECT_EQ(*result.finance, "Проверяйте расходы.");
    EXPECT_NE(result.text.find("Совет:"), std::string::npos);
}

TEST(AstrologyApiHoroscopeProviderTest, ParsesDataEnvelope) {
    FakeAstrologyApiTransport transport;
    transport.response.body = R"({"status":"OK","data":{"horoscope":{"sign":"scorpio","date":"2026-11-30","lang":"ru","text":{"general":"Прогноз из data envelope."}}}})";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    const auto result = provider.getDailyHoroscope("scorpio", "2026-11-30");

    EXPECT_NE(result.text.find("Прогноз из data envelope."), std::string::npos);
}

TEST(AstrologyApiHoroscopeProviderTest, AcceptsStringTextPayload) {
    FakeAstrologyApiTransport transport;
    transport.response.body = R"({"status":"OK","horoscope":{"sign":"scorpio","date":"2026-11-30","lang":"ru","text":"Полный текст прогноза."}})";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    const auto result = provider.getDailyHoroscope("scorpio", "2026-11-30");

    EXPECT_EQ(result.text, "Полный текст прогноза.");
}

TEST(AstrologyApiHoroscopeProviderTest, RejectsMissingApiKeyBeforeSendingRequest) {
    FakeAstrologyApiTransport transport;
    AstrologyApiHoroscopeProvider provider(transport, "");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30")),
                 HoroscopeProviderError);
    EXPECT_EQ(transport.calls, 0);
}

TEST(AstrologyApiHoroscopeProviderTest, RejectsUnsupportedLanguage) {
    FakeAstrologyApiTransport transport;
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30", "en")),
                 std::invalid_argument);
    EXPECT_EQ(transport.calls, 0);
}

TEST(AstrologyApiHoroscopeProviderTest, RejectsNonRussianProviderResponse) {
    FakeAstrologyApiTransport transport;
    transport.response.body = R"({"status":"OK","horoscope":{"sign":"scorpio","date":"2026-11-30","lang":"en","text":{"general":"English horoscope."}}})";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30")),
                 HoroscopeProviderError);
}

TEST(AstrologyApiHoroscopeProviderTest, RejectsEmptyHoroscopeText) {
    FakeAstrologyApiTransport transport;
    transport.response.body = R"({"status":"OK","horoscope":{"sign":"scorpio","date":"2026-11-30","lang":"ru","text":{}}})";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30")),
                 HoroscopeProviderError);
}

TEST(AstrologyApiHoroscopeProviderTest, ReportsUnauthorizedResponse) {
    FakeAstrologyApiTransport transport;
    transport.response.statusCode = 401;
    transport.response.body = R"({"detail":"Invalid API key"})";
    AstrologyApiHoroscopeProvider provider(transport, "invalid-key");

    try {
        static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30"));
        FAIL() << "Expected HoroscopeProviderError";
    } catch (const HoroscopeProviderError& error) {
        EXPECT_NE(std::string(error.what()).find("HTTP 401"), std::string::npos);
        EXPECT_NE(std::string(error.what()).find("ASTROLOGY_API_KEY"), std::string::npos);
    }
}

TEST(AstrologyApiHoroscopeProviderTest, ReportsMonthlyRateLimit) {
    FakeAstrologyApiTransport transport;
    transport.response.statusCode = 429;
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    try {
        static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30"));
        FAIL() << "Expected HoroscopeProviderError";
    } catch (const HoroscopeProviderError& error) {
        EXPECT_NE(std::string(error.what()).find("HTTP 429"), std::string::npos);
        EXPECT_NE(std::string(error.what()).find("monthly request limit"), std::string::npos);
    }
}

TEST(AstrologyApiHoroscopeProviderTest, IncludesProviderErrorDetails) {
    FakeAstrologyApiTransport transport;
    transport.response.statusCode = 403;
    transport.response.body = R"({"error":{"code":"ENDPOINT_FORBIDDEN","message":"Horoscope endpoint is not enabled"}})";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    try {
        static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30"));
        FAIL() << "Expected HoroscopeProviderError";
    } catch (const HoroscopeProviderError& error) {
        EXPECT_NE(std::string(error.what()).find("ENDPOINT_FORBIDDEN"), std::string::npos);
        EXPECT_NE(std::string(error.what()).find("Horoscope endpoint is not enabled"), std::string::npos);
    }
}

TEST(AstrologyApiHoroscopeProviderTest, RejectsInvalidJson) {
    FakeAstrologyApiTransport transport;
    transport.response.body = "not-json";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30")),
                 HoroscopeProviderError);
}

TEST(AstrologyApiHoroscopeProviderTest, RejectsMismatchedSign) {
    FakeAstrologyApiTransport transport;
    transport.response.body = R"({"status":"OK","horoscope":{"sign":"aries","date":"2026-11-30","lang":"ru","text":{"general":"Текст."}}})";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("scorpio", "2026-11-30")),
                 HoroscopeProviderError);
}

TEST(AstrologyApiHoroscopeProviderTest, MarksDifferentReturnedDateAsStale) {
    FakeAstrologyApiTransport transport;
    transport.response.body = R"({"status":"OK","horoscope":{"sign":"scorpio","date":"2026-11-29","lang":"ru","text":{"general":"Вчерашний текст."}}})";
    AstrologyApiHoroscopeProvider provider(transport, "test-key");

    const auto result = provider.getDailyHoroscope("scorpio", "2026-11-30");

    EXPECT_TRUE(result.stale);
    EXPECT_EQ(result.textDate, "2026-11-29");
}
