#pragma once

#include <map>
#include <string>

namespace daypick::infrastructure {

struct HttpResponse {
    int statusCode{0};
    std::string body;
};

using HttpHeaders = std::map<std::string, std::string>;

/** @brief Minimal HTTPS transport used by external API adapters. */
class IHttpTransport {
public:
    virtual ~IHttpTransport() = default;

    [[nodiscard]] virtual HttpResponse get(const std::string& host,
                                           const std::string& path) = 0;

    [[nodiscard]] virtual HttpResponse postJson(const std::string& host,
                                                const std::string& path,
                                                const std::string& body,
                                                const HttpHeaders& headers) = 0;
};

/**
 * @brief Platform HTTPS client.
 *
 * Windows uses WinHTTP and the Windows certificate store. Other platforms use
 * cpp-httplib with OpenSSL.
 */
class PlatformHttpsTransport final : public IHttpTransport {
public:
    [[nodiscard]] HttpResponse get(const std::string& host,
                                   const std::string& path) override;

    [[nodiscard]] HttpResponse postJson(const std::string& host,
                                        const std::string& path,
                                        const std::string& body,
                                        const HttpHeaders& headers) override;
};

} // namespace daypick::infrastructure
