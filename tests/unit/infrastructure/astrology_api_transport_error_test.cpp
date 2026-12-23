#include "daypick/infrastructure/horoscope/astrology_api_horoscope_provider.h"
#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"
#include "daypick/infrastructure/weather/http_transport.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"

#include <gtest/gtest.h>

class ThrowingAstrologyTransport final : public daypick::infrastructure::IHttpTransport {
public:
    daypick::infrastructure::HttpResponse get(const std::string&,
                                               const std::string&) override {
        throw daypick::infrastructure::WeatherProviderError("WinHTTP error 12002");
    }

    daypick::infrastructure::HttpResponse postJson(const std::string&,
                                                    const std::string&,
                                                    const std::string&,
                                                    const daypick::infrastructure::HttpHeaders&) override {
        throw daypick::infrastructure::WeatherProviderError("WinHTTP error 12002");
    }
};

TEST(AstrologyApiTransportErrorTest, MapsSharedTransportErrorsToHoroscopeProviderErrors) {
    ThrowingAstrologyTransport transport;
    daypick::infrastructure::AstrologyApiHoroscopeProvider provider(transport, "test-key");

    try {
        static_cast<void>(provider.getDailyHoroscope("aquarius", "2026-12-01", "ru"));
        FAIL() << "Expected a HoroscopeProviderError";
    } catch (const daypick::infrastructure::HoroscopeProviderError& error) {
        EXPECT_NE(std::string(error.what()).find("WinHTTP error 12002"), std::string::npos);
    } catch (...) {
        FAIL() << "Transport error was not mapped to HoroscopeProviderError";
    }
}
