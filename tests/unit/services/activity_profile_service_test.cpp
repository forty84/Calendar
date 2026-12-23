#include "daypick/domain/activity_profile.h"
#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/sqlite_activity_profile_repository.h"
#include "daypick/services/activity_profile_service.h"

#include <gtest/gtest.h>

using daypick::domain::ActivityProfile;
using daypick::infrastructure::SqliteActivityProfileRepository;
using daypick::infrastructure::SqliteDatabase;
using daypick::services::ActivityProfileService;

namespace {

ActivityProfile validProfile() {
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

class ActivityProfileServiceTest : public ::testing::Test {
protected:
    SqliteDatabase database{":memory:"};
    SqliteActivityProfileRepository repository{database};
    ActivityProfileService service{repository};
};

} // namespace

TEST_F(ActivityProfileServiceTest, ListsFiveBuiltInProfilesAndUserProfiles) {
    const auto created = service.createCustomProfile(validProfile());
    const auto profiles = service.getAllProfiles();

    ASSERT_EQ(profiles.size(), 6U);
    EXPECT_TRUE(profiles.front().builtIn);
    EXPECT_FALSE(profiles.back().builtIn);
    EXPECT_EQ(profiles.back().id, created.id);
}

TEST_F(ActivityProfileServiceTest, CreatesAndFindsCustomProfile) {
    const auto created = service.createCustomProfile(validProfile());
    const auto loaded = service.getProfile(created.id);

    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->nameRu, "Фотосессия");
    EXPECT_FALSE(loaded->builtIn);
}

TEST_F(ActivityProfileServiceTest, UpdatesAndDeletesCustomProfile) {
    auto created = service.createCustomProfile(validProfile());
    created.nameRu = "Вечерняя фотосессия";

    ASSERT_TRUE(service.updateCustomProfile(created.id, created));
    const auto updated = service.getProfile(created.id);
    ASSERT_TRUE(updated.has_value());
    EXPECT_EQ(updated->nameRu, "Вечерняя фотосессия");

    EXPECT_TRUE(service.deleteCustomProfile(created.id));
    EXPECT_FALSE(service.getProfile(created.id).has_value());
}

TEST_F(ActivityProfileServiceTest, DoesNotAllowEditingOrDeletingBuiltInProfiles) {
    auto profile = *service.getProfile("picnic");
    profile.nameRu = "Changed picnic";

    EXPECT_THROW(service.updateCustomProfile("picnic", profile), std::invalid_argument);
    EXPECT_THROW(service.deleteCustomProfile("picnic"), std::invalid_argument);
}

TEST_F(ActivityProfileServiceTest, RejectsInvalidWeights) {
    auto profile = validProfile();
    profile.criteria[0].weight = 0.5;

    EXPECT_THROW(service.createCustomProfile(profile), std::invalid_argument);
}
