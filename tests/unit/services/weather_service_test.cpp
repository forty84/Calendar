#include "daypick/services/weather_service.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

using daypick::domain::City;
using daypick::domain::DailyForecast;
using daypick::domain::WeatherForecast;
using daypick::infrastructure::IWeatherProvider;
using daypick::services::CityNotFoundError;
using daypick::services::WeatherService;

class FakeWeatherProvider final : public IWeatherProvider {
public:
    std::vector<City> searchCities(const std::string& query, std::size_t limit) override {
        ++searchCalls;
        lastQuery = query;
        lastLimit = limit;
        if (noSearchResults) {
            return {};
        }
        auto result = cities;
        if (result.size() > limit) {
            result.resize(limit);
        }
        return result;
    }

    WeatherForecast getForecast(const City& city, int forecastDays) override {
        ++forecastCalls;
        lastForecastDays = forecastDays;
        WeatherForecast result;
        result.city = city;
        result.current = daypick::domain::CurrentWeather{
            "2026-12-01T09:00", 1, true, 8.0, 7.0, 0.0, 10.0
        };
        for (int index = 0; index < forecastDays; ++index) {
            const int day = index + 1;
            result.days.push_back(DailyForecast{
                "2026-12-" + (day < 10 ? std::string("0") : std::string{}) +
                    std::to_string(day),
                1, 9.0, 4.0, 10.0, 0.0, 12.0, "2026-12-01T07:00", "2026-12-01T16:00"
            });
        }
        return result;
    }

    std::vector<City> cities{
        City{2643743, "London", "United Kingdom", "GB", "England",
             51.5072, -0.1276, "Europe/London"}
    };
    int searchCalls{0};
    int forecastCalls{0};
    int lastForecastDays{0};
    std::size_t lastLimit{0};
    std::string lastQuery;
    bool noSearchResults{false};
};

class WeatherServiceTest : public ::testing::Test {
protected:
    FakeWeatherProvider provider;
    WeatherService service{provider};
};

TEST_F(WeatherServiceTest, SearchesCitiesAndCachesResults) {
    const auto first = service.searchCities("London");
    const auto second = service.searchCities("London");

    ASSERT_EQ(first.size(), 1U);
    ASSERT_EQ(second.size(), 1U);
    EXPECT_EQ(first.front().name, "London");
    EXPECT_EQ(provider.searchCalls, 1);
}

TEST_F(WeatherServiceTest, TrimsCitySearchQuery) {
    const auto cities = service.searchCities("  London  ");

    ASSERT_EQ(cities.size(), 1U);
    EXPECT_EQ(provider.lastQuery, "London");
}

TEST_F(WeatherServiceTest, RejectsSearchQueryShorterThanTwoCharacters) {
    EXPECT_THROW(static_cast<void>(service.searchCities("L")), std::invalid_argument);
    EXPECT_EQ(provider.searchCalls, 0);
}

TEST_F(WeatherServiceTest, RejectsInvalidSearchLimit) {
    EXPECT_THROW(static_cast<void>(service.searchCities("London", 11)), std::invalid_argument);
    EXPECT_EQ(provider.searchCalls, 0);
}

TEST_F(WeatherServiceTest, ResolvesCityAndReturnsForecast) {
    const auto forecast = service.getForecast("London", 5);

    EXPECT_EQ(provider.searchCalls, 1);
    EXPECT_EQ(provider.forecastCalls, 1);
    EXPECT_EQ(provider.lastForecastDays, 5);
    EXPECT_EQ(forecast.city.name, "London");
    EXPECT_EQ(forecast.days.size(), 5U);
}

TEST_F(WeatherServiceTest, CachesForecast) {
    const auto first = service.getForecast("London", 3);
    const auto second = service.getForecast("London", 3);

    EXPECT_EQ(first.days.size(), 3U);
    EXPECT_EQ(second.days.size(), 3U);
    EXPECT_EQ(provider.searchCalls, 1);
    EXPECT_EQ(provider.forecastCalls, 1);
}

TEST_F(WeatherServiceTest, ThrowsWhenCityCannotBeResolved) {
    provider.noSearchResults = true;
    EXPECT_THROW(static_cast<void>(service.getForecast("Unknown City")), CityNotFoundError);
    EXPECT_EQ(provider.forecastCalls, 0);
}

TEST_F(WeatherServiceTest, RejectsForecastDaysOutsideProviderLimits) {
    const City city = provider.cities.front();
    EXPECT_THROW(static_cast<void>(service.getForecast(city, 0)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(service.getForecast(city, 17)), std::invalid_argument);
    EXPECT_EQ(provider.forecastCalls, 0);
}

TEST_F(WeatherServiceTest, RejectsInvalidCityCoordinates) {
    const City city{1, "Invalid", "", "", "", 120.0, 0.0, "auto"};
    EXPECT_THROW(static_cast<void>(service.getForecast(city)), std::invalid_argument);
}

TEST_F(WeatherServiceTest, IgnoresInvalidCitiesReturnedByProvider) {
    provider.cities.push_back(City{2, "Broken", "", "", "", 100.0, 0.0, "auto"});

    const auto cities = service.searchCities("London");
    ASSERT_EQ(cities.size(), 1U);
    EXPECT_EQ(cities.front().name, "London");
}

TEST_F(WeatherServiceTest, ClearCacheForcesNewProviderCalls) {
    const auto first = service.getForecast("London", 2);
    service.clearCache();
    const auto second = service.getForecast("London", 2);

    ASSERT_EQ(first.days.size(), 2U);
    ASSERT_EQ(second.days.size(), 2U);
    EXPECT_EQ(provider.searchCalls, 2);
    EXPECT_EQ(provider.forecastCalls, 2);
}
