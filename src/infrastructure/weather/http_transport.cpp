#include "daypick/infrastructure/weather/http_transport.h"

#include "daypick/infrastructure/weather/weather_provider_error.h"

#include <limits>
#include <string>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <httplib.h>
#endif

namespace daypick::infrastructure {

#ifdef _WIN32
namespace {

class InternetHandle final {
public:
    explicit InternetHandle(HINTERNET handle = nullptr) noexcept : handle_(handle) {}
    ~InternetHandle() {
        if (handle_ != nullptr) {
            WinHttpCloseHandle(handle_);
        }
    }

    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;

    InternetHandle(InternetHandle&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)) {}
    InternetHandle& operator=(InternetHandle&& other) noexcept {
        if (this != &other) {
            if (handle_ != nullptr) {
                WinHttpCloseHandle(handle_);
            }
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] HINTERNET get() const noexcept { return handle_; }
    [[nodiscard]] explicit operator bool() const noexcept { return handle_ != nullptr; }

private:
    HINTERNET handle_;
};

std::wstring utf8ToWide(const std::string& value) {
    if (value.empty()) {
        return {};
    }

    if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw WeatherProviderError("HTTPS request data is too large");
    }

    const int requiredLength = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0);
    if (requiredLength <= 0) {
        throw WeatherProviderError("HTTPS request contains invalid UTF-8 data");
    }

    std::wstring result(static_cast<std::size_t>(requiredLength), L'\0');
    const int convertedLength = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), requiredLength);
    if (convertedLength != requiredLength) {
        throw WeatherProviderError("Could not convert HTTPS request to UTF-16");
    }
    return result;
}

[[noreturn]] void throwWinHttpError(const std::string& operation) {
    const DWORD error = GetLastError();
    throw WeatherProviderError(operation + " failed (WinHTTP error " +
                               std::to_string(error) + ")");
}

HttpResponse sendWindowsRequest(const std::string& host,
                                const std::string& path,
                                const wchar_t* method,
                                const std::string& body,
                                const HttpHeaders& headers) {
    if (body.size() > static_cast<std::size_t>(std::numeric_limits<DWORD>::max())) {
        throw WeatherProviderError("HTTPS request body is too large");
    }

    const std::wstring wideHost = utf8ToWide(host);
    const std::wstring widePath = utf8ToWide(path);

    std::wstring wideHeaders;
    for (const auto& [name, value] : headers) {
        wideHeaders += utf8ToWide(name);
        wideHeaders += L": ";
        wideHeaders += utf8ToWide(value);
        wideHeaders += L"\r\n";
    }

    InternetHandle session(WinHttpOpen(
        L"DayPick/0.6.5",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0));
    if (!session) {
        throwWinHttpError("WinHttpOpen");
    }

    if (!WinHttpSetTimeouts(session.get(), 10000, 10000, 30000, 30000)) {
        throwWinHttpError("WinHttpSetTimeouts");
    }

    InternetHandle connection(WinHttpConnect(
        session.get(), wideHost.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection) {
        throwWinHttpError("WinHttpConnect");
    }

    InternetHandle request(WinHttpOpenRequest(
        connection.get(), method, widePath.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        WINHTTP_FLAG_SECURE));
    if (!request) {
        throwWinHttpError("WinHttpOpenRequest");
    }

    if (method[0] == L'P' && headers.find("Content-Type") == headers.end()) {
        wideHeaders += L"Content-Type: application/json\r\n";
    }
    if (method[0] == L'P' && headers.find("Accept") == headers.end()) {
        wideHeaders += L"Accept: application/json\r\n";
    }

    const DWORD headerLength = wideHeaders.empty()
        ? 0U : static_cast<DWORD>(wideHeaders.size());
    const DWORD bodyLength = static_cast<DWORD>(body.size());
    LPVOID bodyData = body.empty() ? WINHTTP_NO_REQUEST_DATA
                                   : const_cast<char*>(body.data());

    if (!WinHttpSendRequest(
            request.get(),
            wideHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wideHeaders.c_str(),
            headerLength,
            bodyData,
            bodyLength,
            bodyLength,
            0)) {
        throwWinHttpError("WinHttpSendRequest");
    }
    if (!WinHttpReceiveResponse(request.get(), nullptr)) {
        throwWinHttpError("WinHttpReceiveResponse");
    }

    DWORD statusCode = 0;
    DWORD statusCodeSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(
            request.get(),
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &statusCodeSize,
            WINHTTP_NO_HEADER_INDEX)) {
        throwWinHttpError("WinHttpQueryHeaders");
    }

    std::string responseBody;
    for (;;) {
        DWORD availableBytes = 0;
        if (!WinHttpQueryDataAvailable(request.get(), &availableBytes)) {
            throwWinHttpError("WinHttpQueryDataAvailable");
        }
        if (availableBytes == 0) {
            break;
        }

        std::string buffer(static_cast<std::size_t>(availableBytes), '\0');
        DWORD downloadedBytes = 0;
        if (!WinHttpReadData(request.get(), buffer.data(), availableBytes,
                             &downloadedBytes)) {
            throwWinHttpError("WinHttpReadData");
        }
        buffer.resize(static_cast<std::size_t>(downloadedBytes));
        responseBody += buffer;
    }

    return HttpResponse{static_cast<int>(statusCode), std::move(responseBody)};
}

} // namespace
#endif

HttpResponse PlatformHttpsTransport::get(const std::string& host,
                                          const std::string& path) {
    if (host.empty() || path.empty() || path.front() != '/') {
        throw WeatherProviderError("HTTPS request requires a host and an absolute path");
    }

#ifdef _WIN32
    return sendWindowsRequest(host, path, L"GET", {}, {});
#else
    httplib::SSLClient client(host, 443);
    client.set_connection_timeout(10, 0);
    client.set_read_timeout(30, 0);
    client.set_write_timeout(30, 0);
    client.set_follow_location(true);

    const auto response = client.Get(path.c_str());
    if (!response) {
        throw WeatherProviderError("Could not connect to " + host +
                                   " (HTTPS request failed)");
    }
    return HttpResponse{response->status, response->body};
#endif
}

HttpResponse PlatformHttpsTransport::postJson(const std::string& host,
                                                const std::string& path,
                                                const std::string& body,
                                                const HttpHeaders& headers) {
    if (host.empty() || path.empty() || path.front() != '/') {
        throw WeatherProviderError("HTTPS request requires a host and an absolute path");
    }
    if (body.empty()) {
        throw WeatherProviderError("JSON POST request body cannot be empty");
    }

#ifdef _WIN32
    HttpHeaders requestHeaders = headers;
    if (requestHeaders.find("Content-Type") == requestHeaders.end()) {
        requestHeaders.emplace("Content-Type", "application/json");
    }
    if (requestHeaders.find("Accept") == requestHeaders.end()) {
        requestHeaders.emplace("Accept", "application/json");
    }
    return sendWindowsRequest(host, path, L"POST", body, requestHeaders);
#else
    httplib::SSLClient client(host, 443);
    client.set_connection_timeout(10, 0);
    client.set_read_timeout(30, 0);
    client.set_write_timeout(30, 0);
    client.set_follow_location(true);

    httplib::Headers requestHeaders;
    for (const auto& [name, value] : headers) {
        requestHeaders.emplace(name, value);
    }

    const auto response = client.Post(path.c_str(), requestHeaders, body, "application/json");
    if (!response) {
        throw WeatherProviderError("Could not connect to " + host +
                                   " (HTTPS POST request failed)");
    }
    return HttpResponse{response->status, response->body};
#endif
}

} // namespace daypick::infrastructure
