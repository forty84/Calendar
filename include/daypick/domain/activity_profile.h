#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace daypick::domain {

enum class ActivityType {
    Picnic,
    Walk,
    Cycling,
    Running,
    OutdoorMeeting,
    Custom
};

/** @brief Supported weather criterion and its activity-specific settings. */
struct ActivityCriterionProfile {
    std::string id;
    bool enabled{false};
    double weight{0.0};

    // Temperature uses all four range values. Wind and cloud cover use the
    // comfort maximum and hard maximum because lower values are preferable.
    double comfortMin{0.0};
    double comfortMax{0.0};
    double hardMin{0.0};
    double hardMax{0.0};

    // Precipitation has different units in the upstream sources: probability
    // (%) for Detailed Forecast and accumulated amount (mm) for long ranges.
    double detailedForecastLimit{0.0};
    double longRangeLimit{0.0};
    // Historical ERA5 expresses precipitation as wet-day frequency, not mm.
    double historicalWetDayFrequencyLimitPercent{100.0};
};

/** @brief Weather criteria and thresholds for one activity. */
struct ActivityProfile {
    ActivityType type{ActivityType::Custom};
    std::string id;
    std::string nameRu;
    bool builtIn{false};
    std::vector<ActivityCriterionProfile> criteria;

    [[nodiscard]] bool isValid(std::string* error = nullptr) const;
};

/** @brief Metadata for a criterion that can be selected in a custom profile. */
struct ActivityCriterionDefinition {
    std::string_view id;
    std::string_view nameRu;
    std::string_view unit;
    std::string_view descriptionRu;
    bool supported{true};
};

/** @brief Returns the unchanged five standard activity profiles. */
[[nodiscard]] const std::vector<ActivityProfile>& builtInActivityProfiles() noexcept;

/** @brief Returns one standard activity profile by its API identifier. */
[[nodiscard]] const ActivityProfile* findActivityProfile(const std::string& id) noexcept;

/** @brief Returns one criterion configuration in a profile, or nullptr. */
[[nodiscard]] const ActivityCriterionProfile* findActivityCriterion(
    const ActivityProfile& profile, const std::string& id) noexcept;

/** @brief Returns the currently implemented user-selectable criterion catalog. */
[[nodiscard]] const std::vector<ActivityCriterionDefinition>& activityCriterionCatalog() noexcept;

/** @brief Creates a custom profile with all currently supported criteria disabled. */
[[nodiscard]] ActivityProfile makeEmptyCustomActivityProfile();

} // namespace daypick::domain
