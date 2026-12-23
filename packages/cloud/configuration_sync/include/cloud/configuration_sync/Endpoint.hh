#pragma once

#include <configuration/configuration/Configuration.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace cloud
{
    // Users enter only the base address of their server; the path is part of the protocol.
    inline constexpr std::string_view CONFIGURATION_PATH = "/api/v1/device/configuration";

    using EndpointUrl =
        configuration::FixedString<configuration::MAX_SERVER_URL_LENGTH + CONFIGURATION_PATH.size()>;

    // Returns an empty string when the base address is not a valid server URL.
    [[nodiscard]] constexpr EndpointUrl makeConfigurationEndpoint(std::string_view baseUrl) noexcept
    {
        EndpointUrl endpoint{};
        if (!configuration::isValidServerUrl(baseUrl))
        {
            return endpoint;
        }
        while (baseUrl.ends_with('/'))
        {
            baseUrl.remove_suffix(1U);
        }

        std::array<char, EndpointUrl::capacity()> text{};
        const auto pathBegin = std::copy(baseUrl.begin(), baseUrl.end(), text.begin());
        std::copy(CONFIGURATION_PATH.begin(), CONFIGURATION_PATH.end(), pathBegin);
        (void)endpoint.assign(std::string_view{text.data(), baseUrl.size() + CONFIGURATION_PATH.size()});
        return endpoint;
    }
} // namespace cloud
