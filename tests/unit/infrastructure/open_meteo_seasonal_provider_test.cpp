#include "daypick/infrastructure/weather/open_meteo_seasonal_provider.h"

#include <gtest/gtest.h>

#include <chrono>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>

using daypick::domain::City;
using daypick::domain::SeasonalModelPeriod;
using daypick::infrastructure::HttpResponse;
using daypick::infrastructure::IHttpTransport;
using daypick::infrastructure::OpenMeteoSeasonalProvider;
using daypick::infrastructure::WeatherProviderError;

class FakeSeasonalHttpTransport final : public IHttpTransport {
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
        ADD_FAILURE() << "OpenMeteoSeasonalProvider must use GET";
        return {};
    }

    HttpResponse response{200, R"({
        "latitude": 51.569084,
        "longitude": 0.0,
        "elevation": 16.0,
        "timezone": "Europe/London",
        "daily": {
            "time": ["2026-11-30", "2026-12-01", "2027-07-04"],
            "weather_code": [51, 51, null],
            "temperature_2m_min": [6.3, 9.0, null],
            "temperature_2m_mean": [8.8, 10.2, null],
            "temperature_2m_max": [12.1, 12.4, null],
            "wind_speed_10m_mean": [15.5, 21.7, null]
        },
        "hourly": {
            "time": [
                "2026-11-30T00:00", "2026-11-30T06:00",
                "2026-11-30T12:00", "2026-11-30T18:00",
                "2026-12-01T00:00", "2026-12-01T06:00",
                "2026-12-01T12:00", "2026-12-01T18:00"
            ],
            "precipitation": [0.0, 0.0, 0.0, 0.1, 1.0, 0.3, 0.3, 1.1],
            "cloud_cover": [10, 20, 30, 40, 20, 30, 40, 50]
        }
    })"};
    int calls{0};
    std::string lastHost;
    std::string lastPath;
};

class OpenMeteoSeasonalProviderTest : public ::testing::Test {
protected:
    FakeSeasonalHttpTransport transport;
    OpenMeteoSeasonalProvider provider{transport};
    const City london{2643743, "London", "United Kingdom", "GB", "England",
                      51.5072, -0.1276, "Europe/London"};
};

TEST_F(OpenMeteoSeasonalProviderTest, RequestsSeasonalModelAndParsesDailyData) {
    const auto outlook = provider.getSeasonalOutlook(london, 3);

    EXPECT_EQ(transport.lastHost, "seasonal-api.open-meteo.com");
    EXPECT_NE(transport.lastPath.find("/v1/seasonal?"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("forecast_days=3"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("timezone=Europe%2FLondon"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("models=ecmwf_seasonal_ensemble_mean_seamless"),
              std::string::npos);
    EXPECT_NE(transport.lastPath.find("hourly=precipitation"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("cloud_cover"), std::string::npos);

    ASSERT_EQ(outlook.days.size(), 3U);
    EXPECT_EQ(outlook.city.id, london.id);
    EXPECT_DOUBLE_EQ(outlook.city.longitude, -0.1276);
    EXPECT_DOUBLE_EQ(outlook.gridLatitude, 51.569084);
    EXPECT_DOUBLE_EQ(outlook.gridLongitude, 0.0);
    EXPECT_EQ(outlook.timezone, "Europe/London");
    EXPECT_TRUE(outlook.isValid());

    EXPECT_EQ(outlook.days[0].date, "2026-11-30");
    EXPECT_EQ(outlook.days[0].weatherCode, 51);
    ASSERT_TRUE(outlook.days[0].temperatureMean.has_value());
    EXPECT_DOUBLE_EQ(*outlook.days[0].temperatureMean, 8.8);
    ASSERT_TRUE(outlook.days[0].precipitationSum.has_value());
    EXPECT_DOUBLE_EQ(*outlook.days[0].precipitationSum, 0.1);
    ASSERT_TRUE(outlook.days[0].cloudCoverEveningSample.has_value());
    EXPECT_DOUBLE_EQ(*outlook.days[0].cloudCoverEveningSample, 40.0);
    ASSERT_TRUE(outlook.days[1].cloudCoverEveningSample.has_value());
    EXPECT_DOUBLE_EQ(*outlook.days[1].cloudCoverEveningSample, 50.0);
    EXPECT_EQ(outlook.days[0].modelPeriod, SeasonalModelPeriod::Ec46);
}

TEST_F(OpenMeteoSeasonalProviderTest, SumsSixHourlyPrecipitationForEachDay) {
    const auto outlook = provider.getSeasonalOutlook(london, 3);

    ASSERT_TRUE(outlook.days[0].precipitationSum.has_value());
    ASSERT_TRUE(outlook.days[1].precipitationSum.has_value());
    EXPECT_DOUBLE_EQ(*outlook.days[0].precipitationSum, 0.1);
    EXPECT_DOUBLE_EQ(*outlook.days[1].precipitationSum, 2.7);
}

TEST_F(OpenMeteoSeasonalProviderTest, KeepsUnavailableValuesEmpty) {
    const auto outlook = provider.getSeasonalOutlook(london, 3);

    const auto& lastDay = outlook.days.back();
    EXPECT_FALSE(lastDay.weatherCode.has_value());
    EXPECT_FALSE(lastDay.temperatureMin.has_value());
    EXPECT_FALSE(lastDay.temperatureMean.has_value());
    EXPECT_FALSE(lastDay.temperatureMax.has_value());
    EXPECT_FALSE(lastDay.windSpeedMean.has_value());
    EXPECT_FALSE(lastDay.precipitationSum.has_value());
    EXPECT_FALSE(lastDay.hasData());
    EXPECT_TRUE(lastDay.isValid());
}


TEST_F(OpenMeteoSeasonalProviderTest, UsesEc46ForFirst46DaysAndSeas5Afterwards) {
    std::ostringstream dates;
    dates << '[';
    const std::chrono::sys_days start{
        std::chrono::year{2026} / std::chrono::month{11} / std::chrono::day{30}
    };
    for (int index = 0; index < 47; ++index) {
        if (index != 0) {
            dates << ',';
        }
        const std::chrono::year_month_day date{start + std::chrono::days{index}};
        dates << '"' << std::setfill('0') << std::setw(4)
              << static_cast<int>(date.year()) << '-'
              << std::setw(2) << static_cast<unsigned>(date.month()) << '-'
              << std::setw(2) << static_cast<unsigned>(date.day()) << '"';
    }
    dates << ']';

    transport.response.body = std::string(R"({
        "latitude": 51.5,
        "longitude": -0.1,
        "timezone": "Europe/London",
        "daily": {
            "time": )") + dates.str() + R"(,
            "weather_code": [)";
    for (int index = 0; index < 47; ++index) {
        if (index != 0) {
            transport.response.body += ',';
        }
        transport.response.body += '1';
    }
    transport.response.body += R"(],
            "temperature_2m_min": [)";
    for (int index = 0; index < 47; ++index) {
        if (index != 0) {
            transport.response.body += ',';
        }
        transport.response.body += '5';
    }
    transport.response.body += R"(],
            "temperature_2m_mean": [)";
    for (int index = 0; index < 47; ++index) {
        if (index != 0) {
            transport.response.body += ',';
        }
        transport.response.body += '7';
    }
    transport.response.body += R"(],
            "temperature_2m_max": [)";
    for (int index = 0; index < 47; ++index) {
        if (index != 0) {
            transport.response.body += ',';
        }
        transport.response.body += '9';
    }
    transport.response.body += R"(],
            "wind_speed_10m_mean": [)";
    for (int index = 0; index < 47; ++index) {
        if (index != 0) {
            transport.response.body += ',';
        }
        transport.response.body += '1';
    }
    transport.response.body += R"(]
        }
    })";

    const auto outlook = provider.getSeasonalOutlook(london, 47);

    ASSERT_EQ(outlook.days.size(), 47U);
    EXPECT_EQ(outlook.days[0].modelPeriod, SeasonalModelPeriod::Ec46);
    EXPECT_EQ(outlook.days[45].modelPeriod, SeasonalModelPeriod::Ec46);
    EXPECT_EQ(outlook.days[46].modelPeriod, SeasonalModelPeriod::Seas5);
}


TEST_F(OpenMeteoSeasonalProviderTest, KeepsCloudCoverUnknownWhenTheSixHourlyEveningSampleIsMissing) {
    transport.response.body = R"({
        "latitude": 51.5, "longitude": -0.1, "timezone": "Europe/London",
        "daily": {
            "time": ["2026-11-30"], "weather_code": [51],
            "temperature_2m_min": [6.0], "temperature_2m_mean": [8.0],
            "temperature_2m_max": [10.0], "wind_speed_10m_mean": [12.0]
        },
        "hourly": {
            "time": ["2026-11-30T00:00", "2026-11-30T06:00", "2026-11-30T12:00"],
            "cloud_cover": [20, 30, 40]
        }
    })";

    const auto outlook = provider.getSeasonalOutlook(london, 1);

    ASSERT_EQ(outlook.days.size(), 1U);
    EXPECT_FALSE(outlook.days.front().cloudCoverEveningSample.has_value());
}

TEST_F(OpenMeteoSeasonalProviderTest, DoesNotUseIncompleteDailyPrecipitationSum) {
    transport.response.body = R"({
        "latitude": 51.5,
        "longitude": -0.1,
        "timezone": "Europe/London",
        "daily": {
            "time": ["2026-11-30"],
            "weather_code": [51],
            "temperature_2m_min": [6.0],
            "temperature_2m_mean": [8.0],
            "temperature_2m_max": [10.0],
            "wind_speed_10m_mean": [12.0]
        },
        "hourly": {
            "time": ["2026-11-30T00:00", "2026-11-30T06:00", "2026-11-30T12:00", "2026-11-30T18:00"],
            "precipitation": [0.0, 0.2, null, 0.1]
        }
    })";

    const auto outlook = provider.getSeasonalOutlook(london, 1);

    ASSERT_EQ(outlook.days.size(), 1U);
    EXPECT_FALSE(outlook.days.front().precipitationSum.has_value());
}

TEST_F(OpenMeteoSeasonalProviderTest, KeepsOutlookWhenHourlyPrecipitationIsMissing) {
    transport.response.body = R"({
        "latitude": 51.5,
        "longitude": -0.1,
        "timezone": "Europe/London",
        "daily": {
            "time": ["2026-11-30"],
            "weather_code": [51],
            "temperature_2m_min": [6.0],
            "temperature_2m_mean": [8.0],
            "temperature_2m_max": [10.0],
            "wind_speed_10m_mean": [12.0]
        }
    })";

    const auto outlook = provider.getSeasonalOutlook(london, 1);

    ASSERT_EQ(outlook.days.size(), 1U);
    EXPECT_TRUE(outlook.days.front().temperatureMean.has_value());
    EXPECT_FALSE(outlook.days.front().precipitationSum.has_value());
}

TEST_F(OpenMeteoSeasonalProviderTest, RejectsInvalidCityAndUnsupportedRangeBeforeRequest) {
    const City invalidCity{};

    EXPECT_THROW(static_cast<void>(provider.getSeasonalOutlook(invalidCity, 7)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(provider.getSeasonalOutlook(london, 218)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(provider.getSeasonalOutlook(london, 0)),
                 std::invalid_argument);
    EXPECT_EQ(transport.calls, 0);
}

TEST_F(OpenMeteoSeasonalProviderTest, RejectsUpstreamHttpError) {
    transport.response.statusCode = 503;

    EXPECT_THROW(static_cast<void>(provider.getSeasonalOutlook(london, 7)),
                 WeatherProviderError);
}

TEST_F(OpenMeteoSeasonalProviderTest, RejectsInvalidJson) {
    transport.response.body = "not-json";

    EXPECT_THROW(static_cast<void>(provider.getSeasonalOutlook(london, 7)),
                 WeatherProviderError);
}

TEST_F(OpenMeteoSeasonalProviderTest, RejectsResponseWithoutDailyDates) {
    transport.response.body = R"({
        "latitude": 51.5,
        "longitude": -0.1,
        "daily": {}
    })";

    EXPECT_THROW(static_cast<void>(provider.getSeasonalOutlook(london, 7)),
                 WeatherProviderError);
}
