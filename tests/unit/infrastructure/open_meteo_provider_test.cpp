#include "daypick/infrastructure/weather/open_meteo_provider.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>

using daypick::infrastructure::HttpResponse;
using daypick::infrastructure::IHttpTransport;
using daypick::infrastructure::OpenMeteoProvider;
using daypick::infrastructure::WeatherProviderError;
using daypick::domain::City;

class FakeHttpTransport final : public IHttpTransport {
public:
    HttpResponse get(const std::string& host, const std::string& path) override {
        ++calls;
        lastHost = host;
        lastPath = path;
        return response;
    }

    HttpResponse postJson(const std::string&, const std::string&,
                          const std::string&, const daypick::infrastructure::HttpHeaders&) override {
        ADD_FAILURE() << "OpenMeteoProvider must not use POST";
        return {};
    }

    HttpResponse response{200, R"({"results":[{"id":2643743,"name":"London","latitude":51.5072,"longitude":-0.1276,"country":"United Kingdom","country_code":"GB","admin1":"England","timezone":"Europe/London"}]})"};
    int calls{0};
    std::string lastHost;
    std::string lastPath;
};

class OpenMeteoProviderTest : public ::testing::Test {
protected:
    FakeHttpTransport transport;
    OpenMeteoProvider provider{transport};
};

TEST_F(OpenMeteoProviderTest, SearchesAndParsesCities) {
    const auto cities = provider.searchCities("London", 5);

    ASSERT_EQ(cities.size(), 1U);
    EXPECT_EQ(cities.front().id, 2643743);
    EXPECT_EQ(cities.front().displayName(), "London, England, United Kingdom");
    EXPECT_EQ(transport.lastHost, "geocoding-api.open-meteo.com");
    EXPECT_NE(transport.lastPath.find("name=London"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("language=ru"), std::string::npos);
}

TEST_F(OpenMeteoProviderTest, EncodesCitySearchQuery) {
    const auto cities = provider.searchCities("New York, United States", 3);

    ASSERT_EQ(cities.size(), 1U);
    EXPECT_NE(transport.lastPath.find("name=New%20York%2C%20United%20States"),
              std::string::npos);
}

TEST_F(OpenMeteoProviderTest, ReturnsEmptyWhenGeocodingHasNoResults) {
    transport.response.body = R"({"results":[]})";

    EXPECT_TRUE(provider.searchCities("Nowhere", 5).empty());
}

TEST_F(OpenMeteoProviderTest, DoesNotSendSingleCharacterSearch) {
    EXPECT_TRUE(provider.searchCities("L", 5).empty());
    EXPECT_EQ(transport.calls, 0);
}

TEST_F(OpenMeteoProviderTest, ParsesDailyForecastAndBuildsRussianDescription) {
    transport.response.body = R"({
        "current": {
            "time": "2026-12-01T09:00",
            "temperature_2m": 7.5,
            "apparent_temperature": 6.0,
            "is_day": 1,
            "precipitation": 0.0,
            "weather_code": 2,
            "wind_speed_10m": 8.0
        },
        "daily": {
            "time": ["2026-12-01", "2026-12-02"],
            "weather_code": [2, 61],
            "temperature_2m_max": [8.5, 7.0],
            "temperature_2m_min": [4.0, 3.0],
            "precipitation_probability_max": [20, 80],
            "precipitation_sum": [0.2, 3.5],
            "wind_speed_10m_max": [15.0, 22.0],
            "sunrise": ["2026-12-01T07:45", "2026-12-02T07:46"],
            "sunset": ["2026-12-01T16:00", "2026-12-02T16:00"]
        },
        "hourly": {
            "time": ["2026-12-01T16:00", "2026-12-01T17:00", "2026-12-01T18:00", "2026-12-01T19:00", "2026-12-01T20:00", "2026-12-01T21:00", "2026-12-01T22:00", "2026-12-01T23:00", "2026-12-02T00:00", "2026-12-02T01:00", "2026-12-02T02:00", "2026-12-02T03:00", "2026-12-02T04:00", "2026-12-02T05:00", "2026-12-02T06:00", "2026-12-02T07:00"],
            "cloud_cover": [10, 20, 30, 40, 50, 60, 70, 80, 90, 80, 70, 60, 50, 40, 30, 20]
        }
    })";

    const City city{2643743, "London", "United Kingdom", "GB", "England",
                    51.5072, -0.1276, "Europe/London"};
    const auto forecast = provider.getForecast(city, 2);

    ASSERT_EQ(forecast.days.size(), 2U);
    EXPECT_EQ(forecast.days[0].date, "2026-12-01");
    EXPECT_EQ(forecast.days[0].weatherCode, 2);
    EXPECT_TRUE(forecast.current.isValid());
    ASSERT_TRUE(forecast.current.temperature.has_value());
    EXPECT_DOUBLE_EQ(*forecast.current.temperature, 7.5);
    EXPECT_EQ(forecast.current.descriptionRu(), "Переменная облачность");
    ASSERT_TRUE(forecast.days[0].temperatureMax.has_value());
    EXPECT_DOUBLE_EQ(*forecast.days[0].temperatureMax, 8.5);
    EXPECT_EQ(forecast.days[0].descriptionRu(), "Переменная облачность");
    ASSERT_TRUE(forecast.days[0].cloudCoverNightMean.has_value());
    EXPECT_DOUBLE_EQ(*forecast.days[0].cloudCoverNightMean, 50.0);
    EXPECT_NE(transport.lastPath.find("hourly=cloud_cover"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("sunrise"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("sunset"), std::string::npos);
    EXPECT_EQ(transport.lastHost, "api.open-meteo.com");
    EXPECT_NE(transport.lastPath.find("timezone=Europe%2FLondon"), std::string::npos);
}


TEST_F(OpenMeteoProviderTest, KeepsNightCloudCoverUnknownWhenHourlySamplesAreIncomplete) {
    transport.response.body = R"({
        "current": {
            "time": "2026-12-01T09:00", "temperature_2m": 7.5,
            "apparent_temperature": 6.0, "is_day": 1, "precipitation": 0.0,
            "weather_code": 2, "wind_speed_10m": 8.0
        },
        "daily": {
            "time": ["2026-12-01", "2026-12-02"], "weather_code": [2, 2],
            "temperature_2m_max": [8.5, 8.5], "temperature_2m_min": [4.0, 4.0],
            "precipitation_probability_max": [20, 20], "precipitation_sum": [0.2, 0.2],
            "wind_speed_10m_max": [15.0, 15.0],
            "sunrise": ["2026-12-01T07:45", "2026-12-02T07:46"],
            "sunset": ["2026-12-01T16:00", "2026-12-02T16:00"]
        },
        "hourly": {
            "time": ["2026-12-01T16:00", "2026-12-01T17:00", "2026-12-01T18:00", "2026-12-01T19:00", "2026-12-01T20:00", "2026-12-01T22:00", "2026-12-01T23:00", "2026-12-02T00:00", "2026-12-02T01:00", "2026-12-02T02:00", "2026-12-02T03:00", "2026-12-02T04:00", "2026-12-02T05:00", "2026-12-02T06:00", "2026-12-02T07:00"],
            "cloud_cover": [25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39]
        }
    })";

    const City city{2643743, "London", "United Kingdom", "GB", "England",
                    51.5072, -0.1276, "Europe/London"};
    const auto forecast = provider.getForecast(city, 2);

    ASSERT_EQ(forecast.days.size(), 2U);
    EXPECT_FALSE(forecast.days.front().cloudCoverNightMean.has_value());
}

TEST_F(OpenMeteoProviderTest, TreatsRepeatedLocalHourlyTimestampAsUnknown) {
    transport.response.body = R"({
        "current": {"time":"2026-10-25T09:00","temperature_2m":8.0,
                    "apparent_temperature":7.0,"is_day":1,"precipitation":0.0,
                    "weather_code":2,"wind_speed_10m":8.0},
        "daily": {
            "time":["2026-10-25","2026-10-26"],
            "weather_code":[2,2],
            "temperature_2m_max":[10.0,10.0],
            "temperature_2m_min":[4.0,4.0],
            "precipitation_probability_max":[10,10],
            "precipitation_sum":[0.0,0.0],
            "wind_speed_10m_max":[10.0,10.0],
            "sunset":["2026-10-25T17:00","2026-10-26T17:00"],
            "sunrise":["2026-10-25T07:00","2026-10-26T07:00"]
        },
        "hourly": {
            "time":["2026-10-25T17:00","2026-10-25T18:00","2026-10-25T19:00",
                    "2026-10-25T20:00","2026-10-25T20:00","2026-10-25T21:00",
                    "2026-10-25T22:00","2026-10-25T23:00","2026-10-26T00:00",
                    "2026-10-26T01:00","2026-10-26T02:00","2026-10-26T03:00",
                    "2026-10-26T04:00","2026-10-26T05:00","2026-10-26T06:00"],
            "cloud_cover":[20,20,20,20,80,20,20,20,20,20,20,20,20,20,20]
        }
    })";

    const City city{2643743, "London", "United Kingdom", "GB", "England",
                    51.5072, -0.1276, "Europe/London"};
    const auto forecast = provider.getForecast(city, 2);

    ASSERT_EQ(forecast.days.size(), 2U);
    EXPECT_FALSE(forecast.days.front().cloudCoverNightMean.has_value());
}

TEST_F(OpenMeteoProviderTest, PreservesUnavailableDailyValuesAsEmpty) {
    transport.response.body = R"({
        "current": {
            "time": "2026-12-01T09:00",
            "temperature_2m": null,
            "apparent_temperature": null,
            "is_day": 1,
            "precipitation": null,
            "weather_code": 3,
            "wind_speed_10m": null
        },
        "daily": {
            "time": ["2026-12-01"],
            "weather_code": [3],
            "temperature_2m_max": [null],
            "temperature_2m_min": [null],
            "precipitation_probability_max": [null],
            "precipitation_sum": [null],
            "wind_speed_10m_max": [null],
            "sunrise": ["2026-12-01T07:45"],
            "sunset": ["2026-12-01T16:00"]
        }
    })";

    const City city{2643743, "London", "United Kingdom", "GB", "England",
                    51.5072, -0.1276, "Europe/London"};
    const auto forecast = provider.getForecast(city, 1);

    ASSERT_EQ(forecast.days.size(), 1U);
    EXPECT_FALSE(forecast.current.temperature.has_value());
    EXPECT_FALSE(forecast.days.front().temperatureMax.has_value());
    EXPECT_FALSE(forecast.days.front().precipitationSum.has_value());
}

TEST_F(OpenMeteoProviderTest, RejectsUpstreamHttpError) {
    transport.response.statusCode = 503;
    EXPECT_THROW(static_cast<void>(provider.searchCities("London", 5)), WeatherProviderError);
}

TEST_F(OpenMeteoProviderTest, RejectsInvalidJson) {
    transport.response.body = "not-json";
    EXPECT_THROW(static_cast<void>(provider.searchCities("London", 5)), WeatherProviderError);
}

TEST_F(OpenMeteoProviderTest, RejectsUpstreamApiErrorObject) {
    transport.response.body = R"({"error":true,"reason":"Invalid request"})";
    EXPECT_THROW(static_cast<void>(provider.searchCities("London", 5)), WeatherProviderError);
}

TEST_F(OpenMeteoProviderTest, RejectsForecastOutsideSupportedRange) {
    const City city{2643743, "London", "United Kingdom", "GB", "England",
                    51.5072, -0.1276, "Europe/London"};
    EXPECT_THROW(static_cast<void>(provider.getForecast(city, 17)), std::invalid_argument);
    EXPECT_EQ(transport.calls, 0);
}
