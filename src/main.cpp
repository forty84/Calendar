#include "daypick/http/http_api.h"
#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/repositories/sqlite_event_repository.h"
#include "daypick/infrastructure/repositories/sqlite_user_settings_repository.h"
#include "daypick/infrastructure/repositories/sqlite_horoscope_usage_repository.h"
#include "daypick/infrastructure/repositories/sqlite_activity_profile_repository.h"
#include "daypick/infrastructure/weather/http_transport.h"
#include "daypick/infrastructure/weather/open_meteo_provider.h"
#include "daypick/infrastructure/weather/open_meteo_seasonal_provider.h"
#include "daypick/infrastructure/weather/open_meteo_climate_provider.h"
#include "daypick/infrastructure/weather/open_meteo_historical_provider.h"
#include "daypick/infrastructure/horoscope/astrology_api_horoscope_provider.h"
#include "daypick/services/calendar_service.h"
#include "daypick/services/settings_service.h"
#include "daypick/services/weather_service.h"
#include "daypick/services/horoscope_service.h"
#include "daypick/services/weather_outlook_service.h"
#include "daypick/services/recommendation_service.h"
#include "daypick/services/activity_profile_service.h"

#include <httplib.h>

#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

std::string readEnvironmentVariable(const char* name) {
#ifdef _MSC_VER
    char* buffer = nullptr;
    std::size_t bufferSize = 0;
    const auto status = _dupenv_s(&buffer, &bufferSize, name);
    if (status != 0 || buffer == nullptr) {
        return {};
    }

    std::string value(buffer);
    std::free(buffer);
    return value;
#else
    const char* value = std::getenv(name);
    return value == nullptr ? std::string{} : std::string{value};
#endif
}

int readInitialHoroscopeUsage() {
    const std::string configured = readEnvironmentVariable("ASTROLOGY_API_MONTHLY_USED");
    if (configured.empty()) {
        return 0;
    }

    int used = 0;
    const char* begin = configured.data();
    const char* end = begin + configured.size();
    const auto [position, error] = std::from_chars(begin, end, used);
    if (error != std::errc{} || position != end || used < 0 || used > 50) {
        throw std::runtime_error(
            "ASTROLOGY_API_MONTHLY_USED must be an integer from 0 to 50");
    }
    return used;
}

} // namespace

int main(int argc, char* argv[]) {
    const std::string databasePath = argc >= 2 ? argv[1] : "data/daypick.db";
    const int port = argc >= 3 ? std::stoi(argv[2]) : 8080;

    if (port < 1 || port > 65535) {
        std::cerr << "Port must be between 1 and 65535.\n";
        return 1;
    }

    try {
        const std::filesystem::path path(databasePath);
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }

        daypick::infrastructure::SqliteDatabase database(databasePath);
        daypick::infrastructure::SqliteEventRepository repository(database);
        daypick::services::CalendarService calendarService(repository);
        daypick::infrastructure::SqliteUserSettingsRepository settingsRepository(database);
        daypick::infrastructure::SqliteHoroscopeUsageRepository horoscopeUsageRepository(database);
        daypick::infrastructure::SqliteActivityProfileRepository activityProfileRepository(database);
        daypick::services::ActivityProfileService activityProfileService(activityProfileRepository);
        const std::string currentMonth = daypick::services::HoroscopeService::currentDate().substr(0, 7);
        horoscopeUsageRepository.ensureMonth(currentMonth, readInitialHoroscopeUsage());
        std::cout << "Astrology API monthly usage: "
                  << horoscopeUsageRepository.getRequestCount(currentMonth) << "/50\n";
        daypick::services::SettingsService settingsService(settingsRepository);
        daypick::infrastructure::PlatformHttpsTransport httpsTransport;
        daypick::infrastructure::OpenMeteoProvider weatherProvider(httpsTransport);
        daypick::services::WeatherService weatherService(weatherProvider);
        const std::string horoscopeApiKey = readEnvironmentVariable("ASTROLOGY_API_KEY");
        if (horoscopeApiKey.empty()) {
            std::cout << "Horoscope API key is not configured. Set ASTROLOGY_API_KEY "
                         "to enable horoscope requests.\n";
        }
        daypick::infrastructure::AstrologyApiHoroscopeProvider horoscopeProvider(
            httpsTransport, horoscopeApiKey);
        daypick::services::HoroscopeService horoscopeService(horoscopeProvider,
                                                              &horoscopeUsageRepository);

        daypick::infrastructure::OpenMeteoSeasonalProvider seasonalWeatherProvider(httpsTransport);
        daypick::infrastructure::OpenMeteoClimateProvider climateWeatherProvider(httpsTransport);
        daypick::infrastructure::OpenMeteoHistoricalProvider historicalWeatherProvider(httpsTransport);
        daypick::services::WeatherOutlookService weatherOutlookService(
            weatherService, seasonalWeatherProvider, climateWeatherProvider,
            historicalWeatherProvider);
        daypick::services::RecommendationService recommendationService(
            weatherService, weatherOutlookService, settingsService, horoscopeService,
            &activityProfileService);

        httplib::Server server;
        const std::filesystem::path webDirectory = std::filesystem::current_path() / "web";
        if (std::filesystem::is_directory(webDirectory)) {
            if (!server.set_mount_point("/", webDirectory.string())) {
                std::cerr << "Could not mount the DayPick frontend directory: "
                          << webDirectory.string() << '\n';
                return 1;
            }
        } else {
            std::cout << "Frontend directory is not present yet. The HTTP API will remain available.\n";
        }

        daypick::http::HttpApi api(server, calendarService, settingsService, weatherService,
                                   horoscopeService, recommendationService,
                                   activityProfileService);
        api.registerRoutes();
        server.set_payload_max_length(1024 * 1024);

        std::cout << "DayPick server is starting at http://127.0.0.1:" << port << '\n';
        std::cout << "Health check: http://127.0.0.1:" << port << "/api/health\n";
        std::cout << "Press Ctrl+C to stop the server.\n";

        if (!server.listen("127.0.0.1", port)) {
            std::cerr << "Could not start DayPick server. The port may already be in use.\n";
            return 1;
        }
    } catch (const std::exception& error) {
        std::cerr << "DayPick failed to start: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
