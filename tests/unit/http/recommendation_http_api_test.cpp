#include "daypick/http/http_api.h"
#include "daypick/domain/user_settings.h"
#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/horoscope/i_horoscope_provider.h"
#include "daypick/infrastructure/repositories/sqlite_event_repository.h"
#include "daypick/infrastructure/repositories/sqlite_user_settings_repository.h"
#include "daypick/infrastructure/repositories/sqlite_activity_profile_repository.h"
#include "daypick/infrastructure/weather/i_weather_provider.h"
#include "daypick/services/calendar_service.h"
#include "daypick/services/horoscope_service.h"
#include "daypick/services/recommendation_service.h"
#include "daypick/services/activity_profile_service.h"
#include "daypick/services/settings_service.h"
#include "daypick/services/weather_service.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <httplib.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using nlohmann::json;

namespace {

json customProfileBody(const std::string& name = "Фотосессия") {
    return json{
        {"name", name},
        {"criteria", {
            {"temperature", {{"enabled", true}, {"weightPercent", 40},
                {"comfortMin", 15.0}, {"comfortMax", 25.0}, {"hardMin", 5.0},
                {"hardMax", 35.0}, {"detailedForecastLimit", 0.0}, {"longRangeLimit", 0.0}, {"historicalWetDayFrequencyLimitPercent", 100.0}}},
            {"precipitation", {{"enabled", true}, {"weightPercent", 35},
                {"comfortMin", 0.0}, {"comfortMax", 0.0}, {"hardMin", 0.0},
                {"hardMax", 0.0}, {"detailedForecastLimit", 60.0}, {"longRangeLimit", 3.0}, {"historicalWetDayFrequencyLimitPercent", 50.0}}},
            {"wind", {{"enabled", true}, {"weightPercent", 25},
                {"comfortMin", 0.0}, {"comfortMax", 10.0}, {"hardMin", 0.0},
                {"hardMax", 25.0}, {"detailedForecastLimit", 0.0}, {"longRangeLimit", 0.0}, {"historicalWetDayFrequencyLimitPercent", 100.0}}},
            {"cloud_cover", {{"enabled", false}, {"weightPercent", 0},
                {"comfortMin", 0.0}, {"comfortMax", 20.0}, {"hardMin", 0.0},
                {"hardMax", 80.0}, {"detailedForecastLimit", 0.0}, {"longRangeLimit", 0.0}, {"historicalWetDayFrequencyLimitPercent", 100.0}}}
        }}
    };
}

std::string dateOffset(int offset) {
    const std::string today = daypick::services::HoroscopeService::currentDate();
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

class HttpRecommendationWeatherProvider final : public daypick::infrastructure::IWeatherProvider {
public:
    std::vector<daypick::domain::City> searchCities(const std::string&, std::size_t limit) override {
        std::vector<daypick::domain::City> result{
            daypick::domain::City{2643743, "London", "United Kingdom", "GB", "England",
                                  51.5072, -0.1276, "Europe/London"}
        };
        if (result.size() > limit) {
            result.resize(limit);
        }
        return result;
    }

    daypick::domain::WeatherForecast getForecast(
        const daypick::domain::City& city, int) override {
        daypick::domain::WeatherForecast result;
        result.city = city;
        return result;
    }
};

class HttpRecommendationOutlookService final : public daypick::services::IWeatherOutlookService {
public:
    daypick::domain::WeatherOutlook getOutlook(
        const daypick::domain::City& city,
        const std::string& fromDate,
        const std::string& toDate) override {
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
            daypick::domain::WeatherOutlookDay day;
            day.date = std::to_string(static_cast<int>(date.year())) + "-" +
                twoDigits(static_cast<unsigned int>(date.month())) + "-" +
                twoDigits(static_cast<unsigned int>(date.day()));
            day.source = daypick::domain::WeatherDataSource::DetailedForecast;
            day.temperatureMean = 21.0;
            day.precipitationProbabilityMax = 10.0;
            day.windSpeedMax = 8.0;
            result.days.push_back(std::move(day));
        }
        return result;
    }
};

class HttpRecommendationHoroscopeProvider final : public daypick::infrastructure::IHoroscopeProvider {
public:
    daypick::domain::Horoscope getDailyHoroscope(
        const std::string& sign, const std::string& date,
        const std::string& language) override {
        daypick::domain::Horoscope result;
        result.signId = sign;
        result.date = date;
        result.text = "Тестовый гороскоп.";
        result.provider = "TestProvider";
        result.language = language;
        return result;
    }
};

class RecommendationHttpApiTest : public ::testing::Test {
protected:
    daypick::infrastructure::SqliteDatabase database{":memory:"};
    daypick::infrastructure::SqliteEventRepository eventRepository{database};
    daypick::services::CalendarService calendarService{eventRepository};
    daypick::infrastructure::SqliteUserSettingsRepository settingsRepository{database};
    daypick::services::SettingsService settingsService{settingsRepository};
    daypick::infrastructure::SqliteActivityProfileRepository activityProfileRepository{database};
    daypick::services::ActivityProfileService activityProfileService{activityProfileRepository};
    HttpRecommendationWeatherProvider weatherProvider;
    daypick::services::WeatherService weatherService{weatherProvider};
    HttpRecommendationOutlookService outlookService;
    HttpRecommendationHoroscopeProvider horoscopeProvider;
    daypick::services::HoroscopeService horoscopeService{horoscopeProvider};
    daypick::services::RecommendationService recommendationService{
        weatherService, outlookService, settingsService, horoscopeService, &activityProfileService
    };
    httplib::Server server;
    std::unique_ptr<httplib::Client> client;
    std::thread serverThread;
    int port{0};

    void SetUp() override {
        settingsService.updateSettings(daypick::domain::UserSettings{
            "London", "scorpio", {true, true, true, true, true, true, true}
        });
        daypick::http::HttpApi api(server, calendarService, settingsService, weatherService,
                                   horoscopeService, recommendationService, activityProfileService);
        api.registerRoutes();
        port = server.bind_to_any_port("127.0.0.1");
        ASSERT_GT(port, 0);
        serverThread = std::thread([this] { server.listen_after_bind(); });
        client = std::make_unique<httplib::Client>("127.0.0.1", port);
        client->set_connection_timeout(1, 0);

        bool ready = false;
        for (int attempt = 0; attempt < 30; ++attempt) {
            const auto response = client->Get("/api/health");
            if (response && response->status == 200) {
                ready = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        ASSERT_TRUE(ready);
    }

    void TearDown() override {
        server.stop();
        if (serverThread.joinable()) {
            serverThread.join();
        }
    }
};

} // namespace

TEST_F(RecommendationHttpApiTest, ReturnsRankedRecommendations) {
    const json request{
        {"activity", "picnic"},
        {"from", dateOffset(1)},
        {"to", dateOffset(3)},
        {"limit", 2}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200) << response->body;
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("activity"), "picnic");
    EXPECT_EQ(body.at("activityName"), "Пикник");
    EXPECT_EQ(body.at("city").at("name"), "London");
    ASSERT_EQ(body.at("recommendations").size(), 2U);
    EXPECT_TRUE(body.at("recommendations").at(0).at("score").is_number_integer());
    EXPECT_EQ(body.at("recommendations").at(0).at("weatherSource"), "detailed_forecast");
    EXPECT_TRUE(body.at("hasDatesMeetingHardLimits").get<bool>());
    EXPECT_TRUE(body.at("recommendations").at(0).at("meetsHardWeatherLimits").get<bool>());
    EXPECT_EQ(body.at("recommendations").at(0).at("horoscope").at("text"),
              "Тестовый гороскоп.");
    EXPECT_TRUE(body.at("recommendations").at(0).at("factors").is_array());
}

TEST_F(RecommendationHttpApiTest, RejectsUnknownActivity) {
    const json request{
        {"activity", "swimming"},
        {"from", dateOffset(1)},
        {"to", dateOffset(2)}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "validation_error");
}

TEST_F(RecommendationHttpApiTest, RejectsInvalidLimit) {
    const json request{
        {"activity", "walk"},
        {"from", dateOffset(1)},
        {"to", dateOffset(2)},
        {"limit", 0}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "invalid_recommendation_limit");
}

TEST_F(RecommendationHttpApiTest, RejectsMalformedJson) {
    const auto response = client->Post(
        "/api/recommendations", "{not-json", "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_json");
}

TEST_F(RecommendationHttpApiTest, RejectsMissingRequiredDate) {
    const json request{
        {"activity", "walk"},
        {"from", dateOffset(1)}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_request");
}

TEST_F(RecommendationHttpApiTest, RejectsReversedDatePeriod) {
    const json request{
        {"activity", "walk"},
        {"from", dateOffset(3)},
        {"to", dateOffset(1)}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "validation_error");
}

TEST_F(RecommendationHttpApiTest, RejectsPeriodLongerThan366Days) {
    const json request{
        {"activity", "walk"},
        {"from", dateOffset(1)},
        {"to", dateOffset(367)}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "validation_error");
}

TEST_F(RecommendationHttpApiTest, RejectsLimitAboveMaximum) {
    const json request{
        {"activity", "walk"},
        {"from", dateOffset(1)},
        {"to", dateOffset(2)},
        {"limit", 11}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "invalid_recommendation_limit");
}



TEST_F(RecommendationHttpApiTest, ListsBuiltInActivitiesAndCriterionCatalog) {
    const auto response = client->Get("/api/activities");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200) << response->body;
    const auto body = json::parse(response->body);
    ASSERT_EQ(body.at("activities").size(), 5U);
    ASSERT_EQ(body.at("criteriaCatalog").size(), 16U);
    EXPECT_EQ(body.at("criteriaCatalog").at(3).at("id"), "cloud_cover");
    EXPECT_TRUE(body.at("criteriaCatalog").at(3).at("supported").get<bool>());
    EXPECT_FALSE(body.at("criteriaCatalog").at(4).at("supported").get<bool>());
    for (const auto& criterion : body.at("criteriaCatalog")) {
        const auto id = criterion.at("id").get<std::string>();
        EXPECT_NE(id, "dew_point");
        EXPECT_NE(id, "shortwave_radiation");
        EXPECT_NE(id, "cape");
    }
    EXPECT_EQ(body.at("activities").at(0).at("criteria").at("precipitation").at("historicalWetDayFrequencyLimitPercent"), 100.0);
}

TEST_F(RecommendationHttpApiTest, CreatesCustomActivityProfile) {
    const auto response = client->Post(
        "/api/activities", customProfileBody().dump(), "application/json");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 201) << response->body;
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("name"), "Фотосессия");
    EXPECT_FALSE(body.at("builtIn").get<bool>());
    EXPECT_EQ(body.at("id").get<std::string>().find("custom_"), 0U);
}

TEST_F(RecommendationHttpApiTest, RejectsCustomActivityWithInvalidWeights) {
    auto request = customProfileBody();
    request["criteria"]["temperature"]["weightPercent"] = 50;

    const auto response = client->Post(
        "/api/activities", request.dump(), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "invalid_activity_profile");
}

TEST_F(RecommendationHttpApiTest, UpdatesAndDeletesCustomActivityProfile) {
    const auto createResponse = client->Post(
        "/api/activities", customProfileBody().dump(), "application/json");
    ASSERT_TRUE(createResponse);
    ASSERT_EQ(createResponse->status, 201) << createResponse->body;
    const std::string id = json::parse(createResponse->body).at("id").get<std::string>();

    const auto updateResponse = client->Put(
        "/api/activities/" + id,
        customProfileBody("Вечерняя фотосессия").dump(), "application/json");
    ASSERT_TRUE(updateResponse);
    ASSERT_EQ(updateResponse->status, 200) << updateResponse->body;
    EXPECT_EQ(json::parse(updateResponse->body).at("name"), "Вечерняя фотосессия");

    const auto deleteResponse = client->Delete("/api/activities/" + id);
    ASSERT_TRUE(deleteResponse);
    EXPECT_EQ(deleteResponse->status, 204);

    const auto listResponse = client->Get("/api/activities");
    ASSERT_TRUE(listResponse);
    EXPECT_EQ(json::parse(listResponse->body).at("activities").size(), 5U);
}

TEST_F(RecommendationHttpApiTest, UsesCustomActivityProfileForRecommendations) {
    const auto createResponse = client->Post(
        "/api/activities", customProfileBody().dump(), "application/json");
    ASSERT_TRUE(createResponse);
    ASSERT_EQ(createResponse->status, 201) << createResponse->body;
    const std::string id = json::parse(createResponse->body).at("id").get<std::string>();

    const json request{
        {"activity", id},
        {"from", dateOffset(1)},
        {"to", dateOffset(1)},
        {"limit", 1}
    };
    const auto response = client->Post(
        "/api/recommendations", request.dump(), "application/json");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200) << response->body;
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("activity"), id);
    EXPECT_EQ(body.at("activityName"), "Фотосессия");
    ASSERT_EQ(body.at("recommendations").size(), 1U);
    EXPECT_EQ(body.at("recommendations").at(0).at("factors").size(), 3U);
}
