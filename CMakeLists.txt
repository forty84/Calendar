cmake_minimum_required(VERSION 4.3)

project(DayPick VERSION 0.6.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DAYPICK_BUILD_TESTS "Build DayPick unit and HTTP API tests" ON)

find_package(SQLite3 REQUIRED)
find_package(httplib CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Threads REQUIRED)

add_library(daypick_core
    src/domain/event.cpp
    src/domain/user_settings.cpp
    src/domain/weather.cpp
    src/domain/weather_outlook.cpp
    src/domain/activity_profile.cpp
    src/domain/horoscope.cpp
    src/infrastructure/database/sqlite_database.cpp
    src/infrastructure/repositories/sqlite_event_repository.cpp
    src/infrastructure/repositories/sqlite_event_reminder_delivery_repository.cpp
    src/infrastructure/repositories/sqlite_user_settings_repository.cpp
    src/infrastructure/repositories/sqlite_horoscope_usage_repository.cpp
    src/infrastructure/repositories/sqlite_activity_profile_repository.cpp
    src/services/calendar_service.cpp
    src/services/event_reminder_service.cpp
    src/services/settings_service.cpp
    src/services/weather_service.cpp
    src/services/weather_outlook_service.cpp
    src/services/activity_profile_service.cpp
    src/services/recommendation_service.cpp
    src/services/horoscope_service.cpp
)

add_library(DayPick::Core ALIAS daypick_core)

target_include_directories(daypick_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(daypick_core
    PUBLIC
        SQLite3::SQLite3
)

add_library(daypick_weather_provider
    src/infrastructure/weather/http_transport.cpp
    src/infrastructure/weather/open_meteo_provider.cpp
    src/infrastructure/weather/open_meteo_seasonal_provider.cpp
    src/infrastructure/weather/open_meteo_climate_provider.cpp
    src/infrastructure/weather/open_meteo_historical_provider.cpp
)

add_library(DayPick::WeatherProvider ALIAS daypick_weather_provider)

target_include_directories(daypick_weather_provider
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(daypick_weather_provider
    PUBLIC
        DayPick::Core
    PRIVATE
        httplib::httplib
        nlohmann_json::nlohmann_json
)

if(WIN32)
    target_link_libraries(daypick_weather_provider PRIVATE winhttp)
    target_compile_definitions(daypick_weather_provider PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
    find_package(OpenSSL REQUIRED)
    target_compile_definitions(daypick_weather_provider PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)
    target_link_libraries(daypick_weather_provider PRIVATE OpenSSL::SSL OpenSSL::Crypto)
endif()

add_library(daypick_horoscope_provider
    src/infrastructure/horoscope/astroway_horoscope_provider.cpp
    src/infrastructure/horoscope/astrology_api_horoscope_provider.cpp
)

add_library(DayPick::HoroscopeProvider ALIAS daypick_horoscope_provider)

target_include_directories(daypick_horoscope_provider
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(daypick_horoscope_provider
    PUBLIC
        DayPick::Core
        DayPick::WeatherProvider
    PRIVATE
        nlohmann_json::nlohmann_json
)

add_library(daypick_http
    src/http/http_api.cpp
)

add_library(DayPick::Http ALIAS daypick_http)

target_include_directories(daypick_http
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(daypick_http
    PUBLIC
        DayPick::Core
        nlohmann_json::nlohmann_json
        httplib::httplib
)

add_executable(daypick_server src/main.cpp)

if(WIN32)
    add_executable(daypick_reminder WIN32
        src/reminders/reminder_main.cpp
        src/infrastructure/notifications/windows_toast_notification_provider.cpp
    )
    target_link_libraries(daypick_reminder
        PRIVATE
            DayPick::Core
            Threads::Threads
            RuntimeObject
            windowsapp
            propsys
            ole32
            shell32
            user32
    )
    target_compile_definitions(daypick_reminder PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
target_link_libraries(daypick_server
    PRIVATE
        DayPick::Http
        DayPick::WeatherProvider
        DayPick::HoroscopeProvider
        Threads::Threads
)

if(MSVC)
    target_compile_options(daypick_http PRIVATE /W4 /permissive-)
    target_compile_options(daypick_server PRIVATE /W4 /permissive-)
    if(WIN32)
        target_compile_options(daypick_reminder PRIVATE /W4 /permissive- /utf-8)
    endif()

    target_compile_options(daypick_core PRIVATE /W4 /permissive-)
    target_compile_options(daypick_weather_provider PRIVATE /W4 /permissive-)
    target_compile_options(daypick_horoscope_provider PRIVATE /W4 /permissive-)
else()
    target_compile_options(daypick_http PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(daypick_server PRIVATE -Wall -Wextra -Wpedantic)
    if(WIN32)
        target_compile_options(daypick_reminder PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    target_compile_options(daypick_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(daypick_weather_provider PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(daypick_horoscope_provider PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(DAYPICK_BUILD_TESTS)
    find_package(GTest CONFIG REQUIRED)
    enable_testing()

    add_executable(daypick_unit_tests
        tests/unit/domain/event_test.cpp
        tests/unit/services/event_reminder_service_test.cpp
        tests/unit/infrastructure/sqlite_event_reminder_delivery_repository_test.cpp
        tests/unit/domain/user_settings_test.cpp
        tests/unit/domain/weather_test.cpp
        tests/unit/domain/activity_profile_test.cpp
        tests/unit/infrastructure/sqlite_event_repository_test.cpp
        tests/unit/infrastructure/sqlite_user_settings_repository_test.cpp
        tests/unit/infrastructure/sqlite_horoscope_usage_repository_test.cpp
        tests/unit/infrastructure/sqlite_activity_profile_repository_test.cpp
        tests/unit/infrastructure/open_meteo_provider_test.cpp
        tests/unit/infrastructure/open_meteo_seasonal_provider_test.cpp
        tests/unit/infrastructure/open_meteo_climate_provider_test.cpp
        tests/unit/infrastructure/open_meteo_historical_provider_test.cpp
        tests/unit/infrastructure/astrology_api_horoscope_provider_test.cpp
        tests/unit/infrastructure/astrology_api_transport_error_test.cpp
        tests/unit/infrastructure/astroway_horoscope_provider_test.cpp
        tests/unit/services/calendar_service_test.cpp
        tests/unit/services/settings_service_test.cpp
        tests/unit/services/cache_test.cpp
        tests/unit/services/weather_service_test.cpp
        tests/unit/services/weather_outlook_service_test.cpp
        tests/unit/services/activity_profile_service_test.cpp
        tests/unit/services/recommendation_service_test.cpp
        tests/unit/services/horoscope_service_test.cpp
        tests/unit/services/horoscope_usage_limit_test.cpp
    )

    target_link_libraries(daypick_unit_tests
        PRIVATE
            DayPick::Core
            DayPick::WeatherProvider
            DayPick::HoroscopeProvider
            GTest::gtest_main
            Threads::Threads
    )

    add_executable(daypick_http_tests
        tests/unit/http/http_api_test.cpp
        tests/unit/http/recommendation_http_api_test.cpp
    )
    target_link_libraries(daypick_http_tests
        PRIVATE
            DayPick::Http
            GTest::gtest_main
            Threads::Threads
    )

    if(MSVC)
        target_compile_options(daypick_http_tests PRIVATE /W4 /permissive-)
        target_compile_options(daypick_unit_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(daypick_http_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(daypick_unit_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    include(GoogleTest)
    gtest_discover_tests(daypick_unit_tests)
    gtest_discover_tests(daypick_http_tests)
endif()
