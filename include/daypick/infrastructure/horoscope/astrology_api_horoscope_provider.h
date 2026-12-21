#pragma once

#include "daypick/infrastructure/horoscope/i_horoscope_provider.h"
#include "daypick/infrastructure/weather/http_transport.h"

#include <string>

namespace daypick::infrastructure {

/** @brief Adapter for Astrology-API.io's authenticated daily sun-sign endpoint. */
class AstrologyApiHoroscopeProvider final : public IHoroscopeProvider {
public:
    AstrologyApiHoroscopeProvider(IHttpTransport& transport, std::string apiKey);

    [[nodiscard]] domain::Horoscope getDailyHoroscope(
        const std::string& sign, const std::string& date,
        const std::string& language = "ru") override;

private:
    IHttpTransport& transport_;
    std::string apiKey_;
};

} // namespace daypick::infrastructure
