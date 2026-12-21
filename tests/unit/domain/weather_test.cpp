#include "daypick/domain/weather.h"

#include <gtest/gtest.h>

using daypick::domain::City;
using daypick::domain::DailyForecast;
using daypick::domain::CurrentWeather;

TEST(CityValidation, AcceptsValidCoordinates) {
    const City city{123, "London", "United Kingdom", "GB", "England",
                    51.5072, -0.1276, "Europe/London"};

    EXPECT_TRUE(city.isValid());
    EXPECT_EQ(city.displayName(), "London, England, United Kingdom");
}

TEST(CityValidation, RejectsCoordinatesOutsideGeographicBounds) {
    const City city{123, "Invalid", "", "", "", 91.0, 0.0, "auto"};
    EXPECT_FALSE(city.isValid());
}

TEST(DailyForecastValidation, AcceptsValidDailyForecast) {
    const DailyForecast day{
        "2026-12-01", 2, 8.5, 4.0, 20.0, 0.2, 15.0,
        "2026-12-01T07:45", "2026-12-01T16:00"
    };

    EXPECT_TRUE(day.isValid());
    EXPECT_EQ(day.descriptionRu(), "Переменная облачность");
}

TEST(DailyForecastValidation, RejectsMinimumTemperatureAboveMaximum) {
    const DailyForecast day{
        "2026-12-01", 0, 4.0, 8.0, 0.0, 0.0, 5.0, "", ""
    };

    EXPECT_FALSE(day.isValid());
}

TEST(DailyForecastValidation, RejectsPrecipitationProbabilityAboveOneHundred) {
    const DailyForecast day{
        "2026-12-01", 61, 8.0, 4.0, 101.0, 2.0, 10.0, "", ""
    };

    EXPECT_FALSE(day.isValid());
}

TEST(DailyForecastDescription, HandlesThunderstormWithHail) {
    const DailyForecast day{"2026-12-01", 99};
    EXPECT_EQ(day.descriptionRu(), "Гроза с градом");
}


TEST(CurrentWeatherValidation, AcceptsCurrentConditions) {
    const CurrentWeather current{
        "2026-12-01T09:00", 2, true, 7.5, 6.0, 0.0, 8.0
    };

    EXPECT_TRUE(current.isValid());
    EXPECT_EQ(current.descriptionRu(), "Переменная облачность");
}

TEST(CurrentWeatherValidation, RejectsNegativePrecipitation) {
    const CurrentWeather current{
        "2026-12-01T09:00", 61, true, 7.5, 6.0, -1.0, 8.0
    };

    EXPECT_FALSE(current.isValid());
}
