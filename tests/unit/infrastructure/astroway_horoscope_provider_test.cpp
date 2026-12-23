#include "daypick/infrastructure/horoscope/astroway_horoscope_provider.h"
#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"

#include <gtest/gtest.h>

#include <string>

using daypick::infrastructure::AstroWayHoroscopeProvider;
using daypick::infrastructure::HttpResponse;
using daypick::infrastructure::IHttpTransport;
using daypick::infrastructure::HoroscopeProviderError;

class FakeHoroscopeHttpTransport final : public IHttpTransport {
public:
    HttpResponse get(const std::string&, const std::string&) override {
        ADD_FAILURE() << "AstroWayHoroscopeProvider must use authenticated POST";
        return {};
    }

    HttpResponse postJson(const std::string& host, const std::string& path,
                          const std::string& body, const daypick::infrastructure::HttpHeaders& headers) override {
        ++calls;
        lastHost = host;
        lastPath = path;
        lastBody = body;
        lastHeaders = headers;
        return response;
    }

    HttpResponse response{200,
        R"({"ok":true,"data":{"sign":"aries","date":"2026-11-30","period":"daily","horoscope":"Сегодня обратите внимание на новые возможности.","disclaimer":"Для развлекательных целей.","model":"groq/llama-3.3-70b","language":"ru"}})"};
    int calls{0};
    std::string lastHost;
    std::string lastPath;
    std::string lastBody;
    daypick::infrastructure::HttpHeaders lastHeaders;
};

TEST(AstroWayHoroscopeProviderTest, RequestsRussianDailyHoroscopeForSignAndDate) {
    FakeHoroscopeHttpTransport transport;
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    const auto result = provider.getDailyHoroscope("aries", "2026-11-30", "ru");

    EXPECT_EQ(transport.lastHost, "api.astroway.info");
    EXPECT_EQ(transport.lastPath, "/v1/horoscope/daily");
    EXPECT_NE(transport.lastBody.find("\"sign\":\"aries\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"date\":\"2026-11-30\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"language\":\"ru\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"style\":\"plain\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"length\":\"medium\""), std::string::npos);
    EXPECT_NE(transport.lastBody.find("\"topics\""), std::string::npos);
    ASSERT_NE(transport.lastHeaders.find("X-Api-Key"), transport.lastHeaders.end());
    EXPECT_EQ(transport.lastHeaders.at("X-Api-Key"), "test-api-key");
    ASSERT_NE(transport.lastHeaders.find("Accept-Language"), transport.lastHeaders.end());
    EXPECT_EQ(transport.lastHeaders.at("Accept-Language"), "ru");
    EXPECT_EQ(result.signId, "aries");
    EXPECT_EQ(result.date, "2026-11-30");
    EXPECT_EQ(result.language, "ru");
    EXPECT_EQ(result.provider, "AstroWay");
    EXPECT_EQ(result.model, "groq/llama-3.3-70b");
    EXPECT_EQ(result.attribution, "Источник: AstroWay API");
    EXPECT_FALSE(result.text.empty());
}

TEST(AstroWayHoroscopeProviderTest, ParsesAvailableStructuredSections) {
    FakeHoroscopeHttpTransport transport;
    transport.response.body = R"({"ok":true,"data":{"sign":"aries","date":"2026-11-30","horoscope":"Full text","language":"ru","sections":{"overview":"Общий прогноз","love":"Отношения","career":"Работа","health":"Самочувствие","finance":"Финансы","advice":"Совет"}}})";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    const auto result = provider.getDailyHoroscope("aries", "2026-11-30");

    ASSERT_TRUE(result.general.has_value());
    ASSERT_TRUE(result.relationships.has_value());
    ASSERT_TRUE(result.work.has_value());
    ASSERT_TRUE(result.wellbeing.has_value());
    ASSERT_TRUE(result.finance.has_value());
    ASSERT_TRUE(result.advice.has_value());
    EXPECT_EQ(*result.general, "Общий прогноз");
    EXPECT_EQ(*result.relationships, "Отношения");
    EXPECT_EQ(*result.work, "Работа");
    EXPECT_EQ(*result.wellbeing, "Самочувствие");
    EXPECT_EQ(*result.finance, "Финансы");
    EXPECT_EQ(*result.advice, "Совет");
}

TEST(AstroWayHoroscopeProviderTest, UsesFullTextWhenSectionsAreNotPresent) {
    FakeHoroscopeHttpTransport transport;
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    const auto result = provider.getDailyHoroscope("aries", "2026-11-30");

    ASSERT_TRUE(result.general.has_value());
    EXPECT_EQ(*result.general, result.text);
    EXPECT_FALSE(result.relationships.has_value());
}

TEST(AstroWayHoroscopeProviderTest, DetectsStaleFallbackAndOriginalTextDate) {
    FakeHoroscopeHttpTransport transport;
    transport.response.body = R"({"ok":true,"data":{"sign":"aries","date":"2026-11-30","horoscope":"Сохранённый прогноз","language":"ru"},"fallback":{"reason":"ai_unavailable","textDate":"2026-11-29","textLanguage":"ru"},"_footer":"Powered by astroway.api"})";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    const auto result = provider.getDailyHoroscope("aries", "2026-11-30");

    EXPECT_TRUE(result.stale);
    EXPECT_EQ(result.textDate, "2026-11-29");
    EXPECT_EQ(result.fallbackReason, "ai_unavailable");
}

TEST(AstroWayHoroscopeProviderTest, RejectsNonRussianFallbackLanguage) {
    FakeHoroscopeHttpTransport transport;
    transport.response.body = R"({"ok":true,"data":{"sign":"aries","date":"2026-11-30","horoscope":"English text","language":"en"}})";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")), HoroscopeProviderError);
}

TEST(AstroWayHoroscopeProviderTest, RejectsEmptyHoroscope) {
    FakeHoroscopeHttpTransport transport;
    transport.response.body = R"({"ok":true,"data":{"sign":"aries","date":"2026-11-30","horoscope":"  ","language":"ru"}})";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")), HoroscopeProviderError);
}

TEST(AstroWayHoroscopeProviderTest, ReportsAuthenticatedApiRateLimit) {
    FakeHoroscopeHttpTransport transport;
    transport.response.statusCode = 429;
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")), HoroscopeProviderError);
}


TEST(AstroWayHoroscopeProviderTest, ExplainsEndpointScopeForbiddenResponse) {
    FakeHoroscopeHttpTransport transport;
    transport.response.statusCode = 403;
    transport.response.body = R"({"ok":false,"error":{"code":"ENDPOINT_NOT_IN_SCOPE","message":"This key cannot call horoscope/daily"}})";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    try {
        static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30"));
        FAIL() << "Expected HoroscopeProviderError";
    } catch (const HoroscopeProviderError& error) {
        EXPECT_NE(std::string(error.what()).find("ENDPOINT_NOT_IN_SCOPE"), std::string::npos);
        EXPECT_NE(std::string(error.what()).find("horoscope/daily"), std::string::npos);
    }
}

TEST(AstroWayHoroscopeProviderTest, ExplainsPublishableKeyForbiddenResponse) {
    FakeHoroscopeHttpTransport transport;
    transport.response.statusCode = 403;
    transport.response.body = R"({"ok":false,"error":{"code":"ORIGIN_REQUIRED","message":"A publishable key requires an Origin header"}})";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    try {
        static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30"));
        FAIL() << "Expected HoroscopeProviderError";
    } catch (const HoroscopeProviderError& error) {
        EXPECT_NE(std::string(error.what()).find("ORIGIN_REQUIRED"), std::string::npos);
        EXPECT_NE(std::string(error.what()).find("server key"), std::string::npos);
    }
}

TEST(AstroWayHoroscopeProviderTest, ReportsTemporaryProviderOutage) {
    FakeHoroscopeHttpTransport transport;
    transport.response.statusCode = 503;
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")), HoroscopeProviderError);
}

TEST(AstroWayHoroscopeProviderTest, RejectsInvalidJson) {
    FakeHoroscopeHttpTransport transport;
    transport.response.body = "not-json";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")), HoroscopeProviderError);
}

TEST(AstroWayHoroscopeProviderTest, RejectsProviderErrorPayload) {
    FakeHoroscopeHttpTransport transport;
    transport.response.body = R"({"ok":false,"error":{"code":"INVALID_SIGN","message":"Invalid sign"}})";
    AstroWayHoroscopeProvider provider(transport, "test-api-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")), HoroscopeProviderError);
}

TEST(AstroWayHoroscopeProviderTest, RejectsMissingApiKeyBeforeSendingRequest) {
    FakeHoroscopeHttpTransport transport;
    AstroWayHoroscopeProvider provider(transport, "");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")),
                 HoroscopeProviderError);
    EXPECT_EQ(transport.calls, 0);
}

TEST(AstroWayHoroscopeProviderTest, ReportsInvalidApiKey) {
    FakeHoroscopeHttpTransport transport;
    transport.response.statusCode = 401;
    AstroWayHoroscopeProvider provider(transport, "invalid-key");

    EXPECT_THROW(static_cast<void>(provider.getDailyHoroscope("aries", "2026-11-30")),
                 HoroscopeProviderError);
}
