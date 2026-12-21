#pragma once

#include <stdexcept>

namespace daypick::infrastructure {

/** @brief Reports an unavailable or malformed response from a weather source. */
class WeatherProviderError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

} // namespace daypick::infrastructure
