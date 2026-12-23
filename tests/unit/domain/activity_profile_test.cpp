#include "daypick/domain/activity_profile.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

using daypick::domain::ActivityCriterionProfile;
using daypick::domain::ActivityProfile;

namespace {

ActivityProfile validCustomProfile() {
    ActivityProfile profile = daypick::domain::makeEmptyCustomActivityProfile();
    profile.nameRu = "Фотосессия";
    profile.criteria = {
        {"temperature", true, 0.40, 15.0, 25.0, 5.0, 35.0, 0.0, 0.0},
        {"precipitation", true, 0.35, 0.0, 0.0, 0.0, 0.0, 60.0, 3.0, 45.0},
        {"wind", true, 0.25, 0.0, 10.0, 0.0, 25.0, 0.0, 0.0},
        {"cloud_cover", false, 0.0, 0.0, 20.0, 0.0, 80.0, 0.0, 0.0}
    };
    return profile;
}

} // namespace

TEST(ActivityProfileTest, KeepsTheFiveBuiltInProfilesAndTheirOriginalWeights) {
    const auto& profiles = daypick::domain::builtInActivityProfiles();

    ASSERT_EQ(profiles.size(), 5U);
    EXPECT_NE(daypick::domain::findActivityProfile("picnic"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("walk"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("cycling"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("running"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("outdoor_meeting"), nullptr);
    EXPECT_EQ(daypick::domain::findActivityProfile("unknown"), nullptr);

    const auto* picnic = daypick::domain::findActivityProfile("picnic");
    ASSERT_NE(picnic, nullptr);
    const auto* temperature = daypick::domain::findActivityCriterion(*picnic, "temperature");
    const auto* precipitation = daypick::domain::findActivityCriterion(*picnic, "precipitation");
    const auto* wind = daypick::domain::findActivityCriterion(*picnic, "wind");
    const auto* cloud = daypick::domain::findActivityCriterion(*picnic, "cloud_cover");
    ASSERT_NE(temperature, nullptr);
    ASSERT_NE(precipitation, nullptr);
    ASSERT_NE(wind, nullptr);
    ASSERT_NE(cloud, nullptr);
    EXPECT_DOUBLE_EQ(temperature->comfortMin, 18.0);
    EXPECT_DOUBLE_EQ(temperature->comfortMax, 27.0);
    EXPECT_DOUBLE_EQ(precipitation->weight, 0.45);
    EXPECT_DOUBLE_EQ(wind->hardMax, 45.0);
    EXPECT_FALSE(cloud->enabled);
    for (const auto& profile : profiles) {
        const auto* criterion = daypick::domain::findActivityCriterion(profile, "cloud_cover");
        ASSERT_NE(criterion, nullptr);
        EXPECT_FALSE(criterion->enabled) << profile.id;
    }
}

TEST(ActivityProfileTest, ValidatesCustomProfileAndWeights) {
    const ActivityProfile profile = validCustomProfile();
    std::string error;

    EXPECT_TRUE(profile.isValid(&error)) << error;
}

TEST(ActivityProfileTest, RejectsWeightsThatDoNotAddUpToOneHundredPercent) {
    ActivityProfile profile = validCustomProfile();
    profile.criteria[0].weight = 0.50;

    std::string error;
    EXPECT_FALSE(profile.isValid(&error));
    EXPECT_NE(error.find("100%"), std::string::npos);
}

TEST(ActivityProfileTest, RejectsComfortRangeOutsideHardTemperatureRange) {
    ActivityProfile profile = validCustomProfile();
    profile.criteria[0].comfortMin = 4.0;

    std::string error;
    EXPECT_FALSE(profile.isValid(&error));
    EXPECT_NE(error.find("Temperature limits"), std::string::npos);
}

TEST(ActivityProfileTest, RejectsDuplicateCriterionIds) {
    ActivityProfile profile = validCustomProfile();
    profile.criteria[3].id = "wind";

    std::string error;
    EXPECT_FALSE(profile.isValid(&error));
}

TEST(ActivityProfileTest, AllowsZeroPrecipitationThresholds) {
    ActivityProfile profile = validCustomProfile();
    auto& precipitation = profile.criteria[1];
    precipitation.detailedForecastLimit = 0.0;
    precipitation.longRangeLimit = 0.0;
    precipitation.historicalWetDayFrequencyLimitPercent = 0.0;

    std::string error;
    EXPECT_TRUE(profile.isValid(&error)) << error;
}

TEST(ActivityProfileTest, RejectsCriteriaThatAreNotImplementedYet) {
    ActivityProfile profile = validCustomProfile();
    profile.criteria[3].id = "relative_humidity";

    std::string error;
    EXPECT_FALSE(profile.isValid(&error));
    EXPECT_NE(error.find("unsupported"), std::string::npos);
}

TEST(ActivityProfileTest, ExposesAnExtensibleCriterionCatalog) {
    const auto& catalog = daypick::domain::activityCriterionCatalog();
    ASSERT_EQ(catalog.size(), 16U);
    EXPECT_EQ(catalog[0].id, "temperature");
    EXPECT_EQ(catalog[1].id, "precipitation");
    EXPECT_EQ(catalog[2].id, "wind");
    EXPECT_EQ(catalog[3].id, "cloud_cover");
    for (std::size_t index = 0; index < 4; ++index) {
        EXPECT_TRUE(catalog[index].supported);
    }
    for (std::size_t index = 4; index < catalog.size(); ++index) {
        EXPECT_FALSE(catalog[index].supported);
    }

    const auto containsCriterion = [&catalog](std::string_view id) {
        return std::any_of(catalog.begin(), catalog.end(),
            [id](const auto& criterion) { return criterion.id == id; });
    };
    EXPECT_FALSE(containsCriterion("dew_point"));
    EXPECT_FALSE(containsCriterion("shortwave_radiation"));
    EXPECT_FALSE(containsCriterion("cape"));
}
