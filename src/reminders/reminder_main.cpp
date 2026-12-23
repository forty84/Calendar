#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "daypick/infrastructure/database/sqlite_database.h"
#include "daypick/infrastructure/notifications/windows_toast_notification_provider.h"
#include "daypick/infrastructure/repositories/sqlite_event_reminder_delivery_repository.h"
#include "daypick/infrastructure/repositories/sqlite_event_repository.h"
#include "daypick/services/event_reminder_service.h"

#include <windows.h>
#include <shellapi.h>
#include <winrt/base.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

std::wstring utf8ToWide(const std::string& value) {
    if (value.empty()) {
        return {};
    }
    const int requiredLength = MultiByteToWideChar(
        CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (requiredLength <= 0) {
        return L"Не удалось преобразовать текст ошибки.";
    }
    std::wstring result(static_cast<std::size_t>(requiredLength), L'\0');
    const int convertedLength = MultiByteToWideChar(
        CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
        result.data(), requiredLength);
    if (convertedLength != requiredLength) {
        return L"Не удалось преобразовать текст ошибки.";
    }
    return result;
}

std::filesystem::path logPathFor(const std::filesystem::path& databasePath) {
    return databasePath.parent_path() / "daypick_reminder.log";
}

void writeLog(const std::filesystem::path& path, const std::string& message) {
    try {
        std::ofstream log(path, std::ios::app);
        if (log) {
            log << message << '\n';
        }
    } catch (...) {
        // Logging must not terminate the reminder worker.
    }
}

std::chrono::local_time<std::chrono::minutes> currentLocalTime() {
    SYSTEMTIME systemTime{};
    GetLocalTime(&systemTime);

    using namespace std::chrono;
    const year_month_day date{
        year{static_cast<int>(systemTime.wYear)},
        month{static_cast<unsigned>(systemTime.wMonth)},
        day{static_cast<unsigned>(systemTime.wDay)}
    };
    return local_days{date} + hours{static_cast<int>(systemTime.wHour)} +
           minutes{static_cast<int>(systemTime.wMinute)};
}

std::string describeResult(const daypick::services::EventReminderDispatchResult& result) {
    return "Reminder check completed. Sent: " + std::to_string(result.sentCount) +
           ", failed: " + std::to_string(result.failedCount);
}

int runOneCheck(const std::filesystem::path& databasePath,
                const std::filesystem::path& logPath) {
    SetLastError(ERROR_SUCCESS);
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\DayPick.EventReminderWorker");
    if (mutex == nullptr) {
        writeLog(logPath, "Could not create the single-instance mutex for a one-shot check.");
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        writeLog(logPath, "One-shot check skipped because the reminder worker is already running.");
        return 0;
    }

    const auto releaseMutex = [&mutex] {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
        mutex = nullptr;
    };

    try {
        daypick::infrastructure::SqliteDatabase database(databasePath.string());
        daypick::infrastructure::SqliteEventRepository events(database);
        daypick::infrastructure::SqliteEventReminderDeliveryRepository deliveries(database);
        daypick::infrastructure::WindowsToastNotificationProvider notifications;
        daypick::services::EventReminderService reminderService(events, deliveries, notifications);

        const auto result = reminderService.processDueReminders(currentLocalTime());
        writeLog(logPath, describeResult(result));
        for (const auto& error : result.errors) {
            writeLog(logPath, "Reminder error: " + error);
        }
        releaseMutex();
        return result.failedCount == 0 ? 0 : 1;
    } catch (...) {
        releaseMutex();
        throw;
    }
}

int runWorker(const std::filesystem::path& databasePath) {
    const std::filesystem::path logPath = logPathFor(databasePath);

    SetLastError(ERROR_SUCCESS);
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\DayPick.EventReminderWorker");
    if (mutex == nullptr) {
        writeLog(logPath, "Could not create the single-instance mutex.");
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    const auto releaseMutex = [&mutex] {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
        mutex = nullptr;
    };

    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        writeLog(logPath, "DayPick reminder worker started.");

        daypick::infrastructure::SqliteDatabase database(databasePath.string());
        daypick::infrastructure::SqliteEventRepository events(database);
        daypick::infrastructure::SqliteEventReminderDeliveryRepository deliveries(database);
        daypick::infrastructure::WindowsToastNotificationProvider notifications;
        daypick::services::EventReminderService reminderService(events, deliveries, notifications);

        while (true) {
            try {
                const auto result = reminderService.processDueReminders(currentLocalTime());
                if (result.sentCount > 0 || result.failedCount > 0) {
                    writeLog(logPath, describeResult(result));
                }
                for (const auto& error : result.errors) {
                    writeLog(logPath, "Reminder error: " + error);
                }
            } catch (const std::exception& error) {
                writeLog(logPath, std::string("Reminder cycle failed: ") + error.what());
            }

            std::this_thread::sleep_for(30s);
        }
    } catch (const std::exception& error) {
        writeLog(logPath, std::string("Reminder worker stopped: ") + error.what());
        releaseMutex();
        return 1;
    }
}

std::vector<std::wstring> readArguments() {
    int argumentCount = 0;
    LPWSTR* rawArguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if (rawArguments == nullptr) {
        return {};
    }

    std::vector<std::wstring> arguments;
    arguments.reserve(static_cast<std::size_t>(argumentCount));
    for (int index = 0; index < argumentCount; ++index) {
        arguments.emplace_back(rawArguments[index]);
    }
    LocalFree(rawArguments);
    return arguments;
}

void showError(const std::wstring& message) {
    MessageBoxW(nullptr, message.c_str(), L"DayPick Reminders", MB_OK | MB_ICONERROR);
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const std::vector<std::wstring> arguments = readArguments();
    if (arguments.size() < 2) {
        showError(L"Использование:\n"
                  L"daypick_reminder.exe --install-shortcut <путь-к-базе>\n"
                  L"daypick_reminder.exe --run <путь-к-базе>\n"
                  L"daypick_reminder.exe --check-once <путь-к-базе>\n"
                  L"daypick_reminder.exe --test-notification");
        return 1;
    }

    const std::wstring& mode = arguments[1];
    if (mode == L"--install-shortcut") {
        if (arguments.size() < 3) {
            showError(L"Не указан путь к базе data\\daypick.db.");
            return 1;
        }
        std::string error;
        if (!daypick::infrastructure::installDayPickNotificationShortcut(
                std::filesystem::path(arguments[2]), &error)) {
            showError(utf8ToWide(error));
            return 1;
        }
        MessageBoxW(nullptr,
                    L"Ярлык DayPick Reminders добавлен в меню «Пуск».",
                    L"DayPick Reminders",
                    MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    if (mode == L"--test-notification") {
        try {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
            daypick::infrastructure::WindowsToastNotificationProvider notifications;
            daypick::infrastructure::EventReminderNotification notification{
                0, "", "test", "Проверка уведомлений DayPick",
                "Системные уведомления Windows настроены правильно."
            };
            std::string error;
            if (!notifications.show(notification, &error)) {
                showError(utf8ToWide(error));
                return 1;
            }
            return 0;
        } catch (const std::exception& error) {
            showError(utf8ToWide(error.what()));
            return 1;
        }
    }

    if (arguments.size() < 3) {
        showError(L"Не указан путь к базе данных.");
        return 1;
    }

    const std::filesystem::path databasePath(arguments[2]);
    if (mode == L"--check-once") {
        try {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
            return runOneCheck(databasePath, logPathFor(databasePath));
        } catch (const std::exception& error) {
            showError(utf8ToWide(error.what()));
            return 1;
        }
    }

    if (mode == L"--run") {
        return runWorker(databasePath);
    }

    showError(L"Неизвестный режим запуска DayPick Reminders.");
    return 1;
}
