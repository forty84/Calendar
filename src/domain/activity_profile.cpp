#include "daypick/domain/activity_profile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <numeric>
#include <string>
#include <cstdint>

namespace daypick::domain {
namespace {

ActivityCriterionProfile temperature(double weight,
                                      double comfortMin,
                                      double comfortMax,
                                      double hardMin,
                                      double hardMax) {
    return ActivityCriterionProfile{
        "temperature", true, weight, comfortMin, comfortMax, hardMin, hardMax, 0.0, 0.0
    };
}

ActivityCriterionProfile precipitation(double weight, double probabilityLimit, double amountLimit) {
    return ActivityCriterionProfile{
        "precipitation", true, weight, 0.0, 0.0, 0.0, 0.0,
        probabilityLimit, amountLimit, 100.0
    };
}

ActivityCriterionProfile wind(double weight, double comfortMax, double hardMax) {
    return ActivityCriterionProfile{
        "wind", true, weight, 0.0, comfortMax, 0.0, hardMax, 0.0, 0.0
    };
}

ActivityCriterionProfile cloudCover(double comfortMax, double hardMax) {
    return ActivityCriterionProfile{
        "cloud_cover", false, 0.0, 0.0, comfortMax, 0.0, hardMax, 0.0, 0.0
    };
}

bool fail(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

bool isFinite(double value) noexcept {
    return std::isfinite(value);
}

bool validUtf8Length(const std::string& value, std::size_t& codePoints) noexcept {
    codePoints = 0;
    for (std::size_t index = 0; index < value.size();) {
        const unsigned char first = static_cast<unsigned char>(value[index]);
        std::size_t length = 0;
        if (first <= 0x7F) {
            length = 1;
        } else if ((first & 0xE0) == 0xC0) {
            length = 2;
        } else if ((first & 0xF0) == 0xE0) {
            length = 3;
        } else if ((first & 0xF8) == 0xF0) {
            length = 4;
        } else {
            return false;
        }
        if (index + length > value.size()) {
            return false;
        }
        for (std::size_t offset = 1; offset < length; ++offset) {
            const unsigned char continuation = static_cast<unsigned char>(value[index + offset]);
            if ((continuation & 0xC0) != 0x80) {
                return false;
            }
        }
        index += length;
        ++codePoints;
    }
    return true;
}

bool hasOuterWhitespace(const std::string& value) noexcept {
    if (value.empty()) {
        return false;
    }
    return std::isspace(static_cast<unsigned char>(value.front())) != 0 ||
           std::isspace(static_cast<unsigned char>(value.back())) != 0;
}

} // namespace

const std::vector<ActivityProfile>& builtInActivityProfiles() noexcept {
    static const std::vector<ActivityProfile> profiles{
        {ActivityType::Picnic, "picnic", "Пикник", true,
         {temperature(0.35, 18.0, 27.0, 5.0, 38.0),
          precipitation(0.45, 80.0, 8.0), wind(0.20, 15.0, 45.0),
          cloudCover(20.0, 80.0)}},
        {ActivityType::Walk, "walk", "Прогулка", true,
         {temperature(0.35, 10.0, 24.0, -5.0, 35.0),
          precipitation(0.35, 90.0, 12.0), wind(0.30, 25.0, 55.0),
          cloudCover(35.0, 95.0)}},
        {ActivityType::Cycling, "cycling", "Велосипед", true,
         {temperature(0.30, 12.0, 24.0, 0.0, 35.0),
          precipitation(0.45, 65.0, 5.0), wind(0.25, 15.0, 45.0),
          cloudCover(25.0, 90.0)}},
        {ActivityType::Running, "running", "Пробежка", true,
         {temperature(0.35, 8.0, 20.0, -5.0, 32.0),
          precipitation(0.40, 75.0, 6.0), wind(0.25, 18.0, 40.0),
          cloudCover(25.0, 90.0)}},
        {ActivityType::OutdoorMeeting, "outdoor_meeting", "Встреча на открытом воздухе", true,
         {temperature(0.35, 17.0, 26.0, 5.0, 36.0),
          precipitation(0.45, 70.0, 5.0), wind(0.20, 18.0, 40.0),
          cloudCover(30.0, 90.0)}}
    };
    return profiles;
}

const ActivityProfile* findActivityProfile(const std::string& id) noexcept {
    const auto& profiles = builtInActivityProfiles();
    const auto it = std::find_if(profiles.begin(), profiles.end(),
        [&id](const ActivityProfile& profile) { return profile.id == id; });
    return it == profiles.end() ? nullptr : &*it;
}

const ActivityCriterionProfile* findActivityCriterion(
    const ActivityProfile& profile, const std::string& id) noexcept {
    const auto it = std::find_if(profile.criteria.begin(), profile.criteria.end(),
        [&id](const ActivityCriterionProfile& criterion) { return criterion.id == id; });
    return it == profile.criteria.end() ? nullptr : &*it;
}

const std::vector<ActivityCriterionDefinition>& activityCriterionCatalog() noexcept {
    static const std::vector<ActivityCriterionDefinition> catalog{
        // Supported in the current Recommendation Engine.
        {"temperature", "Температура", "°C",
         "Комфортный диапазон и предельно допустимые значения температуры.", true},
        {"precipitation", "Осадки", "мм / %",
         "Количество осадков или вероятность осадков в зависимости от источника.", true},
        {"wind", "Ветер", "км/ч",
         "Комфортная и предельно допустимая скорость ветра.", true},
        {"cloud_cover", "Облачность", "%",
         "Для краткого прогноза и ERA5 — средняя облачность местной ночи; для сезонной модели — приблизительный вечерний срез. Для CMIP6 ночная оценка недоступна.", true},

        // Planned catalog entries. They stay unavailable until the corresponding
        // source data, aggregation rules and scoring are implemented and tested.
        {"apparent_temperature", "Ощущаемая температура", "°C",
         "Учитывает влияние ветра и влажности на ощущение температуры.", false},
        {"wind_gusts", "Порывы ветра", "км/ч",
         "Максимальные кратковременные порывы ветра.", false},
        {"wind_direction", "Направление ветра", "°",
         "Направление, откуда дует ветер.", false},
        {"relative_humidity", "Влажность воздуха", "%",
         "Относительная влажность воздуха.", false},
        {"visibility", "Видимость", "м",
         "Расстояние видимости у поверхности.", false},
        {"snowfall", "Снегопад", "см",
         "Количество свежевыпавшего снега за период.", false},
        {"snow_depth", "Снежный покров", "м",
         "Высота снежного покрова на поверхности.", false},
        {"uv_index", "УФ-индекс", "",
         "Интенсивность ультрафиолетового излучения.", false},
        {"sunshine_duration", "Продолжительность солнца", "ч",
         "Число часов солнечного сияния за день.", false},
        {"air_quality_pm2_5", "Мелкие частицы PM2.5", "мкг/м³",
         "Концентрация мелкодисперсных частиц в воздухе.", false},
        {"air_quality_pm10", "Частицы PM10", "мкг/м³",
         "Концентрация частиц пыли и аэрозолей.", false},
        {"pollen", "Пыльца растений", "зёрна/м³",
         "Концентрация отдельных видов пыльцы в воздухе.", false}
    };
    return catalog;
}

ActivityProfile makeEmptyCustomActivityProfile() {
    ActivityProfile profile;
    profile.type = ActivityType::Custom;
    profile.builtIn = false;
    profile.criteria = {
        {"temperature", false, 0.0, 15.0, 25.0, 5.0, 35.0, 0.0, 0.0},
        {"precipitation", false, 0.0, 0.0, 0.0, 0.0, 0.0, 60.0, 5.0},
        {"wind", false, 0.0, 0.0, 15.0, 0.0, 40.0, 0.0, 0.0},
        {"cloud_cover", false, 0.0, 0.0, 25.0, 0.0, 85.0, 0.0, 0.0}
    };
    return profile;
}

bool ActivityProfile::isValid(std::string* error) const {
    if (builtIn || type != ActivityType::Custom) {
        return fail(error, "Only custom activity profiles can be saved.");
    }
    std::size_t nameLength = 0;
    if (!validUtf8Length(nameRu, nameLength) || nameLength < 2 || nameLength > 60 ||
        hasOuterWhitespace(nameRu) ||
        std::all_of(nameRu.begin(), nameRu.end(), [](unsigned char ch) {
            return std::isspace(ch) != 0;
        })) {
        return fail(error, "Activity name must contain from 2 to 60 characters without outer spaces.");
    }

    const auto& catalog = activityCriterionCatalog();
    constexpr std::size_t supportedCriterionCount = 4;
    if (criteria.size() != supportedCriterionCount) {
        return fail(error, "A profile must define every currently supported criterion.");
    }

    double totalWeight = 0.0;
    std::array<bool, supportedCriterionCount> seen{};
    for (const auto& criterion : criteria) {
        std::size_t supportedIndex = 0;
        std::size_t index = supportedCriterionCount;
        for (const auto& definition : catalog) {
            if (!definition.supported) {
                continue;
            }
            if (criterion.id == definition.id) {
                index = supportedIndex;
                break;
            }
            ++supportedIndex;
        }
        if (index == supportedCriterionCount || seen[index]) {
            return fail(error, "The activity contains an unknown, unsupported or duplicate weather criterion.");
        }
        seen[index] = true;

        if (!isFinite(criterion.weight) || criterion.weight < 0.0 || criterion.weight > 1.0) {
            return fail(error, "Criterion weights must be between 0 and 1.");
        }
        if (criterion.enabled) {
            if (criterion.weight <= 0.0) {
                return fail(error, "Every enabled criterion must have a positive weight.");
            }
            totalWeight += criterion.weight;
        } else if (criterion.weight != 0.0) {
            return fail(error, "A disabled criterion must have a zero weight.");
        }

        if (!isFinite(criterion.comfortMin) || !isFinite(criterion.comfortMax) ||
            !isFinite(criterion.hardMin) || !isFinite(criterion.hardMax) ||
            !isFinite(criterion.detailedForecastLimit) || !isFinite(criterion.longRangeLimit) ||
            !isFinite(criterion.historicalWetDayFrequencyLimitPercent)) {
            return fail(error, "Criterion thresholds must be finite numbers.");
        }

        if (!criterion.enabled) {
            continue;
        }

        if (criterion.id == "temperature") {
            if (!(criterion.hardMin < criterion.comfortMin &&
                  criterion.comfortMin <= criterion.comfortMax &&
                  criterion.comfortMax < criterion.hardMax) ||
                criterion.hardMin < -80.0 || criterion.hardMax > 65.0) {
                return fail(error, "Temperature limits must satisfy hard minimum < comfort range < hard maximum.");
            }
        } else if (criterion.id == "precipitation") {
            if (criterion.detailedForecastLimit < 0.0 ||
                criterion.detailedForecastLimit > 100.0 ||
                criterion.longRangeLimit < 0.0 || criterion.longRangeLimit > 1000.0 ||
                criterion.historicalWetDayFrequencyLimitPercent < 0.0 ||
                criterion.historicalWetDayFrequencyLimitPercent > 100.0) {
                return fail(error, "Precipitation limits must be within 0-100% or 0-1000 mm, including the historical wet-day frequency limit.");
            }
        } else if (criterion.id == "wind") {
            if (criterion.comfortMax < 0.0 || criterion.hardMax <= criterion.comfortMax ||
                criterion.hardMax > 500.0) {
                return fail(error, "Wind limits must have a non-negative comfort maximum below the hard maximum.");
            }
        } else if (criterion.id == "cloud_cover") {
            if (criterion.comfortMax < 0.0 || criterion.comfortMax >= criterion.hardMax ||
                criterion.hardMax > 100.0) {
                return fail(error, "Cloud-cover limits must be between 0 and 100%, with comfort maximum below hard maximum.");
            }
        }
    }

    if (std::find(seen.begin(), seen.end(), false) != seen.end()) {
        return fail(error, "A profile is missing one or more supported criteria.");
    }
    if (std::abs(totalWeight - 1.0) > 0.0001) {
        return fail(error, "The weights of enabled criteria must add up to 100%.");
    }
    return true;
}

} // namespace daypick::domain
