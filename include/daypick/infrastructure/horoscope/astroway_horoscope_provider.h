#pragma once

#include "daypick/infrastructure/horoscope/i_horoscope_provider.h"
#include "daypick/infrastructure/weather/http_transport.h"

#include <string>

namespace daypick::infrastructure {

/** @brief Retained adapter for AstroWay's authenticated daily horoscope endpoint. */
class AstroWayHoroscopeProvider final : public IHoroscopeProvider {
public:
    AstroWayHoroscopeProvider(IHttpTransport& transport, std::string apiKey);

    [[nodiscard]] domain::Horoscope getDailyHoroscope(
        const std::string& sign, const std::string& date,
        const std::string& language = "ru") override;

private:
    IHttpTransport& transport_;
    std::string apiKey_;
};

} // namespace daypick::infrastructure
