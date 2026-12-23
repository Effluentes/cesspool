#pragma once

#include <configuration/settings/Configuration.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace cloud::device_api
{
    // Users enter only the base address of their server; the paths are part of the protocol.
    inline constexpr std::string_view CONFIGURATION_PATH = "/api/v1/device/configuration";
    inline constexpr std::string_view LOGS_PATH = "/api/v1/device/logs";
    static_assert(LOGS_PATH.size() <= CONFIGURATION_PATH.size());

    using EndpointUrl =
        foundation::core::FixedString<configuration::settings::MAX_SERVER_URL_LENGTH + CONFIGURATION_PATH.size()>;

    // Returns an empty string when the base address is not a valid server URL. The path must be
    // one of the constants above.
    [[nodiscard]] constexpr EndpointUrl makeEndpoint(std::string_view baseUrl, std::string_view path) noexcept
    {
        EndpointUrl endpoint{};
        if (!configuration::settings::isValidServerUrl(baseUrl))
        {
            return endpoint;
        }
        while (baseUrl.ends_with('/'))
        {
            baseUrl.remove_suffix(1U);
        }

        std::array<char, EndpointUrl::capacity()> text{};
        const auto pathBegin = std::copy(baseUrl.begin(), baseUrl.end(), text.begin());
        std::copy(path.begin(), path.end(), pathBegin);
        (void)endpoint.assign(std::string_view{text.data(), baseUrl.size() + path.size()});
        return endpoint;
    }

    [[nodiscard]] constexpr EndpointUrl makeConfigurationEndpoint(std::string_view baseUrl) noexcept
    {
        return makeEndpoint(baseUrl, CONFIGURATION_PATH);
    }

    [[nodiscard]] constexpr EndpointUrl makeLogsEndpoint(std::string_view baseUrl) noexcept
    {
        return makeEndpoint(baseUrl, LOGS_PATH);
    }
} // namespace cloud::device_api
