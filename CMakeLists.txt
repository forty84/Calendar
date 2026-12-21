cmake_minimum_required(VERSION 4.3)

project(DayPick VERSION 0.6.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DAYPICK_BUILD_TESTS "Build DayPick unit tests" ON)

find_package(SQLite3 REQUIRED)

add_library(daypick_core
    src/domain/event.cpp
    src/domain/user_settings.cpp
    src/infrastructure/database/sqlite_database.cpp
    src/infrastructure/repositories/sqlite_event_repository.cpp
    src/infrastructure/repositories/sqlite_user_settings_repository.cpp
    src/services/calendar_service.cpp
    src/services/settings_service.cpp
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

if(MSVC)
    target_compile_options(daypick_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(daypick_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(DAYPICK_BUILD_TESTS)
    find_package(GTest CONFIG REQUIRED)
    enable_testing()

    add_executable(daypick_unit_tests
        tests/unit/domain/event_test.cpp
        tests/unit/domain/user_settings_test.cpp
        tests/unit/infrastructure/sqlite_event_repository_test.cpp
        tests/unit/infrastructure/sqlite_user_settings_repository_test.cpp
        tests/unit/services/calendar_service_test.cpp
        tests/unit/services/settings_service_test.cpp
    )

    target_link_libraries(daypick_unit_tests
        PRIVATE
            DayPick::Core
            GTest::gtest_main
    )

    if(MSVC)
        target_compile_options(daypick_unit_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(daypick_unit_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    include(GoogleTest)
    gtest_discover_tests(daypick_unit_tests)
endif()