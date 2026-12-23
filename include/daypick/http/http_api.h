#pragma once

#include "daypick/services/calendar_service.h"
#include "daypick/services/settings_service.h"
#include "daypick/services/weather_service.h"
#include "daypick/services/horoscope_service.h"
#include "daypick/services/recommendation_service.h"
#include "daypick/services/activity_profile_service.h"

#include <httplib.h>

namespace daypick::http {

/**
 * @brief Registers the DayPick calendar REST API on an HTTP server.
 *
 * The class adapts HTTP and JSON requests to DayPick services. It does not own
 * the HTTP server or the services; all referenced objects must outlive this adapter.
 */
class HttpApi {
public:
    HttpApi(httplib::Server& server,
            services::CalendarService& calendarService,
            services::SettingsService& settingsService,
            services::WeatherService& weatherService,
            services::HoroscopeService& horoscopeService);
    HttpApi(httplib::Server& server,
            services::CalendarService& calendarService,
            services::SettingsService& settingsService,
            services::WeatherService& weatherService,
            services::HoroscopeService& horoscopeService,
            services::RecommendationService& recommendationService);
    HttpApi(httplib::Server& server,
            services::CalendarService& calendarService,
            services::SettingsService& settingsService,
            services::WeatherService& weatherService,
            services::HoroscopeService& horoscopeService,
            services::RecommendationService& recommendationService,
            services::ActivityProfileService& activityProfileService);

    /** @brief Registers all currently implemented API routes. */
    void registerRoutes();

private:
    httplib::Server& server_;
    services::CalendarService& calendarService_;
    services::SettingsService& settingsService_;
    services::WeatherService& weatherService_;
    services::HoroscopeService& horoscopeService_;
    services::RecommendationService* recommendationService_{nullptr};
    services::ActivityProfileService* activityProfileService_{nullptr};
};

} // namespace daypick::http
