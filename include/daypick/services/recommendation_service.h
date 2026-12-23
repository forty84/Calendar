#pragma once

#include "daypick/domain/recommendation.h"
#include "daypick/services/activity_profile_service.h"
#include "daypick/services/horoscope_service.h"
#include "daypick/services/settings_service.h"
#include "daypick/services/weather_outlook_service.h"
#include "daypick/services/weather_service.h"

namespace daypick::services {

/** @brief Ranks dates for an activity using weather and saved weekday preferences. */
class RecommendationService {
public:
    RecommendationService(WeatherService& weatherService,
                          IWeatherOutlookService& weatherOutlookService,
                          SettingsService& settingsService,
                          HoroscopeService& horoscopeService);
    RecommendationService(WeatherService& weatherService,
                          IWeatherOutlookService& weatherOutlookService,
                          SettingsService& settingsService,
                          HoroscopeService& horoscopeService,
                          ActivityProfileService* activityProfileService);

    [[nodiscard]] domain::RecommendationResult recommend(
        const domain::RecommendationRequest& request);

private:
    WeatherService& weatherService_;
    IWeatherOutlookService& weatherOutlookService_;
    SettingsService& settingsService_;
    HoroscopeService& horoscopeService_;
    ActivityProfileService* activityProfileService_{nullptr};
};

} // namespace daypick::services
