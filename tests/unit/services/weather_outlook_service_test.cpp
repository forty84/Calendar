#include "daypick/services/weather_outlook_service.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using daypick::domain::City;
using daypick::domain::ClimateModelDailyValues;
using daypick::domain::DailyHistoricalClimatology;
using daypick::domain::HistoricalWeatherClimatology;
using daypick::domain::ClimateWeatherProjection;
using daypick::domain::DailyClimateProjection;
using daypick::domain::DailyForecast;
using daypick::domain::DailyWeatherOutlook;
using daypick::domain::SeasonalModelPeriod;
using daypick::domain::SeasonalWeatherOutlook;
using daypick::domain::WeatherDataSource;
using daypick::domain::WeatherForecast;
using daypick::infrastructure::IClimateWeatherProvider;
using daypick::infrastructure::IHistoricalClimateProvider;
using daypick::infrastructure::ISeasonalWeatherProvider;
using daypick::infrastructure::IWeatherProvider;
using daypick::services::WeatherOutlookService;
using daypick::services::WeatherService;

namespace {

std::string formatDate(std::chrono::sys_days value) {
    const std::chrono::year_month_day date{value};
    char buffer[11]{};
    std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u",
                  static_cast<int>(date.year()),
                  static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()));
    return buffer;
}

class FakeWeatherProvider final : public IWeatherProvider {
public:
    explicit FakeWeatherProvider(std::string firstDate = "2026-11-30")
        : firstDate_(std::move(firstDate)) {}

    std::vector<City> searchCities(const std::string&, std::size_t) override {
        return {};
    }

    WeatherForecast getForecast(const City& city, int forecastDays) override {
        ++calls;
        lastRequestedDays = forecastDays;

        WeatherForecast result;
        result.city = city;
        result.current.time = firstDate_ + "T09:00";
        result.current.weatherCode = 1;
        result.current.isDay = true;
        result.current.temperature = 8.0;
        result.days.reserve(static_cast<std::size_t>(forecastDays));

        const int year = std::stoi(firstDate_.substr(0, 4));
        const unsigned month = static_cast<unsigned>(std::stoi(firstDate_.substr(5, 2)));
        const unsigned day = static_cast<unsigned>(std::stoi(firstDate_.substr(8, 2)));
        const std::chrono::sys_days start{
            std::chrono::year{year} / std::chrono::month{month} / std::chrono::day{day}
        };

        for (int index = 0; index < forecastDays; ++index) {
            DailyForecast forecastDay;
            forecastDay.date = formatDate(start + std::chrono::days{index});
            forecastDay.weatherCode = 1;
            forecastDay.temperatureMin = 5.0;
            forecastDay.temperatureMax = 11.0;
            forecastDay.precipitationProbabilityMax = 10.0;
            forecastDay.precipitationSum = 0.0;
            forecastDay.windSpeedMax = 7.0;
            forecastDay.cloudCoverNightMean = 20.0;
            forecastDay.sunrise = forecastDay.date + "T07:00";
            forecastDay.sunset = forecastDay.date + "T16:00";
            result.days.push_back(std::move(forecastDay));
        }
        return result;
    }

    int calls{0};
    int lastRequestedDays{0};

private:
    std::string firstDate_;
};

class FakeSeasonalWeatherProvider final : public ISeasonalWeatherProvider {
public:
    SeasonalWeatherOutlook getSeasonalOutlook(const City& city, int forecastDays) override {
        ++calls;
        lastRequestedDays = forecastDays;

        SeasonalWeatherOutlook result;
        result.city = city;
        result.timezone = city.timezone;
        result.gridLatitude = city.latitude;
        result.gridLongitude = city.longitude;
        result.days.reserve(static_cast<std::size_t>(forecastDays));

        const std::chrono::sys_days start{
            std::chrono::year{2026} / std::chrono::month{11} / std::chrono::day{30}
        };
        for (int index = 0; index < forecastDays; ++index) {
            DailyWeatherOutlook day;
            day.date = formatDate(start + std::chrono::days{index});
            day.weatherCode = 2;
            day.temperatureMin = 4.0;
            day.temperatureMean = 8.0;
            day.temperatureMax = 12.0;
            day.precipitationSum = 0.5;
            day.windSpeedMean = 8.0;
            day.cloudCoverEveningSample = 30.0;
            day.modelPeriod = index < 46 ? SeasonalModelPeriod::Ec46
                                         : SeasonalModelPeriod::Seas5;
            if (index == forecastDays - 1 && leaveLastDayEmpty) {
                day.weatherCode.reset();
                day.temperatureMin.reset();
                day.temperatureMean.reset();
                day.temperatureMax.reset();
                day.precipitationSum.reset();
                day.windSpeedMean.reset();
                day.cloudCoverEveningSample.reset();
            }
            result.days.push_back(std::move(day));
        }
        return result;
    }

    int calls{0};
    int lastRequestedDays{0};
    bool leaveLastDayEmpty{false};
};

class FakeClimateWeatherProvider final : public IClimateWeatherProvider {
public:
    ClimateWeatherProjection getClimateProjection(
        const City& city, const std::string& fromDate, const std::string& toDate) override {
        ++calls;
        lastFromDate = fromDate;
        lastToDate = toDate;

        ClimateWeatherProjection result;
        result.city = city;
        result.timezone = city.timezone;
        result.gridLatitude = city.latitude;
        result.gridLongitude = city.longitude;
        result.fromDate = fromDate;
        result.toDate = toDate;
        result.requestedModels = {"EC_Earth3P_HR", "MRI_AGCM3_2_S"};

        const int year = std::stoi(fromDate.substr(0, 4));
        const unsigned month = static_cast<unsigned>(std::stoi(fromDate.substr(5, 2)));
        const unsigned day = static_cast<unsigned>(std::stoi(fromDate.substr(8, 2)));
        const std::chrono::sys_days start{
            std::chrono::year{year} / std::chrono::month{month} / std::chrono::day{day}
        };
        const int dayCount = static_cast<int>((
            std::chrono::sys_days{
                std::chrono::year{std::stoi(toDate.substr(0, 4))} /
                std::chrono::month{static_cast<unsigned>(std::stoi(toDate.substr(5, 2)))} /
                std::chrono::day{static_cast<unsigned>(std::stoi(toDate.substr(8, 2)))}
            } - start).count()) + 1;

        for (int index = 0; index < dayCount; ++index) {
            DailyClimateProjection dayProjection;
            dayProjection.date = formatDate(start + std::chrono::days{index});

            ClimateModelDailyValues firstModel;
            firstModel.model = "EC_Earth3P_HR";
            firstModel.temperatureMin = 14.0;
            firstModel.temperatureMean = 18.0;
            firstModel.temperatureMax = 22.0;
            firstModel.precipitationSum = 1.0;
            firstModel.windSpeedMean = 10.0;
            firstModel.cloudCoverMean = 35.0;

            ClimateModelDailyValues secondModel;
            secondModel.model = "MRI_AGCM3_2_S";
            secondModel.temperatureMin = 16.0;
            secondModel.temperatureMean = 22.0;
            secondModel.temperatureMax = 26.0;
            secondModel.precipitationSum = 3.0;
            secondModel.windSpeedMean = 20.0;
            secondModel.cloudCoverMean = 45.0;

            if (leaveLastDayEmpty && index == dayCount - 1) {
                firstModel.temperatureMin.reset();
                firstModel.temperatureMean.reset();
                firstModel.temperatureMax.reset();
                firstModel.precipitationSum.reset();
                firstModel.windSpeedMean.reset();
                firstModel.cloudCoverMean.reset();
                secondModel.temperatureMin.reset();
                secondModel.temperatureMean.reset();
                secondModel.temperatureMax.reset();
                secondModel.precipitationSum.reset();
                secondModel.windSpeedMean.reset();
                secondModel.cloudCoverMean.reset();
            }

            dayProjection.models.push_back(std::move(firstModel));
            dayProjection.models.push_back(std::move(secondModel));
            result.days.push_back(std::move(dayProjection));
        }
        return result;
    }

    int calls{0};
    std::string lastFromDate;
    std::string lastToDate;
    bool leaveLastDayEmpty{false};
};

class FakeHistoricalClimateProvider final : public IHistoricalClimateProvider {
public:
    HistoricalWeatherClimatology getClimatology(const City& city) override {
        ++calls;
        HistoricalWeatherClimatology result;
        result.city = city;
        result.timezone = city.timezone;
        result.gridLatitude = city.latitude;
        result.gridLongitude = city.longitude;

        DailyHistoricalClimatology january;
        january.monthDay = "01-01";
        january.sampleCount = 30;
        january.temperatureMinSampleCount = 30;
        january.temperatureMeanSampleCount = 30;
        january.temperatureMaxSampleCount = 30;
        january.precipitationSampleCount = 30;
        january.windSpeedSampleCount = 30;
        january.weatherCodeSampleCount = 30;
        january.commonWeatherCode = 3;
        january.temperatureMinAverage = 2.0;
        january.temperatureMeanAverage = 5.0;
        january.temperatureMaxAverage = 8.0;
        january.temperatureMeanObservedMin = -2.0;
        january.temperatureMeanObservedMax = 11.0;
        january.precipitationAverage = 1.5;
        january.wetDayFrequencyPercent = 40.0;
        january.windSpeedMeanAverage = 14.0;
        january.cloudCoverNightSampleCount = 30;
        january.cloudCoverNightMeanAverage = 18.0;
        result.days.push_back(january);

        DailyHistoricalClimatology august;
        august.monthDay = "08-01";
        august.sampleCount = 30;
        august.temperatureMinSampleCount = 30;
        august.temperatureMeanSampleCount = 30;
        august.temperatureMaxSampleCount = 30;
        august.precipitationSampleCount = 30;
        august.windSpeedSampleCount = 30;
        august.weatherCodeSampleCount = 30;
        august.commonWeatherCode = 1;
        august.temperatureMinAverage = 13.9;
        august.temperatureMeanAverage = 18.39;
        august.temperatureMaxAverage = 22.66;
        august.temperatureMeanObservedMin = 15.1;
        august.temperatureMeanObservedMax = 24.3;
        august.precipitationAverage = 1.62;
        august.wetDayFrequencyPercent = 30.0;
        august.windSpeedMeanAverage = 11.82;
        august.cloudCoverNightSampleCount = 30;
        august.cloudCoverNightMeanAverage = 22.0;
        result.days.push_back(august);
        return result;
    }

    int calls{0};
};

class WeatherOutlookServiceTest : public ::testing::Test {
protected:
    const City london{2643743, "London", "United Kingdom", "GB", "England",
                      51.5072, -0.1276, "Europe/London"};
    FakeWeatherProvider weatherProvider;
    WeatherService weatherService{weatherProvider};
    FakeSeasonalWeatherProvider seasonalProvider;
    FakeClimateWeatherProvider climateProvider;
    FakeHistoricalClimateProvider historicalProvider;
    WeatherOutlookService outlookService{
        weatherService, seasonalProvider, climateProvider, historicalProvider};
};

} // namespace

TEST_F(WeatherOutlookServiceTest, UsesDetailedForecastForDatesWithinSixteenDays) {
    const auto result = outlookService.getOutlook(london, "2026-12-02", "2026-12-05");

    ASSERT_EQ(result.days.size(), 4U);
    EXPECT_EQ(result.days.front().date, "2026-12-02");
    EXPECT_EQ(result.days.back().date, "2026-12-05");
    EXPECT_EQ(result.days.front().source, WeatherDataSource::DetailedForecast);
    EXPECT_DOUBLE_EQ(*result.days.front().temperatureMax, 11.0);
    EXPECT_DOUBLE_EQ(*result.days.front().precipitationProbabilityMax, 10.0);
    ASSERT_TRUE(result.days.front().cloudCoverNightEstimate.has_value());
    EXPECT_DOUBLE_EQ(*result.days.front().cloudCoverNightEstimate, 20.0);
    EXPECT_NE(result.days.front().cloudCoverDescription.find("заката"), std::string::npos);
    EXPECT_FALSE(result.days.front().cloudCoverIsApproximate);
    EXPECT_FALSE(result.days.front().seasonalModelPeriod.has_value());
    EXPECT_EQ(seasonalProvider.calls, 0);
}

TEST_F(WeatherOutlookServiceTest, CombinesDetailedAndSeasonalDataAtForecastBoundary) {
    const auto result = outlookService.getOutlook(london, "2026-12-14", "2026-12-18");

    ASSERT_EQ(result.days.size(), 5U);
    EXPECT_EQ(result.days[0].source, WeatherDataSource::DetailedForecast);
    EXPECT_EQ(result.days[1].source, WeatherDataSource::DetailedForecast);
    EXPECT_EQ(result.days[2].source, WeatherDataSource::SeasonalForecast);
    EXPECT_EQ(result.days[3].source, WeatherDataSource::SeasonalForecast);
    EXPECT_EQ(result.days[4].source, WeatherDataSource::SeasonalForecast);
    EXPECT_TRUE(result.days[2].seasonalModelPeriod.has_value());
    EXPECT_EQ(*result.days[2].seasonalModelPeriod, SeasonalModelPeriod::Ec46);
    ASSERT_TRUE(result.days[2].cloudCoverNightEstimate.has_value());
    EXPECT_DOUBLE_EQ(*result.days[2].cloudCoverNightEstimate, 30.0);
    EXPECT_NE(result.days[2].cloudCoverDescription.find("18:00"), std::string::npos);
    EXPECT_TRUE(result.days[2].cloudCoverIsApproximate);
    EXPECT_EQ(seasonalProvider.calls, 1);
    EXPECT_EQ(seasonalProvider.lastRequestedDays, 217);
}

TEST_F(WeatherOutlookServiceTest, MarksSeasonalCloudCoverAsApproximateAndValid) {
    const auto result = outlookService.getOutlook(london, "2026-12-20", "2026-12-20");

    ASSERT_EQ(result.days.size(), 1U);
    const auto& day = result.days.front();
    EXPECT_EQ(day.source, WeatherDataSource::SeasonalForecast);
    EXPECT_TRUE(day.cloudCoverNightEstimate.has_value());
    EXPECT_TRUE(day.cloudCoverIsApproximate);
    EXPECT_TRUE(day.isValid());
}

TEST_F(WeatherOutlookServiceTest, CachesSeasonalOutlookBetweenRequests) {
    static_cast<void>(outlookService.getOutlook(london, "2026-12-20", "2026-12-21"));
    static_cast<void>(outlookService.getOutlook(london, "2026-12-22", "2026-12-23"));

    EXPECT_EQ(seasonalProvider.calls, 1);
    EXPECT_EQ(weatherProvider.calls, 1);
}

TEST_F(WeatherOutlookServiceTest, PreservesSeasonalDatesWithoutModelValues) {
    seasonalProvider.leaveLastDayEmpty = true;
    // The fake seasonal provider leaves only its final (217th) day without
    // measurements. Request that exact date instead of an earlier date.
    const auto result = outlookService.getOutlook(london, "2027-07-04", "2027-07-04");

    ASSERT_EQ(result.days.size(), 1U);
    EXPECT_EQ(result.days.front().date, "2027-07-04");
    EXPECT_TRUE(result.days.front().isValid());
    EXPECT_FALSE(result.days.front().hasData());
    EXPECT_FALSE(result.days.front().temperatureMean.has_value());
}

TEST_F(WeatherOutlookServiceTest, RejectsInvalidDateAndReversedRange) {
    EXPECT_THROW(static_cast<void>(outlookService.getOutlook(
                     london, "2026-02-30", "2026-03-01")), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(outlookService.getOutlook(
                     london, "2026-12-05", "2026-12-01")), std::invalid_argument);
}

TEST_F(WeatherOutlookServiceTest, RejectsDatesBeforeTheCurrentForecast) {
    EXPECT_THROW(static_cast<void>(outlookService.getOutlook(
                     london, "2026-11-29", "2026-12-01")), std::invalid_argument);
}

TEST_F(WeatherOutlookServiceTest, UsesClimateProjectionAfterSeasonalHorizon) {
    const auto result = outlookService.getOutlook(london, "2027-07-05", "2027-07-05");

    ASSERT_EQ(result.days.size(), 1U);
    const auto& day = result.days.front();
    EXPECT_EQ(day.source, WeatherDataSource::ClimateProjection);
    ASSERT_TRUE(day.temperatureMean.has_value());
    EXPECT_DOUBLE_EQ(*day.temperatureMean, 20.0);
    ASSERT_TRUE(day.precipitationSum.has_value());
    EXPECT_DOUBLE_EQ(*day.precipitationSum, 2.0);
    ASSERT_TRUE(day.windSpeedMean.has_value());
    EXPECT_DOUBLE_EQ(*day.windSpeedMean, 15.0);
    ASSERT_EQ(day.climateModels.size(), 2U);
    ASSERT_TRUE(day.cloudCoverDailyMean.has_value());
    EXPECT_DOUBLE_EQ(*day.cloudCoverDailyMean, 40.0);
    EXPECT_FALSE(day.cloudCoverNightEstimate.has_value());
    EXPECT_FALSE(day.cloudCoverIsApproximate);
    EXPECT_NE(day.cloudCoverDescription.find("не используется"), std::string::npos);
    EXPECT_EQ(climateProvider.calls, 1);
    EXPECT_EQ(climateProvider.lastFromDate, "2027-07-05");
    EXPECT_EQ(climateProvider.lastToDate, "2027-07-05");
    EXPECT_EQ(seasonalProvider.calls, 0);
}

TEST_F(WeatherOutlookServiceTest, CombinesSeasonalAndClimateDataAcrossBoundary) {
    const auto result = outlookService.getOutlook(london, "2027-07-04", "2027-07-05");

    ASSERT_EQ(result.days.size(), 2U);
    EXPECT_EQ(result.days[0].source, WeatherDataSource::SeasonalForecast);
    EXPECT_EQ(result.days[1].source, WeatherDataSource::ClimateProjection);
    EXPECT_EQ(seasonalProvider.calls, 1);
    EXPECT_EQ(climateProvider.calls, 1);
    EXPECT_EQ(climateProvider.lastFromDate, "2027-07-05");
}

TEST_F(WeatherOutlookServiceTest, CachesClimateProjectionBetweenIdenticalRequests) {
    static_cast<void>(outlookService.getOutlook(london, "2027-07-05", "2027-07-06"));
    static_cast<void>(outlookService.getOutlook(london, "2027-07-05", "2027-07-06"));

    EXPECT_EQ(climateProvider.calls, 1);
}

TEST_F(WeatherOutlookServiceTest, PreservesClimateDatesWithoutModelValues) {
    climateProvider.leaveLastDayEmpty = true;
    const auto result = outlookService.getOutlook(london, "2027-07-05", "2027-07-05");

    ASSERT_EQ(result.days.size(), 1U);
    const auto& day = result.days.front();
    EXPECT_EQ(day.date, "2027-07-05");
    EXPECT_EQ(day.source, WeatherDataSource::ClimateProjection);
    EXPECT_TRUE(day.isValid());
    EXPECT_FALSE(day.hasData());
    EXPECT_FALSE(day.temperatureMean.has_value());
    EXPECT_EQ(day.climateModels.size(), 2U);
}

TEST_F(WeatherOutlookServiceTest, UsesClimateProjectionThroughTheLastDayOf2050) {
    const auto result = outlookService.getOutlook(london, "2050-12-31", "2050-12-31");

    ASSERT_EQ(result.days.size(), 1U);
    EXPECT_EQ(result.days.front().source, WeatherDataSource::ClimateProjection);
    EXPECT_EQ(climateProvider.calls, 1);
    EXPECT_EQ(climateProvider.lastFromDate, "2050-12-31");
    EXPECT_EQ(climateProvider.lastToDate, "2050-12-31");
    EXPECT_EQ(historicalProvider.calls, 0);
}

TEST_F(WeatherOutlookServiceTest, UsesHistoricalClimatologyAfterClimateProjectionHorizon) {
    const auto result = outlookService.getOutlook(london, "2051-08-01", "2051-08-01");

    ASSERT_EQ(result.days.size(), 1U);
    const auto& day = result.days.front();
    EXPECT_EQ(day.date, "2051-08-01");
    EXPECT_EQ(day.source, WeatherDataSource::HistoricalClimatology);
    ASSERT_TRUE(day.historicalClimatology.has_value());
    EXPECT_EQ(day.historicalClimatology->sampleCount, 30);
    ASSERT_TRUE(day.temperatureMean.has_value());
    EXPECT_DOUBLE_EQ(*day.temperatureMean, 18.39);
    ASSERT_TRUE(day.precipitationSum.has_value());
    EXPECT_DOUBLE_EQ(*day.precipitationSum, 1.62);
    ASSERT_TRUE(day.historicalClimatology->wetDayFrequencyPercent.has_value());
    EXPECT_DOUBLE_EQ(*day.historicalClimatology->wetDayFrequencyPercent, 30.0);
    ASSERT_TRUE(day.cloudCoverNightEstimate.has_value());
    EXPECT_DOUBLE_EQ(*day.cloudCoverNightEstimate, 22.0);
    EXPECT_NE(day.cloudCoverDescription.find("заката"), std::string::npos);
    EXPECT_FALSE(day.cloudCoverIsApproximate);
    EXPECT_EQ(historicalProvider.calls, 1);
    EXPECT_EQ(climateProvider.calls, 0);
}

TEST_F(WeatherOutlookServiceTest, CachesHistoricalClimatologyBetweenDifferentDates) {
    static_cast<void>(outlookService.getOutlook(london, "2051-08-01", "2051-08-01"));
    static_cast<void>(outlookService.getOutlook(london, "2051-01-01", "2051-01-01"));

    EXPECT_EQ(historicalProvider.calls, 1);
}

TEST_F(WeatherOutlookServiceTest, CombinesClimateAndHistoricalDataAcross2050Boundary) {
    const auto result = outlookService.getOutlook(london, "2050-12-31", "2051-01-01");

    ASSERT_EQ(result.days.size(), 2U);
    EXPECT_EQ(result.days[0].source, WeatherDataSource::ClimateProjection);
    EXPECT_EQ(result.days[1].source, WeatherDataSource::HistoricalClimatology);
    EXPECT_EQ(climateProvider.calls, 1);
    EXPECT_EQ(historicalProvider.calls, 1);
}
