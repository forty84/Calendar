#include "daypick/domain/activity_profile.h"
#include "daypick/domain/user_settings.h"
#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/horoscope/i_horoscope_provider.h"
#include "daypick/infrastructure/repositories/sqlite_user_settings_repository.h"
#include "daypick/infrastructure/repositories/sqlite_activity_profile_repository.h"
#include "daypick/infrastructure/weather/i_weather_provider.h"
#include "daypick/services/horoscope_service.h"
#include "daypick/services/recommendation_service.h"
#include "daypick/services/settings_service.h"
#include "daypick/services/activity_profile_service.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <stdexcept>
#include <vector>

using daypick::domain::City;
using daypick::domain::DailyForecast;
using daypick::domain::WeatherForecast;
using daypick::infrastructure::IHoroscopeProvider;
using daypick::infrastructure::IWeatherProvider;
using daypick::services::HoroscopeService;
using daypick::services::IWeatherOutlookService;
using daypick::services::RecommendationService;
using daypick::services::SettingsService;
using daypick::services::WeatherService;

namespace {

std::string dateOffset(int offset) {
    const std::string today = HoroscopeService::currentDate();
    const std::chrono::year_month_day date{
        std::chrono::year{std::stoi(today.substr(0, 4))},
        std::chrono::month{static_cast<unsigned int>(std::stoi(today.substr(5, 2)))},
        std::chrono::day{static_cast<unsigned int>(std::stoi(today.substr(8, 2)))}
    };
    const std::chrono::year_month_day result{
        std::chrono::sys_days{date} + std::chrono::days{offset}
    };
    const auto twoDigits = [](unsigned int value) {
        return value < 10 ? "0" + std::to_string(value) : std::to_string(value);
    };
    return std::to_string(static_cast<int>(result.year())) + "-" +
        twoDigits(static_cast<unsigned int>(result.month())) + "-" +
        twoDigits(static_cast<unsigned int>(result.day()));
}

class FakeWeatherProvider final : public IWeatherProvider {
public:
    std::vector<City> searchCities(const std::string&, std::size_t limit) override {
        std::vector<City> cities{
            City{2643743, "London", "United Kingdom", "GB", "England",
                 51.5072, -0.1276, "Europe/London"}
        };
        if (cities.size() > limit) {
            cities.resize(limit);
        }
        return cities;
    }

    WeatherForecast getForecast(const City& city, int forecastDays) override {
        WeatherForecast result;
        result.city = city;
        for (int index = 0; index < forecastDays; ++index) {
            result.days.push_back(DailyForecast{
                dateOffset(index), 1, 20.0, 12.0, 0.0, 0.0, 5.0,
                dateOffset(index) + "T07:00", dateOffset(index) + "T18:00"
            });
        }
        return result;
    }
};

class FakeWeatherOutlookService final : public IWeatherOutlookService {
public:
    daypick::domain::WeatherOutlook getOutlook(
        const City& city, const std::string& fromDate, const std::string& toDate) override {
        ++calls;
        daypick::domain::WeatherOutlook result;
        result.city = city;
        result.fromDate = fromDate;
        result.toDate = toDate;

        const auto from = std::chrono::year_month_day{
            std::chrono::year{std::stoi(fromDate.substr(0, 4))},
            std::chrono::month{static_cast<unsigned int>(std::stoi(fromDate.substr(5, 2)))},
            std::chrono::day{static_cast<unsigned int>(std::stoi(fromDate.substr(8, 2)))}
        };
        const auto to = std::chrono::year_month_day{
            std::chrono::year{std::stoi(toDate.substr(0, 4))},
            std::chrono::month{static_cast<unsigned int>(std::stoi(toDate.substr(5, 2)))},
            std::chrono::day{static_cast<unsigned int>(std::stoi(toDate.substr(8, 2)))}
        };
        const auto count = (std::chrono::sys_days{to} - std::chrono::sys_days{from}).count();
        for (std::int64_t index = 0; index <= count; ++index) {
            const auto date = std::chrono::year_month_day{
                std::chrono::sys_days{from} + std::chrono::days{index}
            };
            const auto twoDigits = [](unsigned int value) {
                return value < 10 ? "0" + std::to_string(value) : std::to_string(value);
            };
            const std::string text = std::to_string(static_cast<int>(date.year())) + "-" +
                twoDigits(static_cast<unsigned int>(date.month())) + "-" +
                twoDigits(static_cast<unsigned int>(date.day()));

            daypick::domain::WeatherOutlookDay day;
            day.date = text;
            day.source = sourceToReturn;
            day.cloudCoverNightEstimate = cloudCoverNightEstimateToReturn;
            day.cloudCoverDailyMean = cloudCoverDailyMeanToReturn;
            day.cloudCoverIsApproximate = cloudCoverIsApproximateToReturn;
            day.cloudCoverDescription = cloudCoverDescriptionToReturn;
            if (!returnMissingValues) {
                if (overrideAllTemperatures) {
                    day.temperatureMean = allDaysTemperature;
                    day.precipitationProbabilityMax = 5.0;
                    day.precipitationSum = 0.0;
                    day.windSpeedMax = 5.0;
                    day.windSpeedMean = 5.0;
                } else if (index == 0) {
                    day.temperatureMean = 22.0;
                    day.precipitationProbabilityMax = 5.0;
                    day.precipitationSum = 0.0;
                    day.windSpeedMax = 5.0;
                    day.windSpeedMean = 5.0;
                } else {
                    day.temperatureMean = 38.0;
                    day.precipitationProbabilityMax = 95.0;
                    day.precipitationSum = 10.0;
                    day.windSpeedMax = 55.0;
                    day.windSpeedMean = 55.0;
                }
                if (sourceToReturn == daypick::domain::WeatherDataSource::HistoricalClimatology) {
                    day.historicalClimatology = daypick::domain::DailyHistoricalClimatology{};
                    day.historicalClimatology->wetDayFrequencyPercent = 25.0;
                }
            }
            result.days.push_back(std::move(day));
        }
        return result;
    }

    int calls{0};
    bool returnMissingValues{false};
    std::optional<double> cloudCoverNightEstimateToReturn;
    std::optional<double> cloudCoverDailyMeanToReturn;
    bool cloudCoverIsApproximateToReturn{false};
    std::string cloudCoverDescriptionToReturn;
    bool overrideAllTemperatures{false};
    double allDaysTemperature{22.0};
    daypick::domain::WeatherDataSource sourceToReturn{
        daypick::domain::WeatherDataSource::DetailedForecast
    };
};

class FakeHoroscopeProvider final : public IHoroscopeProvider {
public:
    daypick::domain::Horoscope getDailyHoroscope(
        const std::string& sign, const std::string& date,
        const std::string& language) override {
        ++calls;
        daypick::domain::Horoscope result;
        result.signId = sign;
        result.date = date;
        result.text = "Тестовый гороскоп.";
        result.provider = "TestProvider";
        result.language = language;
        return result;
    }

    int calls{0};
};

class RecommendationServiceTest : public ::testing::Test {
protected:
    daypick::infrastructure::SqliteDatabase database{":memory:"};
    daypick::infrastructure::SqliteUserSettingsRepository settingsRepository{database};
    SettingsService settingsService{settingsRepository};
    FakeWeatherProvider weatherProvider;
    WeatherService weatherService{weatherProvider};
    FakeWeatherOutlookService outlookService;
    FakeHoroscopeProvider horoscopeProvider;
    HoroscopeService horoscopeService{horoscopeProvider};
    daypick::infrastructure::SqliteActivityProfileRepository activityProfileRepository{database};
    daypick::services::ActivityProfileService activityProfileService{activityProfileRepository};
    RecommendationService recommendationService{
        weatherService, outlookService, settingsService, horoscopeService, &activityProfileService
    };

    void SetUp() override {
        settingsService.updateSettings(daypick::domain::UserSettings{
            "London", "scorpio", std::array<bool, 7>{true, true, true, true, true, true, true}
        });
    }
};

} // namespace

TEST(ActivityProfileTest, FindsAllSupportedActivities) {
    EXPECT_NE(daypick::domain::findActivityProfile("picnic"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("walk"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("cycling"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("running"), nullptr);
    EXPECT_NE(daypick::domain::findActivityProfile("outdoor_meeting"), nullptr);
    EXPECT_EQ(daypick::domain::findActivityProfile("unknown"), nullptr);
}

TEST_F(RecommendationServiceTest, RanksDatesAndAddsHoroscopeOnlyToTopCandidates) {
    const daypick::domain::RecommendationRequest request{
        "picnic", dateOffset(1), dateOffset(2), 2
    };

    const auto result = recommendationService.recommend(request);

    ASSERT_EQ(result.recommendations.size(), 2U);
    EXPECT_EQ(result.activity, "picnic");
    EXPECT_EQ(result.recommendations.front().date, dateOffset(1));
    EXPECT_GT(result.recommendations.front().score.value(),
              result.recommendations.back().score.value());
    EXPECT_TRUE(result.recommendations.front().preferredWeekday);
    ASSERT_TRUE(result.recommendations.front().meetsHardWeatherLimits.has_value());
    EXPECT_TRUE(*result.recommendations.front().meetsHardWeatherLimits);
    ASSERT_TRUE(result.recommendations.back().meetsHardWeatherLimits.has_value());
    EXPECT_FALSE(*result.recommendations.back().meetsHardWeatherLimits);
    ASSERT_TRUE(result.hasDatesMeetingHardLimits.has_value());
    EXPECT_TRUE(*result.hasDatesMeetingHardLimits);
    ASSERT_TRUE(result.recommendations.front().horoscope.has_value());
    EXPECT_EQ(horoscopeProvider.calls, 2);
    EXPECT_EQ(outlookService.calls, 1);
}

TEST_F(RecommendationServiceTest, LeavesScoreEmptyWhenWeatherValuesAreMissing) {
    outlookService.returnMissingValues = true;
    const auto result = recommendationService.recommend({
        "walk", dateOffset(1), dateOffset(1), 1
    });

    ASSERT_EQ(result.recommendations.size(), 1U);
    EXPECT_FALSE(result.recommendations.front().weatherScore.has_value());
    EXPECT_FALSE(result.recommendations.front().score.has_value());
    EXPECT_FALSE(result.recommendations.front().meetsHardWeatherLimits.has_value());
    EXPECT_FALSE(result.hasDatesMeetingHardLimits.has_value());
    EXPECT_FALSE(result.recommendations.front().warnings.empty());
}

TEST_F(RecommendationServiceTest, ReportsWhenNoDatesMeetHardWeatherLimits) {
    outlookService.overrideAllTemperatures = true;
    outlookService.allDaysTemperature = -5.0;

    const auto result = recommendationService.recommend({
        "picnic", dateOffset(1), dateOffset(2), 2
    });

    ASSERT_EQ(result.recommendations.size(), 2U);
    ASSERT_TRUE(result.hasDatesMeetingHardLimits.has_value());
    EXPECT_FALSE(*result.hasDatesMeetingHardLimits);
    for (const auto& recommendation : result.recommendations) {
        ASSERT_TRUE(recommendation.meetsHardWeatherLimits.has_value());
        EXPECT_FALSE(*recommendation.meetsHardWeatherLimits);
        EXPECT_NE(std::find_if(recommendation.warnings.begin(), recommendation.warnings.end(),
            [](const std::string& warning) {
                return warning.find("минимального погодного порога") != std::string::npos;
            }), recommendation.warnings.end());
    }
    EXPECT_NE(std::find_if(result.warnings.begin(), result.warnings.end(),
        [](const std::string& warning) {
            return warning.find("нет дат, прошедших жёсткие погодные ограничения") != std::string::npos;
        }), result.warnings.end());
}

TEST_F(RecommendationServiceTest, RejectsUnsupportedActivity) {
    EXPECT_THROW(static_cast<void>(recommendationService.recommend({
        "swimming", dateOffset(1), dateOffset(2), 5
    })), std::invalid_argument);
}

TEST_F(RecommendationServiceTest, RejectsPeriodsLongerThan366Days) {
    EXPECT_THROW(static_cast<void>(recommendationService.recommend({
        "walk", dateOffset(1), dateOffset(367), 5
    })), std::invalid_argument);
}

TEST_F(RecommendationServiceTest, DoesNotRequireHoroscopeToCalculateWeatherRecommendations) {
    settingsService.updateSettings(daypick::domain::UserSettings{
        "London", "", std::array<bool, 7>{true, true, true, true, true, true, true}
    });

    const auto result = recommendationService.recommend({
        "walk", dateOffset(1), dateOffset(1), 1
    });

    ASSERT_EQ(result.recommendations.size(), 1U);
    EXPECT_TRUE(result.recommendations.front().score.has_value());
    EXPECT_FALSE(result.recommendations.front().horoscope.has_value());
    EXPECT_EQ(horoscopeProvider.calls, 0);
}

TEST_F(RecommendationServiceTest, UsesSmallerWeatherWeightsForLongerRangeSources) {
    outlookService.sourceToReturn = daypick::domain::WeatherDataSource::SeasonalForecast;
    auto result = recommendationService.recommend({
        "walk", dateOffset(20), dateOffset(20), 1
    });
    ASSERT_EQ(result.recommendations.size(), 1U);
    EXPECT_EQ(result.recommendations.front().weatherWeightPercent, 70);
    EXPECT_EQ(result.recommendations.front().weekdayWeightPercent, 30);
    EXPECT_FALSE(result.recommendations.front().warnings.empty());

    outlookService.sourceToReturn = daypick::domain::WeatherDataSource::ClimateProjection;
    result = recommendationService.recommend({
        "walk", dateOffset(220), dateOffset(220), 1
    });
    ASSERT_EQ(result.recommendations.size(), 1U);
    EXPECT_EQ(result.recommendations.front().weatherWeightPercent, 60);

    outlookService.sourceToReturn = daypick::domain::WeatherDataSource::HistoricalClimatology;
    result = recommendationService.recommend({
        "walk", dateOffset(300), dateOffset(300), 1
    });
    ASSERT_EQ(result.recommendations.size(), 1U);
    EXPECT_EQ(result.recommendations.front().weatherWeightPercent, 50);
}

TEST_F(RecommendationServiceTest, LabelsHistoricalWetDayFrequencyAsHistoricalFrequency) {
    outlookService.sourceToReturn = daypick::domain::WeatherDataSource::HistoricalClimatology;
    const auto result = recommendationService.recommend({
        "picnic", dateOffset(300), dateOffset(300), 1
    });

    ASSERT_EQ(result.recommendations.size(), 1U);
    const auto& factors = result.recommendations.front().factors;
    const auto precipitation = std::find_if(factors.begin(), factors.end(),
        [](const auto& factor) { return factor.id == "precipitation"; });
    ASSERT_NE(precipitation, factors.end());
    EXPECT_EQ(precipitation->unit, "% исторических влажных дней");
    ASSERT_TRUE(precipitation->score.has_value());
    EXPECT_DOUBLE_EQ(*precipitation->score, 75.0);
}


TEST_F(RecommendationServiceTest, UsesOnlyTheCriteriaEnabledForABuiltInActivity) {
    outlookService.cloudCoverNightEstimateToReturn = 95.0;

    const auto result = recommendationService.recommend({
        "picnic", dateOffset(1), dateOffset(1), 1
    });

    ASSERT_EQ(result.recommendations.size(), 1U);
    const auto& factors = result.recommendations.front().factors;
    EXPECT_EQ(factors.size(), 3U);
    EXPECT_TRUE(std::none_of(factors.begin(), factors.end(), [](const auto& factor) {
        return factor.id == "cloud_cover";
    }));
}

TEST_F(RecommendationServiceTest, ScoresCloudCoverForAUserCreatedActivity) {
    auto profile = daypick::domain::makeEmptyCustomActivityProfile();
    profile.nameRu = "Наблюдение";
    auto cloud = std::find_if(profile.criteria.begin(), profile.criteria.end(),
        [](const auto& criterion) { return criterion.id == "cloud_cover"; });
    ASSERT_NE(cloud, profile.criteria.end());
    cloud->enabled = true;
    cloud->weight = 1.0;
    cloud->comfortMax = 20.0;
    cloud->hardMax = 80.0;
    const auto created = activityProfileService.createCustomProfile(profile);
    outlookService.cloudCoverNightEstimateToReturn = 10.0;

    const auto result = recommendationService.recommend({
        created.id, dateOffset(1), dateOffset(1), 1
    });

    ASSERT_EQ(result.recommendations.size(), 1U);
    const auto& recommendation = result.recommendations.front();
    ASSERT_EQ(recommendation.factors.size(), 1U);
    EXPECT_EQ(recommendation.factors.front().id, "cloud_cover");
    ASSERT_TRUE(recommendation.factors.front().score.has_value());
    EXPECT_DOUBLE_EQ(*recommendation.factors.front().score, 100.0);
    EXPECT_TRUE(recommendation.meetsHardWeatherLimits.value());
}

TEST_F(RecommendationServiceTest, TreatsSeasonalEveningCloudCoverAsApproximate) {
    auto profile = daypick::domain::makeEmptyCustomActivityProfile();
    profile.nameRu = "Наблюдение";
    auto cloud = std::find_if(profile.criteria.begin(), profile.criteria.end(),
        [](const auto& criterion) { return criterion.id == "cloud_cover"; });
    ASSERT_NE(cloud, profile.criteria.end());
    cloud->enabled = true;
    cloud->weight = 1.0;
    cloud->comfortMax = 20.0;
    cloud->hardMax = 80.0;
    const auto created = activityProfileService.createCustomProfile(profile);

    outlookService.sourceToReturn = daypick::domain::WeatherDataSource::SeasonalForecast;
    outlookService.cloudCoverNightEstimateToReturn = 90.0;
    outlookService.cloudCoverIsApproximateToReturn = true;
    outlookService.cloudCoverDescriptionToReturn =
        "Приближённый сезонный срез около 18:00.";

    const auto result = recommendationService.recommend({
        created.id, dateOffset(20), dateOffset(20), 1
    });

    ASSERT_EQ(result.recommendations.size(), 1U);
    const auto& recommendation = result.recommendations.front();
    ASSERT_EQ(recommendation.factors.size(), 1U);
    ASSERT_TRUE(recommendation.factors.front().score.has_value());
    EXPECT_DOUBLE_EQ(*recommendation.factors.front().score, 0.0);
    EXPECT_FALSE(recommendation.meetsHardWeatherLimits.has_value());
    EXPECT_TRUE(std::any_of(recommendation.warnings.begin(), recommendation.warnings.end(),
        [](const std::string& warning) {
            return warning.find("одному сезонному срезу") != std::string::npos;
        }));
}

TEST_F(RecommendationServiceTest, DoesNotUseDailyClimateCloudCoverAsNightCloudCover) {
    auto profile = daypick::domain::makeEmptyCustomActivityProfile();
    profile.nameRu = "Наблюдение";
    auto cloud = std::find_if(profile.criteria.begin(), profile.criteria.end(),
        [](const auto& criterion) { return criterion.id == "cloud_cover"; });
    ASSERT_NE(cloud, profile.criteria.end());
    cloud->enabled = true;
    cloud->weight = 1.0;
    cloud->comfortMax = 20.0;
    cloud->hardMax = 80.0;
    const auto created = activityProfileService.createCustomProfile(profile);
    outlookService.sourceToReturn = daypick::domain::WeatherDataSource::ClimateProjection;
    outlookService.cloudCoverDailyMeanToReturn = 15.0;

    const auto result = recommendationService.recommend({
        created.id, dateOffset(1), dateOffset(1), 1
    });

    ASSERT_EQ(result.recommendations.size(), 1U);
    const auto& recommendation = result.recommendations.front();
    EXPECT_FALSE(recommendation.meetsHardWeatherLimits.has_value());
    EXPECT_FALSE(recommendation.factors.front().score.has_value());
    EXPECT_NE(recommendation.factors.front().explanation.find("Среднесуточная облачность"),
              std::string::npos);
}
