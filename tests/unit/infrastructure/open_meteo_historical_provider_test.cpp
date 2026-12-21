#include "daypick/infrastructure/weather/open_meteo_historical_provider.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

using daypick::domain::City;
using daypick::infrastructure::HttpResponse;
using daypick::infrastructure::IHttpTransport;
using daypick::infrastructure::OpenMeteoHistoricalProvider;
using daypick::infrastructure::WeatherProviderError;

namespace {

class FakeHistoricalTransport final : public IHttpTransport {
public:
    HttpResponse get(const std::string& host, const std::string& path) override {
        ++calls;
        lastHost = host;
        lastPath = path;
        return response;
    }

    HttpResponse postJson(const std::string&, const std::string&,
                          const std::string&,
                          const daypick::infrastructure::HttpHeaders&) override {
        ADD_FAILURE() << "OpenMeteoHistoricalProvider must use GET";
        return {};
    }

    HttpResponse response{200, R"({
        "latitude": 51.5,
        "longitude": -0.25,
        "elevation": 16.0,
        "timezone": "Europe/London",
        "daily": {
            "time": ["1991-08-01", "1991-08-02", "1992-02-29", "1992-03-01", "1992-08-01", "1992-08-02"],
            "weather_code": [1, 61, 3, 3, 61, 1],
            "temperature_2m_mean": [15.1, 16.0, 4.0, 5.0, 24.3, 16.0],
            "temperature_2m_min": [13.9, 12.0, 1.0, 2.0, 13.9, 12.0],
            "temperature_2m_max": [19.7, 20.0, 7.0, 8.0, 25.6, 20.0],
            "precipitation_sum": [0.0, 2.0, 0.2, 0.0, 1.62, 0.0],
            "wind_speed_10m_mean": [11.5, 8.0, 15.0, 9.0, 12.1, 8.0],
            "sunset": ["1991-08-01T19:00", "1991-08-02T19:00", "1992-02-29T17:00", "1992-03-01T18:00", "1992-08-01T19:00", "1992-08-02T19:00"],
            "sunrise": ["1991-08-01T06:00", "1991-08-02T06:00", "1992-02-29T07:00", "1992-03-01T07:00", "1992-08-01T06:00", "1992-08-02T06:00"]
        },
        "hourly": {
            "time": ["1991-08-01T19:00", "1991-08-01T20:00", "1991-08-01T21:00", "1991-08-01T22:00", "1991-08-01T23:00", "1991-08-02T00:00", "1991-08-02T01:00", "1991-08-02T02:00", "1991-08-02T03:00", "1991-08-02T04:00", "1991-08-02T05:00", "1992-08-01T19:00", "1992-08-01T20:00", "1992-08-01T21:00", "1992-08-01T22:00", "1992-08-01T23:00", "1992-08-02T00:00", "1992-08-02T01:00", "1992-08-02T02:00", "1992-08-02T03:00", "1992-08-02T04:00", "1992-08-02T05:00"],
            "cloud_cover": [40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60]
        }
    })"};
    int calls{0};
    std::string lastHost;
    std::string lastPath;
};

const City kLondon{2643743, "London", "United Kingdom", "GB", "England",
                   51.5072, -0.1276, "Europe/London"};

} // namespace

TEST(OpenMeteoHistoricalProviderTest, RequestsFixedEra5BaselineAndBuildsCalendarDayNormals) {
    FakeHistoricalTransport transport;
    OpenMeteoHistoricalProvider provider(transport);

    const auto result = provider.getClimatology(kLondon);

    EXPECT_EQ(transport.calls, 1);
    EXPECT_EQ(transport.lastHost, "archive-api.open-meteo.com");
    EXPECT_NE(transport.lastPath.find("/v1/archive?"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("start_date=1991-01-01"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("end_date=2020-12-31"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("models=era5"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("temperature_2m_mean"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("hourly=cloud_cover"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("sunrise"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("sunset"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("timezone=Europe%2FLondon"), std::string::npos);

    EXPECT_EQ(result.city.name, "London");
    EXPECT_EQ(result.timezone, "Europe/London");
    EXPECT_DOUBLE_EQ(result.gridLatitude, 51.5);
    EXPECT_DOUBLE_EQ(result.gridLongitude, -0.25);
    EXPECT_EQ(result.baselineStartDate, "1991-01-01");
    EXPECT_EQ(result.baselineEndDate, "2020-12-31");

    const auto august = std::find_if(result.days.begin(), result.days.end(),
        [](const auto& day) { return day.monthDay == "08-01"; });
    ASSERT_NE(august, result.days.end());
    EXPECT_EQ(august->sampleCount, 2);
    ASSERT_TRUE(august->temperatureMeanAverage.has_value());
    EXPECT_DOUBLE_EQ(*august->temperatureMeanAverage, 19.7);
    ASSERT_TRUE(august->temperatureMeanObservedMin.has_value());
    EXPECT_DOUBLE_EQ(*august->temperatureMeanObservedMin, 15.1);
    ASSERT_TRUE(august->temperatureMeanObservedMax.has_value());
    EXPECT_DOUBLE_EQ(*august->temperatureMeanObservedMax, 24.3);
    ASSERT_TRUE(august->precipitationAverage.has_value());
    EXPECT_DOUBLE_EQ(*august->precipitationAverage, 0.81);
    ASSERT_TRUE(august->wetDayFrequencyPercent.has_value());
    EXPECT_DOUBLE_EQ(*august->wetDayFrequencyPercent, 50.0);
    ASSERT_TRUE(august->windSpeedMeanAverage.has_value());
    EXPECT_DOUBLE_EQ(*august->windSpeedMeanAverage, 11.8);
    EXPECT_EQ(august->cloudCoverNightSampleCount, 2);
    ASSERT_TRUE(august->cloudCoverNightMeanAverage.has_value());
    EXPECT_DOUBLE_EQ(*august->cloudCoverNightMeanAverage, 50.0);
}

TEST(OpenMeteoHistoricalProviderTest, KeepsLeapDayAsItsOwnCalendarDay) {
    FakeHistoricalTransport transport;
    OpenMeteoHistoricalProvider provider(transport);

    const auto result = provider.getClimatology(kLondon);
    const auto leapDay = std::find_if(result.days.begin(), result.days.end(),
        [](const auto& day) { return day.monthDay == "02-29"; });

    ASSERT_NE(leapDay, result.days.end());
    EXPECT_EQ(leapDay->sampleCount, 1);
    ASSERT_TRUE(leapDay->temperatureMeanAverage.has_value());
    EXPECT_DOUBLE_EQ(*leapDay->temperatureMeanAverage, 4.0);
}

TEST(OpenMeteoHistoricalProviderTest, TreatsRepeatedLocalHourlyTimestampAsUnknown) {
    FakeHistoricalTransport transport;
    transport.response.body = R"({
        "latitude":51.5,"longitude":-0.25,"timezone":"Europe/London",
        "daily": {
            "time":["1991-10-26","1991-10-27"],
            "weather_code":[1,1],
            "temperature_2m_mean":[10.0,10.0],
            "temperature_2m_min":[5.0,5.0],
            "temperature_2m_max":[15.0,15.0],
            "precipitation_sum":[0.0,0.0],
            "wind_speed_10m_mean":[5.0,5.0],
            "sunset":["1991-10-26T17:00","1991-10-27T17:00"],
            "sunrise":["1991-10-26T07:00","1991-10-27T07:00"]
        },
        "hourly": {
            "time":["1991-10-26T17:00","1991-10-26T18:00","1991-10-26T19:00",
                    "1991-10-26T20:00","1991-10-26T20:00","1991-10-26T21:00",
                    "1991-10-26T22:00","1991-10-26T23:00","1991-10-27T00:00",
                    "1991-10-27T01:00","1991-10-27T02:00","1991-10-27T03:00",
                    "1991-10-27T04:00","1991-10-27T05:00","1991-10-27T06:00"],
            "cloud_cover":[20,20,20,20,80,20,20,20,20,20,20,20,20,20,20]
        }
    })";
    OpenMeteoHistoricalProvider provider(transport);

    const auto result = provider.getClimatology(kLondon);
    const auto day = std::find_if(result.days.begin(), result.days.end(),
        [](const auto& value) { return value.monthDay == "10-26"; });

    ASSERT_NE(day, result.days.end());
    EXPECT_EQ(day->cloudCoverNightSampleCount, 0);
    EXPECT_FALSE(day->cloudCoverNightMeanAverage.has_value());
}

TEST(OpenMeteoHistoricalProviderTest, PreservesMissingHistoricalMeasurements) {
    FakeHistoricalTransport transport;
    transport.response.body = R"({
        "latitude": 51.5,
        "longitude": -0.25,
        "timezone": "Europe/London",
        "daily": {
            "time": ["1991-08-01"],
            "weather_code": [null],
            "temperature_2m_mean": [null],
            "temperature_2m_min": [null],
            "temperature_2m_max": [null],
            "precipitation_sum": [null],
            "wind_speed_10m_mean": [null],
            "sunrise": ["1991-08-01T06:00"],
            "sunset": ["1991-08-01T19:00"]
        },
        "hourly": {"time": [], "cloud_cover": []}
    })";
    OpenMeteoHistoricalProvider provider(transport);

    const auto result = provider.getClimatology(kLondon);

    ASSERT_EQ(result.days.size(), 1U);
    EXPECT_EQ(result.days.front().sampleCount, 1);
    EXPECT_FALSE(result.days.front().hasData());
    EXPECT_FALSE(result.days.front().temperatureMeanAverage.has_value());
    EXPECT_FALSE(result.days.front().precipitationAverage.has_value());
}

TEST(OpenMeteoHistoricalProviderTest, RejectsInvalidCityBeforeRequest) {
    FakeHistoricalTransport transport;
    OpenMeteoHistoricalProvider provider(transport);

    EXPECT_THROW(static_cast<void>(provider.getClimatology(City{})), std::invalid_argument);
    EXPECT_EQ(transport.calls, 0);
}

TEST(OpenMeteoHistoricalProviderTest, RejectsUpstreamHttpError) {
    FakeHistoricalTransport transport;
    transport.response.statusCode = 503;
    OpenMeteoHistoricalProvider provider(transport);

    EXPECT_THROW(static_cast<void>(provider.getClimatology(kLondon)), WeatherProviderError);
}

TEST(OpenMeteoHistoricalProviderTest, RejectsInvalidJson) {
    FakeHistoricalTransport transport;
    transport.response.body = "not-json";
    OpenMeteoHistoricalProvider provider(transport);

    EXPECT_THROW(static_cast<void>(provider.getClimatology(kLondon)), WeatherProviderError);
}
