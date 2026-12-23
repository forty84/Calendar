#include "daypick/http/http_api.h"
#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/sqlite_event_repository.h"
#include "daypick/infrastructure/repositories/sqlite_user_settings_repository.h"
#include "daypick/infrastructure/repositories/sqlite_horoscope_usage_repository.h"
#include "daypick/services/settings_service.h"
#include "daypick/services/weather_service.h"
#include "daypick/services/horoscope_service.h"
#include "daypick/infrastructure/weather/i_weather_provider.h"
#include "daypick/infrastructure/horoscope/i_horoscope_provider.h"
#include "daypick/infrastructure/horoscope/horoscope_provider_error.h"
#include "daypick/infrastructure/weather/weather_provider_error.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <httplib.h>

#include <chrono>
#include <memory>
#include <string>
#include <thread>

using nlohmann::json;
using daypick::http::HttpApi;
using daypick::infrastructure::SqliteDatabase;
using daypick::infrastructure::SqliteEventRepository;
using daypick::infrastructure::SqliteUserSettingsRepository;
using daypick::infrastructure::SqliteHoroscopeUsageRepository;
using daypick::services::CalendarService;
using daypick::services::SettingsService;
using daypick::services::WeatherService;
using daypick::services::HoroscopeService;
using daypick::infrastructure::IHoroscopeProvider;
using daypick::infrastructure::IWeatherProvider;
using daypick::domain::City;
using daypick::domain::DailyForecast;
using daypick::domain::WeatherForecast;

class HttpFakeWeatherProvider final : public IWeatherProvider {
public:
    std::vector<City> searchCities(const std::string&, std::size_t limit) override {
        if (unavailable) {
            throw daypick::infrastructure::WeatherProviderError(
                "Test weather provider is unavailable");
        }
        std::vector<City> result{
            City{2643743, "London", "United Kingdom", "GB", "England",
                 51.5072, -0.1276, "Europe/London"}
        };
        if (result.size() > limit) {
            result.resize(limit);
        }
        return result;
    }

    WeatherForecast getForecast(const City& city, int forecastDays) override {
        if (unavailable) {
            throw daypick::infrastructure::WeatherProviderError(
                "Test weather provider is unavailable");
        }
        WeatherForecast result;
        result.city = city;
        result.current = daypick::domain::CurrentWeather{
            "2026-12-01T09:00", 2, true, 7.5, 6.0, 0.0, 8.0
        };
        for (int index = 0; index < forecastDays; ++index) {
            result.days.push_back(DailyForecast{
                "2026-12-01", 2, 8.5, 4.0, 20.0, 0.2, 15.0,
                "2026-12-01T07:45", "2026-12-01T16:00"
            });
        }
        return result;
    }

    bool unavailable{false};
};

class HttpFakeHoroscopeProvider final : public IHoroscopeProvider {
public:
    daypick::domain::Horoscope getDailyHoroscope(
        const std::string& sign, const std::string& date,
        const std::string& language) override {
        ++calls;
        if (unavailable) {
            throw daypick::infrastructure::HoroscopeProviderError("Test horoscope provider is unavailable");
        }
        daypick::domain::Horoscope result;
        result.signId = sign;
        result.date = date;
        result.text = "Тестовый гороскоп, полученный от внешнего провайдера.";
        result.general = result.text;
        result.disclaimer = "Для развлекательных целей.";
        result.provider = "TestProvider";
        result.language = language;
        result.textDate = date;
        result.attribution = "Test attribution";
        return result;
    }

    int calls{0};
    bool unavailable{false};
};

class HttpApiTest : public ::testing::Test {
protected:
    SqliteDatabase database{":memory:"};
    SqliteEventRepository repository{database};
    CalendarService calendarService{repository};
    SqliteUserSettingsRepository settingsRepository{database};
    SettingsService settingsService{settingsRepository};
    SqliteHoroscopeUsageRepository usageRepository{database};
    HttpFakeWeatherProvider weatherProvider;
    WeatherService weatherService{weatherProvider};
    HttpFakeHoroscopeProvider horoscopeProvider;
    HoroscopeService horoscopeService{horoscopeProvider, &usageRepository};
    httplib::Server server;
    std::unique_ptr<httplib::Client> client;
    std::thread serverThread;
    int port{0};

    void SetUp() override {
        HttpApi api(server, calendarService, settingsService, weatherService, horoscopeService);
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
        ASSERT_TRUE(ready) << "HTTP test server did not become ready";
    }

    void TearDown() override {
        server.stop();
        if (serverThread.joinable()) {
            serverThread.join();
        }
    }

    static std::string settingsBody(const std::string& city = "London",
                                    const std::string& zodiacSign = "scorpio") {
        return json{
            {"city", city},
            {"zodiacSign", zodiacSign},
            {"preferredWeekdays", {
                {"monday", true}, {"tuesday", true}, {"wednesday", true},
                {"thursday", true}, {"friday", true}, {"saturday", false},
                {"sunday", false}
            }}
        }.dump();
    }

    static std::string eventBody(const std::string& title = "Meeting") {
        return json{
            {"title", title},
            {"description", "Project discussion"},
            {"start", "2026-12-10T10:00"},
            {"end", "2026-12-10T11:00"},
            {"allDay", false},
            {"location", "Room 12"},
            {"color", "#4F7CAC"}
        }.dump();
    }
};

TEST_F(HttpApiTest, RootReturnsDayPickLandingPage) {
    const auto response = client->Get("/");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 200);
    EXPECT_NE(response->body.find("DayPick"), std::string::npos);
    EXPECT_NE(response->body.find("/api/health"), std::string::npos);
    const auto contentType = response->headers.find("Content-Type");
    ASSERT_NE(contentType, response->headers.end());
    EXPECT_NE(contentType->second.find("text/html"), std::string::npos);
}

TEST_F(HttpApiTest, HealthRouteReturnsOk) {
    const auto response = client->Get("/api/health");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("status"), "ok");
    EXPECT_EQ(body.at("application"), "DayPick");
}

TEST_F(HttpApiTest, CreatesAndReturnsEvent) {
    const auto created = client->Post("/api/events", eventBody(), "application/json");

    ASSERT_TRUE(created);
    ASSERT_EQ(created->status, 201);
    const auto body = json::parse(created->body);
    ASSERT_TRUE(body.contains("id"));
    EXPECT_GT(body.at("id").get<std::int64_t>(), 0);
    EXPECT_EQ(body.at("title"), "Meeting");
    EXPECT_TRUE(body.at("remindersEnabled").get<bool>());

    const auto fetched = client->Get("/api/events/" + std::to_string(body.at("id").get<int>()));
    ASSERT_TRUE(fetched);
    ASSERT_EQ(fetched->status, 200);
    EXPECT_EQ(json::parse(fetched->body).at("title"), "Meeting");
    EXPECT_TRUE(json::parse(fetched->body).at("remindersEnabled").get<bool>());
}

TEST_F(HttpApiTest, ReturnsEventsForDateTimeRange) {
    ASSERT_TRUE(client->Post("/api/events", eventBody(), "application/json"));

    const auto response = client->Get(
        "/api/events?from=2026-12-10T00%3A00&to=2026-12-11T00%3A00");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    ASSERT_EQ(body.size(), 1U);
    EXPECT_EQ(body.at(0).at("title"), "Meeting");
}

TEST_F(HttpApiTest, RejectsMissingDateRange) {
    const auto response = client->Get("/api/events");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "missing_date_range");
}

TEST_F(HttpApiTest, RejectsInvalidJson) {
    const auto response = client->Post("/api/events", "{not-json", "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_json");
}

TEST_F(HttpApiTest, RejectsInvalidEventData) {
    const std::string body = R"({"title":"","start":"2026-12-10T10:00","end":"2026-12-10T11:00"})";
    const auto response = client->Post("/api/events", body, "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "validation_error");
}

TEST_F(HttpApiTest, UpdatesEvent) {
    const auto created = client->Post("/api/events", eventBody(), "application/json");
    ASSERT_TRUE(created);
    const auto id = json::parse(created->body).at("id").get<int>();

    const auto updated = client->Put("/api/events/" + std::to_string(id),
                                     eventBody("Updated meeting"), "application/json");
    ASSERT_TRUE(updated);
    ASSERT_EQ(updated->status, 200);
    EXPECT_EQ(json::parse(updated->body).at("title"), "Updated meeting");
}

TEST_F(HttpApiTest, DeletesEvent) {
    const auto created = client->Post("/api/events", eventBody(), "application/json");
    ASSERT_TRUE(created);
    const auto id = json::parse(created->body).at("id").get<int>();

    const auto deleted = client->Delete("/api/events/" + std::to_string(id));
    ASSERT_TRUE(deleted);
    EXPECT_EQ(deleted->status, 204);

    const auto fetched = client->Get("/api/events/" + std::to_string(id));
    ASSERT_TRUE(fetched);
    EXPECT_EQ(fetched->status, 404);
}

TEST_F(HttpApiTest, RejectsInvalidDateRange) {
    const auto response = client->Get(
        "/api/events?from=2026-12-11T00%3A00&to=2026-12-10T00%3A00");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "validation_error");
}

TEST_F(HttpApiTest, ReturnsNotFoundForUnknownEvent) {
    const auto response = client->Get("/api/events/99999");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 404);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "event_not_found");
}

TEST_F(HttpApiTest, SettingsRouteReturnsDefaults) {
    const auto response = client->Get("/api/settings");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("city"), "");
    EXPECT_EQ(body.at("zodiacSign"), "");
    EXPECT_TRUE(body.at("preferredWeekdays").at("monday").get<bool>());
    EXPECT_TRUE(body.at("preferredWeekdays").at("sunday").get<bool>());
}

TEST_F(HttpApiTest, UpdatesAndReturnsSettings) {
    const auto updated = client->Put("/api/settings", settingsBody(), "application/json");

    ASSERT_TRUE(updated);
    ASSERT_EQ(updated->status, 200);
    const auto body = json::parse(updated->body);
    EXPECT_EQ(body.at("city"), "London");
    EXPECT_EQ(body.at("zodiacSign"), "scorpio");
    EXPECT_FALSE(body.at("preferredWeekdays").at("saturday").get<bool>());

    const auto fetched = client->Get("/api/settings");
    ASSERT_TRUE(fetched);
    ASSERT_EQ(fetched->status, 200);
    EXPECT_EQ(json::parse(fetched->body).at("city"), "London");
}

TEST_F(HttpApiTest, RejectsUnsupportedZodiacSign) {
    const auto response = client->Put(
        "/api/settings", settingsBody("London", "ophiuchus"), "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "validation_error");
}

TEST_F(HttpApiTest, RejectsMissingWeekdayPreference) {
    const std::string body = R"({"city":"London","zodiacSign":"aries","preferredWeekdays":{"monday":true}})";
    const auto response = client->Put("/api/settings", body, "application/json");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_request");
}

TEST_F(HttpApiTest, UnknownRouteReturnsJsonError) {
    const auto response = client->Get("/api/unknown");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 404);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "route_not_found");
}


TEST_F(HttpApiTest, SearchesCitiesForWeather) {
    const auto response = client->Get("/api/weather/cities?name=London");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    ASSERT_EQ(body.size(), 1U);
    EXPECT_EQ(body.at(0).at("name"), "London");
    EXPECT_EQ(body.at(0).at("displayName"), "London, England, United Kingdom");
}

TEST_F(HttpApiTest, RejectsWeatherCitySearchWithoutName) {
    const auto response = client->Get("/api/weather/cities");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "missing_city_query");
}

TEST_F(HttpApiTest, ReturnsWeatherForecastForRequestedCity) {
    const auto response = client->Get("/api/weather/forecast?city=London&days=2");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("city").at("name"), "London");
    EXPECT_EQ(body.at("current").at("temperature"), 7.5);
    EXPECT_EQ(body.at("current").at("description"), "Переменная облачность");
    ASSERT_EQ(body.at("days").size(), 2U);
    EXPECT_EQ(body.at("days").at(0).at("description"), "Переменная облачность");
    EXPECT_EQ(body.at("days").at(0).at("temperatureMax"), 8.5);
}

TEST_F(HttpApiTest, UsesSavedCityWhenForecastCityIsOmitted) {
    ASSERT_EQ(client->Put("/api/settings", settingsBody("London", "scorpio"),
                          "application/json")->status, 200);

    const auto response = client->Get("/api/weather/forecast?days=1");
    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 200);
    EXPECT_EQ(json::parse(response->body).at("city").at("name"), "London");
}

TEST_F(HttpApiTest, RejectsWeatherForecastWhenNoCityIsConfigured) {
    const auto response = client->Get("/api/weather/forecast");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "city_not_configured");
}

TEST_F(HttpApiTest, RejectsInvalidForecastDays) {
    const auto response = client->Get("/api/weather/forecast?city=London&days=17");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_forecast_days");
}


TEST_F(HttpApiTest, ReturnsWeatherForecastForResolvedCityCoordinates) {
    const auto response = client->Get(
        "/api/weather/forecast?city=London&latitude=51.5072&longitude=-0.1276&"
        "timezone=Europe%2FLondon&days=1");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("city").at("name"), "London");
    EXPECT_EQ(body.at("city").at("timezone"), "Europe/London");
    ASSERT_EQ(body.at("days").size(), 1U);
}

TEST_F(HttpApiTest, RejectsIncompleteWeatherCoordinates) {
    const auto response = client->Get("/api/weather/forecast?city=London&latitude=51.5");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_coordinates");
}

TEST_F(HttpApiTest, RejectsOutOfRangeWeatherCoordinates) {
    const auto response = client->Get(
        "/api/weather/forecast?city=London&latitude=91&longitude=0");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_coordinates");
}


TEST_F(HttpApiTest, ReturnsAllTwelveZodiacSigns) {
    const auto response = client->Get("/api/horoscope/signs");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    ASSERT_EQ(body.size(), 12U);
    EXPECT_EQ(body.at(0).at("id"), "aries");
    EXPECT_EQ(body.at(0).at("name"), "Овен");
    EXPECT_EQ(body.at(11).at("id"), "pisces");
    EXPECT_EQ(body.at(11).at("name"), "Рыбы");
}

TEST_F(HttpApiTest, ReturnsRussianHoroscopeForExplicitSignAndDate) {
    const auto response = client->Get("/api/horoscope?sign=scorpio&date=2026-11-30");

    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    const auto body = json::parse(response->body);
    EXPECT_EQ(body.at("sign").at("id"), "scorpio");
    EXPECT_EQ(body.at("sign").at("name"), "Скорпион");
    EXPECT_EQ(body.at("date"), "2026-11-30");
    EXPECT_EQ(body.at("text"), "Тестовый гороскоп, полученный от внешнего провайдера.");
    EXPECT_EQ(body.at("source"), "TestProvider");
    EXPECT_EQ(body.at("language"), "ru");
    EXPECT_EQ(body.at("stale"), false);
    EXPECT_EQ(body.at("disclaimer"), "Для развлекательных целей.");
    EXPECT_EQ(horoscopeProvider.calls, 1);
}

TEST_F(HttpApiTest, UsesSavedZodiacSignWhenSignParameterIsOmitted) {
    const auto updated = client->Put("/api/settings", settingsBody("London", "taurus"),
                                     "application/json");
    ASSERT_TRUE(updated);
    ASSERT_EQ(updated->status, 200);

    const auto response = client->Get("/api/horoscope?date=2026-12-01");
    ASSERT_TRUE(response);
    ASSERT_EQ(response->status, 200);
    EXPECT_EQ(json::parse(response->body).at("sign").at("id"), "taurus");
}

TEST_F(HttpApiTest, RejectsHoroscopeWhenNoSignIsConfigured) {
    const auto response = client->Get("/api/horoscope?date=2026-12-01");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "zodiac_sign_not_configured");
}

TEST_F(HttpApiTest, RejectsUnsupportedHoroscopeSign) {
    const auto response = client->Get("/api/horoscope?sign=ophiuchus&date=2026-12-01");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "unsupported_zodiac_sign");
}

TEST_F(HttpApiTest, RejectsInvalidHoroscopeDate) {
    const auto response = client->Get("/api/horoscope?sign=aries&date=2026-02-30");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "invalid_horoscope_date");
}

TEST_F(HttpApiTest, MapsHoroscopeProviderFailureToBadGateway) {
    horoscopeProvider.unavailable = true;
    const auto response = client->Get("/api/horoscope?sign=aries&date=2026-12-01");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 502);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "horoscope_provider_error");
}

TEST_F(HttpApiTest, MapsWeatherProviderFailureToBadGateway) {
    weatherProvider.unavailable = true;
    const auto response = client->Get("/api/weather/cities?name=London");

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 502);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "weather_provider_error");
}

TEST_F(HttpApiTest, MapsExhaustedHoroscopeQuotaToTooManyRequests) {
    const std::string month = HoroscopeService::currentDate().substr(0, 7);
    usageRepository.ensureMonth(month, HoroscopeService::monthlyRequestLimit());

    const auto response = client->Get("/api/horoscope?sign=aries&date=" +
                                       HoroscopeService::currentDate());

    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 429);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"),
              "horoscope_monthly_limit_reached");
    EXPECT_EQ(horoscopeProvider.calls, 0);
    EXPECT_EQ(usageRepository.getRequestCount(month), HoroscopeService::monthlyRequestLimit());
}



TEST_F(HttpApiTest, CreatesEventWithRemindersDisabled) {
    auto body = json::parse(eventBody());
    body["remindersEnabled"] = false;

    const auto created = client->Post("/api/events", body.dump(), "application/json");
    ASSERT_TRUE(created);
    ASSERT_EQ(created->status, 201);
    const auto event = json::parse(created->body);
    EXPECT_FALSE(event.at("remindersEnabled").get<bool>());

    const auto fetched = client->Get("/api/events/" + std::to_string(event.at("id").get<int>()));
    ASSERT_TRUE(fetched);
    ASSERT_EQ(fetched->status, 200);
    EXPECT_FALSE(json::parse(fetched->body).at("remindersEnabled").get<bool>());
}

TEST_F(HttpApiTest, RejectsNonBooleanRemindersEnabled) {
    auto body = json::parse(eventBody());
    body["remindersEnabled"] = "yes";

    const auto response = client->Post("/api/events", body.dump(), "application/json");
    ASSERT_TRUE(response);
    EXPECT_EQ(response->status, 400);
    EXPECT_EQ(json::parse(response->body).at("error").at("code"), "invalid_request");
}
