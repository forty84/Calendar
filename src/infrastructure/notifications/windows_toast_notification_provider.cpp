#include "daypick/infrastructure/notifications/windows_toast_notification_provider.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <knownfolders.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <propvarutil.h>
#include <propkey.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.Notifications.h>

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#pragma comment(lib, "RuntimeObject.lib")
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

namespace daypick::infrastructure {
namespace {

constexpr wchar_t APP_USER_MODEL_ID[] = L"DayPick.Calendar.Reminders";
constexpr wchar_t SHORTCUT_NAME[] = L"DayPick Reminders.lnk";

std::wstring utf8ToWide(const std::string& value) {
    if (value.empty()) {
        return {};
    }

    const int requiredLength = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (requiredLength == 0) {
        throw std::runtime_error("Cannot convert notification text from UTF-8 to UTF-16");
    }

    std::wstring result(static_cast<std::size_t>(requiredLength), L'\0');
    const int convertedLength = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
        result.data(), requiredLength);
    if (convertedLength != requiredLength) {
        throw std::runtime_error("Notification text conversion was incomplete");
    }
    return result;
}

std::wstring escapeXml(const std::wstring& value) {
    std::wstring result;
    result.reserve(value.size());
    for (const wchar_t character : value) {
        if (character < 0x20 && character != L'\t' &&
            character != L'\n' && character != L'\r') {
            continue;
        }
        switch (character) {
        case L'&':
            result += L"&amp;";
            break;
        case L'<':
            result += L"&lt;";
            break;
        case L'>':
            result += L"&gt;";
            break;
        case L'\'':
            result += L"&apos;";
            break;
        case L'"':
            result += L"&quot;";
            break;
        default:
            result.push_back(character);
            break;
        }
    }
    return result;
}

std::string hresultMessage(HRESULT result) {
    return "Windows shortcut registration failed (HRESULT " +
           std::to_string(static_cast<unsigned long>(result)) + ")";
}

bool setShortcutAppId(IPropertyStore* propertyStore) {
    PROPVARIANT value;
    PropVariantInit(&value);
    const HRESULT valueResult = InitPropVariantFromString(APP_USER_MODEL_ID, &value);
    if (FAILED(valueResult)) {
        return false;
    }

    const HRESULT setResult = propertyStore->SetValue(PKEY_AppUserModel_ID, value);
    PropVariantClear(&value);
    return SUCCEEDED(setResult) && SUCCEEDED(propertyStore->Commit());
}

} // namespace

bool WindowsToastNotificationProvider::show(
    const EventReminderNotification& notification,
    std::string* error) {
    try {
        const std::wstring title = escapeXml(utf8ToWide(notification.title));
        const std::wstring message = escapeXml(utf8ToWide(notification.message));
        const std::wstring xml =
            L"<toast><visual><binding template=\"ToastGeneric\">"
            L"<text>" + title + L"</text><text>" + message +
            L"</text></binding></visual></toast>";

        winrt::Windows::Data::Xml::Dom::XmlDocument document;
        document.LoadXml(xml);

        winrt::Windows::UI::Notifications::ToastNotification toast{document};
        const auto notifier =
            winrt::Windows::UI::Notifications::ToastNotificationManager::CreateToastNotifier(
                winrt::hstring{APP_USER_MODEL_ID});
        notifier.Show(toast);

        if (error != nullptr) {
            error->clear();
        }
        return true;
    } catch (const winrt::hresult_error&) {
        if (error != nullptr) {
            *error = "Windows Runtime failed to display the notification";
        }
        return false;
    } catch (const std::exception& exception) {
        if (error != nullptr) {
            *error = exception.what();
        }
        return false;
    }
}

bool installDayPickNotificationShortcut(const std::filesystem::path& databasePath,
                                        std::string* error) {
    const HRESULT initialization = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldUninitialize = SUCCEEDED(initialization);
    if (FAILED(initialization) && initialization != RPC_E_CHANGED_MODE) {
        if (error != nullptr) {
            *error = hresultMessage(initialization);
        }
        return false;
    }

    const auto finish = [shouldUninitialize](bool result) {
        if (shouldUninitialize) {
            CoUninitialize();
        }
        return result;
    };

    PWSTR programsFolder = nullptr;
    const HRESULT folderResult = SHGetKnownFolderPath(
        FOLDERID_Programs, KF_FLAG_CREATE, nullptr, &programsFolder);
    if (FAILED(folderResult)) {
        if (error != nullptr) {
            *error = hresultMessage(folderResult);
        }
        return finish(false);
    }

    const std::filesystem::path shortcutPath =
        std::filesystem::path(programsFolder) / SHORTCUT_NAME;
    CoTaskMemFree(programsFolder);

    const std::filesystem::path absoluteDatabasePath = std::filesystem::absolute(databasePath);
    const std::filesystem::path workingDirectory =
        absoluteDatabasePath.parent_path().parent_path();

    wchar_t executablePath[MAX_PATH]{};
    const DWORD executableLength = GetModuleFileNameW(nullptr, executablePath, MAX_PATH);
    if (executableLength == 0 || executableLength >= MAX_PATH) {
        if (error != nullptr) {
            *error = "Cannot determine the DayPick reminder executable path";
        }
        return finish(false);
    }

    IShellLinkW* shellLink = nullptr;
    HRESULT result = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&shellLink));
    if (FAILED(result)) {
        if (error != nullptr) {
            *error = hresultMessage(result);
        }
        return finish(false);
    }

    const std::wstring databaseArgument = L"--run \"" + absoluteDatabasePath.wstring() + L"\"";
    result = shellLink->SetPath(executablePath);
    if (SUCCEEDED(result)) {
        result = shellLink->SetArguments(databaseArgument.c_str());
    }
    if (SUCCEEDED(result)) {
        result = shellLink->SetWorkingDirectory(workingDirectory.wstring().c_str());
    }

    IPropertyStore* propertyStore = nullptr;
    if (SUCCEEDED(result)) {
        result = shellLink->QueryInterface(IID_PPV_ARGS(&propertyStore));
    }
    if (SUCCEEDED(result) && !setShortcutAppId(propertyStore)) {
        result = E_FAIL;
    }
    if (propertyStore != nullptr) {
        propertyStore->Release();
    }

    IPersistFile* persistFile = nullptr;
    if (SUCCEEDED(result)) {
        result = shellLink->QueryInterface(IID_PPV_ARGS(&persistFile));
    }
    if (SUCCEEDED(result)) {
        result = persistFile->Save(shortcutPath.c_str(), TRUE);
    }
    if (persistFile != nullptr) {
        persistFile->Release();
    }
    shellLink->Release();

    if (FAILED(result)) {
        if (error != nullptr) {
            *error = hresultMessage(result);
        }
        return finish(false);
    }

    if (error != nullptr) {
        error->clear();
    }
    return finish(true);
}

} // namespace daypick::infrastructure
