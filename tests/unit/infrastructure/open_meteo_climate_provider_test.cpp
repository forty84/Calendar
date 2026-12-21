#include "daypick/infrastructure/weather/open_meteo_climate_provider.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <utility>

using daypick::domain::City;
using daypick::infrastructure::HttpResponse;
using daypick::infrastructure::IHttpTransport;
using daypick::infrastructure::OpenMeteoClimateProvider;
using daypick::infrastructure::WeatherProviderError;

namespace {

class FakeClimateTransport final : public IHttpTransport {
public:
    HttpResponse get(const std::string& host, const std::string& path) override {
        ++calls;
        lastHost = host;
        lastPath = path;
        return response;
    }

    HttpResponse postJson(const std::string&, const std::string&,
                          const std::string&, const daypick::infrastructure::HttpHeaders&) override {
        ADD_FAILURE() << "OpenMeteoClimateProvider must use GET";
        return {};
    }

    HttpResponse response{200, R"({
        "latitude": 51.5,
        "longitude": -0.1,
        "elevation": 16.0,
        "timezone": "Europe/London",
        "daily": {
            "time": ["2027-08-01", "2027-08-02", "2027-08-03"],
            "temperature_2m_mean_EC_Earth3P_HR": [16.7, 15.3, 16.2],
            "temperature_2m_min_EC_Earth3P_HR": [14.3, 12.2, 12.0],
            "temperature_2m_max_EC_Earth3P_HR": [19.7, 18.0, 20.5],
            "precipitation_sum_EC_Earth3P_HR": [0.85, 0.11, 0.00],
            "wind_speed_10m_mean_EC_Earth3P_HR": [21.9, 15.0, 9.4],
            "cloud_cover_mean_EC_Earth3P_HR": [35, 40, 45],
            "temperature_2m_mean_MRI_AGCM3_2_S": [18.3, 16.1, 14.5],
            "temperature_2m_min_MRI_AGCM3_2_S": [16.6, 12.4, 12.0],
            "temperature_2m_max_MRI_AGCM3_2_S": [20.3, 18.6, 16.8],
            "precipitation_sum_MRI_AGCM3_2_S": [1.91, 5.55, 3.64],
            "wind_speed_10m_mean_MRI_AGCM3_2_S": [11.5, 18.5, 16.2],
            "cloud_cover_mean_MRI_AGCM3_2_S": [40, 45, 50]
        }
    })"};
    int calls{0};
    std::string lastHost;
    std::string lastPath;
};

const City kLondon{2643743, "London", "United Kingdom", "GB", "England",
                   51.5072, -0.1276, "Europe/London"};

} // namespace

TEST(OpenMeteoClimateProviderTest, RequestsClimateModelsAndParsesSuffixedFields) {
    FakeClimateTransport transport;
    OpenMeteoClimateProvider provider(transport);

    const auto result = provider.getClimateProjection(kLondon, "2027-08-01", "2027-08-03");

    EXPECT_EQ(transport.calls, 1);
    EXPECT_EQ(transport.lastHost, "climate-api.open-meteo.com");
    EXPECT_NE(transport.lastPath.find("/v1/climate?"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("start_date=2027-08-01"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("end_date=2027-08-03"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("models="), std::string::npos);
    EXPECT_NE(transport.lastPath.find("temperature_2m_mean"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("cloud_cover_mean"), std::string::npos);
    EXPECT_NE(transport.lastPath.find("timezone=Europe%2FLondon"), std::string::npos);

    ASSERT_EQ(result.days.size(), 3U);
    EXPECT_EQ(result.fromDate, "2027-08-01");
    EXPECT_EQ(result.toDate, "2027-08-03");
    EXPECT_EQ(result.timezone, "Europe/London");
    EXPECT_DOUBLE_EQ(result.gridLatitude, 51.5);
    EXPECT_DOUBLE_EQ(result.gridLongitude, -0.1);
    EXPECT_EQ(result.requestedModels.size(), 7U);

    const auto& firstDay = result.days.front();
    EXPECT_EQ(firstDay.date, "2027-08-01");
    ASSERT_EQ(firstDay.models.size(), 7U);

    const auto earthModel = std::find_if(firstDay.models.begin(), firstDay.models.end(),
        [](const auto& model) { return model.model == "EC_Earth3P_HR"; });
    ASSERT_NE(earthModel, firstDay.models.end());
    ASSERT_TRUE(earthModel->temperatureMean.has_value());
    EXPECT_DOUBLE_EQ(*earthModel->temperatureMean, 16.7);
    ASSERT_TRUE(earthModel->precipitationSum.has_value());
    EXPECT_DOUBLE_EQ(*earthModel->precipitationSum, 0.85);
    ASSERT_TRUE(earthModel->cloudCoverMean.has_value());
    EXPECT_DOUBLE_EQ(*earthModel->cloudCoverMean, 35.0);

    const auto mriModel = std::find_if(firstDay.models.begin(), firstDay.models.end(),
        [](const auto& model) { return model.model == "MRI_AGCM3_2_S"; });
    ASSERT_NE(mriModel, firstDay.models.end());
    ASSERT_TRUE(mriModel->temperatureMean.has_value());
    EXPECT_DOUBLE_EQ(*mriModel->temperatureMean, 18.3);
    ASSERT_TRUE(mriModel->precipitationSum.has_value());
    EXPECT_DOUBLE_EQ(*mriModel->precipitationSum, 1.91);
}

TEST(OpenMeteoClimateProviderTest, KeepsMissingModelVariablesEmpty) {
    FakeClimateTransport transport;
    transport.response.body = R"({
        "latitude": 51.5,
        "longitude": -0.1,
        "timezone": "Europe/London",
        "daily": {
            "time": ["2027-08-01"],
            "temperature_2m_mean_EC_Earth3P_HR": [null],
            "temperature_2m_min_EC_Earth3P_HR": [null],
            "temperature_2m_max_EC_Earth3P_HR": [null],
            "precipitation_sum_EC_Earth3P_HR": [null],
            "wind_speed_10m_mean_EC_Earth3P_HR": [null]
        }
    })";
    OpenMeteoClimateProvider provider(transport);

    const auto result = provider.getClimateProjection(kLondon, "2027-08-01", "2027-08-01");

    ASSERT_EQ(result.days.size(), 1U);
    EXPECT_FALSE(result.days.front().hasData());
    EXPECT_FALSE(result.days.front().models.front().temperatureMean.has_value());
}

TEST(OpenMeteoClimateProviderTest, RejectsInvalidAndUnsupportedDateRangesBeforeRequest) {
    FakeClimateTransport transport;
    OpenMeteoClimateProvider provider(transport);

    EXPECT_THROW(static_cast<void>(provider.getClimateProjection(
        kLondon, "2027-02-30", "2027-03-01")), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(provider.getClimateProjection(
        kLondon, "2027-08-03", "2027-08-01")), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(provider.getClimateProjection(
        kLondon, "2027-08-01", "2051-01-01")), std::invalid_argument);
    EXPECT_EQ(transport.calls, 0);
}


TEST(OpenMeteoClimateProviderTest, AcceptsTheLastDocumentedDateIn2050) {
    FakeClimateTransport transport;
    transport.response.body = R"({
        "latitude": 51.5,
        "longitude": -0.1,
        "timezone": "Europe/London",
        "daily": { "time": ["2050-12-31"] }
    })";
    OpenMeteoClimateProvider provider(transport);

    const auto result = provider.getClimateProjection(kLondon, "2050-12-31", "2050-12-31");

    ASSERT_EQ(result.days.size(), 1U);
    EXPECT_EQ(result.days.front().date, "2050-12-31");
    EXPECT_EQ(transport.calls, 1);
}

TEST(OpenMeteoClimateProviderTest, RejectsInvalidCityBeforeRequest) {
    FakeClimateTransport transport;
    OpenMeteoClimateProvider provider(transport);
    const City invalidCity{};

    EXPECT_THROW(static_cast<void>(provider.getClimateProjection(
        invalidCity, "2027-08-01", "2027-08-01")), std::invalid_argument);
    EXPECT_EQ(transport.calls, 0);
}

TEST(OpenMeteoClimateProviderTest, RejectsUpstreamHttpError) {
    FakeClimateTransport transport;
    transport.response.statusCode = 503;
    OpenMeteoClimateProvider provider(transport);

    EXPECT_THROW(static_cast<void>(provider.getClimateProjection(
        kLondon, "2027-08-01", "2027-08-01")), WeatherProviderError);
}

TEST(OpenMeteoClimateProviderTest, RejectsInvalidJson) {
    FakeClimateTransport transport;
    transport.response.body = "not-json";
    OpenMeteoClimateProvider provider(transport);

    EXPECT_THROW(static_cast<void>(provider.getClimateProjection(
        kLondon, "2027-08-01", "2027-08-01")), WeatherProviderError);
}
