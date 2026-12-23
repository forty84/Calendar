#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/sqlite_activity_profile_repository.h"

#include <gtest/gtest.h>

#include <string>

using daypick::domain::ActivityProfile;
using daypick::infrastructure::SqliteActivityProfileRepository;
using daypick::infrastructure::SqliteDatabase;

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

} // namespace

TEST(SqliteActivityProfileRepositoryTest, AddsAndReadsCustomProfileWithCriteria) {
    SqliteDatabase database{":memory:"};
    SqliteActivityProfileRepository repository{database};

    const auto created = repository.add(validProfile());
    EXPECT_EQ(created.id, "custom_1");
    EXPECT_EQ(created.nameRu, "Фотосессия");
    EXPECT_FALSE(created.builtIn);
    ASSERT_EQ(created.criteria.size(), 4U);

    const auto loaded = repository.getById(created.id);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->nameRu, "Фотосессия");
    EXPECT_DOUBLE_EQ(loaded->criteria[0].weight, 0.40);
    EXPECT_DOUBLE_EQ(loaded->criteria[1].longRangeLimit, 3.0);
    EXPECT_DOUBLE_EQ(loaded->criteria[1].historicalWetDayFrequencyLimitPercent, 45.0);
}

TEST(SqliteActivityProfileRepositoryTest, UpdatesProfileAndCriteria) {
    SqliteDatabase database{":memory:"};
    SqliteActivityProfileRepository repository{database};
    auto created = repository.add(validProfile());

    created.nameRu = "Вечерняя фотосессия";
    created.criteria[2].comfortMax = 8.0;
    ASSERT_TRUE(repository.update(created));

    const auto loaded = repository.getById(created.id);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(loaded->nameRu, "Вечерняя фотосессия");
    EXPECT_DOUBLE_EQ(loaded->criteria[2].comfortMax, 8.0);
}

TEST(SqliteActivityProfileRepositoryTest, RemovesProfileAndItsCriteria) {
    SqliteDatabase database{":memory:"};
    SqliteActivityProfileRepository repository{database};
    const auto created = repository.add(validProfile());

    EXPECT_TRUE(repository.remove(created.id));
    EXPECT_FALSE(repository.getById(created.id).has_value());
    EXPECT_FALSE(repository.remove(created.id));
}

TEST(SqliteActivityProfileRepositoryTest, RejectsDuplicateNames) {
    SqliteDatabase database{":memory:"};
    SqliteActivityProfileRepository repository{database};
    repository.add(validProfile());

    EXPECT_THROW(repository.add(validProfile()), std::invalid_argument);
}

TEST(SqliteActivityProfileRepositoryTest, RejectsBuiltInIdsForModification) {
    SqliteDatabase database{":memory:"};
    SqliteActivityProfileRepository repository{database};
    auto profile = validProfile();
    profile.id = "picnic";

    EXPECT_THROW(repository.update(profile), std::invalid_argument);
    EXPECT_THROW(repository.remove("picnic"), std::invalid_argument);
}
