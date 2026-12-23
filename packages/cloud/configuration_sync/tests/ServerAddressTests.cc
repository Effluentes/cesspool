#include <catch2/catch_test_macros.hpp>

#include <cloud/configuration_sync/Authorization.hh>
#include <cloud/configuration_sync/Endpoint.hh>

#include <string>
#include <string_view>

TEST_CASE("Endpoint is built from the base address", "[cloud][endpoint][unit]")
{
    REQUIRE(cloud::makeConfigurationEndpoint("https://my.server").view() ==
            "https://my.server/api/v1/device/configuration");
    REQUIRE(cloud::makeConfigurationEndpoint("https://my.server:8443/cesspool/").view() ==
            "https://my.server:8443/cesspool/api/v1/device/configuration");
    REQUIRE(cloud::makeConfigurationEndpoint("https://my.server///").view() ==
            "https://my.server/api/v1/device/configuration");
}

TEST_CASE("Logs have their own endpoint on the same server", "[cloud][endpoint][unit]")
{
    REQUIRE(cloud::makeLogsEndpoint("https://my.server:8443/cesspool/").view() ==
            "https://my.server:8443/cesspool/api/v1/device/logs");
    REQUIRE(cloud::makeLogsEndpoint("http://my.server").empty());
}

TEST_CASE("Endpoint is empty for an invalid base address", "[cloud][endpoint][unit]")
{
    REQUIRE(cloud::makeConfigurationEndpoint("").empty());
    REQUIRE(cloud::makeConfigurationEndpoint("http://my.server").empty());
    REQUIRE(cloud::makeConfigurationEndpoint("https://").empty());
}

TEST_CASE("Endpoint keeps the longest base address intact", "[cloud][endpoint][unit]")
{
    std::string base{"https://"};
    base.resize(configuration::MAX_SERVER_URL_LENGTH, 'a');
    REQUIRE(cloud::makeConfigurationEndpoint(base).view() == base + std::string{cloud::CONFIGURATION_PATH});
}

TEST_CASE("Authorization carries the credential in lowercase hex", "[cloud][authorization][unit]")
{
    configuration::DeviceCredential credential{};
    credential.bytes[0U] = 0x00U;
    credential.bytes[1U] = 0x0FU;
    credential.bytes[2U] = 0xA5U;
    credential.bytes[31U] = 0xFEU;

    const auto header = cloud::makeAuthorization(credential);
    REQUIRE(header.view() == "Bearer 000fa5" + std::string(56U, '0') + "fe");
    REQUIRE(header.size() == cloud::AuthorizationHeader::capacity());
}
