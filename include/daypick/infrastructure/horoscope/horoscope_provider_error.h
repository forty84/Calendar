#pragma once

#include <stdexcept>

namespace daypick::infrastructure {

/** @brief Reports an unavailable or malformed response from the horoscope API. */
class HoroscopeProviderError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

} // namespace daypick::infrastructure
