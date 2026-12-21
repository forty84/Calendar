#include "daypick/domain/weather.h"

#include <cmath>
#include <sstream>

namespace daypick::domain {
namespace {

std::string weatherDescriptionRu(int weatherCode) {
    switch (weatherCode) {
    case 0: return "Ясно";
    case 1: return "Преимущественно ясно";
    case 2: return "Переменная облачность";
    case 3: return "Пасмурно";
    case 45:
    case 48: return "Туман";
    case 51: return "Слабая морось";
    case 53: return "Умеренная морось";
    case 55: return "Сильная морось";
    case 56:
    case 57: return "Ледяная морось";
    case 61: return "Небольшой дождь";
    case 63: return "Умеренный дождь";
    case 65: return "Сильный дождь";
    case 66:
    case 67: return "Ледяной дождь";
    case 71: return "Небольшой снег";
    case 73: return "Умеренный снег";
    case 75: return "Сильный снег";
    case 77: return "Снежные зёрна";
    case 80: return "Небольшой дождь, ливни";
    case 81: return "Умеренные ливни";
    case 82: return "Сильные ливни";
    case 85: return "Небольшой снегопад";
    case 86: return "Сильный снегопад";
    case 95: return "Гроза";
    case 96:
    case 99: return "Гроза с градом";
    default: return "Неизвестные погодные условия";
    }
}

bool validOptionalTemperature(const std::optional<double>& value) {
    return !value.has_value() || std::isfinite(*value);
}

bool validOptionalNonNegative(const std::optional<double>& value) {
    return !value.has_value() || (std::isfinite(*value) && *value >= 0.0);
}

} // namespace

bool City::isValid() const noexcept {
    return !name.empty() && std::isfinite(latitude) && std::isfinite(longitude) &&
           latitude >= -90.0 && latitude <= 90.0 &&
           longitude >= -180.0 && longitude <= 180.0;
}

std::string City::displayName() const {
    std::ostringstream result;
    result << name;
    if (!admin1.empty() && admin1 != name) {
        result << ", " << admin1;
    }
    if (!country.empty()) {
        result << ", " << country;
    }
    return result.str();
}

bool DailyForecast::isValid() const noexcept {
    if (date.size() != 10 || weatherCode < 0 || weatherCode > 99) {
        return false;
    }

    const auto validNonNegative = [](const std::optional<double>& value) {
        return !value.has_value() || (std::isfinite(*value) && *value >= 0.0);
    };

    if (!validNonNegative(precipitationProbabilityMax) ||
        !validNonNegative(precipitationSum) || !validNonNegative(windSpeedMax) ||
        !validNonNegative(cloudCoverNightMean)) {
        return false;
    }

    if ((precipitationProbabilityMax.has_value() &&
         *precipitationProbabilityMax > 100.0) ||
        (cloudCoverNightMean.has_value() && *cloudCoverNightMean > 100.0)) {
        return false;
    }

    if (temperatureMax.has_value() && !std::isfinite(*temperatureMax)) {
        return false;
    }
    if (temperatureMin.has_value() && !std::isfinite(*temperatureMin)) {
        return false;
    }
    if (temperatureMax.has_value() && temperatureMin.has_value() &&
        *temperatureMin > *temperatureMax) {
        return false;
    }
    return true;
}

std::string DailyForecast::descriptionRu() const {
    return weatherDescriptionRu(weatherCode);
}

bool CurrentWeather::isValid() const noexcept {
    return !time.empty() && weatherCode >= 0 && weatherCode <= 99 &&
           validOptionalTemperature(temperature) &&
           validOptionalTemperature(apparentTemperature) &&
           validOptionalNonNegative(precipitation) &&
           validOptionalNonNegative(windSpeed);
}

std::string CurrentWeather::descriptionRu() const {
    return weatherDescriptionRu(weatherCode);
}

} // namespace daypick::domain
