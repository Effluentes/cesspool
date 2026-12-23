#include <catch2/catch_test_macros.hpp>

#include <cloud/device_api/Authorization.hh>
#include <cloud/device_api/Endpoint.hh>

#include <string>
#include <string_view>

TEST_CASE("Endpoint is built from the base address", "[cloud][endpoint][unit]")
{
    REQUIRE(cloud::device_api::makeConfigurationEndpoint("https://my.server").view() ==
            "https://my.server/api/v1/device/configuration");
    REQUIRE(cloud::device_api::makeConfigurationEndpoint("https://my.server:8443/cesspool/").view() ==
            "https://my.server:8443/cesspool/api/v1/device/configuration");
    REQUIRE(cloud::device_api::makeConfigurationEndpoint("https://my.server///").view() ==
            "https://my.server/api/v1/device/configuration");
}

TEST_CASE("Logs have their own endpoint on the same server", "[cloud][endpoint][unit]")
{
    REQUIRE(cloud::device_api::makeLogsEndpoint("https://my.server:8443/cesspool/").view() ==
            "https://my.server:8443/cesspool/api/v1/device/logs");
    REQUIRE(cloud::device_api::makeLogsEndpoint("http://my.server").empty());
}

TEST_CASE("Endpoint is empty for an invalid base address", "[cloud][endpoint][unit]")
{
    REQUIRE(cloud::device_api::makeConfigurationEndpoint("").empty());
    REQUIRE(cloud::device_api::makeConfigurationEndpoint("http://my.server").empty());
    REQUIRE(cloud::device_api::makeConfigurationEndpoint("https://").empty());
}

TEST_CASE("Endpoint keeps the longest base address intact", "[cloud][endpoint][unit]")
{
    std::string base{"https://"};
    base.resize(configuration::settings::MAX_SERVER_URL_LENGTH, 'a');
    REQUIRE(cloud::device_api::makeConfigurationEndpoint(base).view() == base + std::string{cloud::device_api::CONFIGURATION_PATH});
}

TEST_CASE("Authorization carries the credential in lowercase hex", "[cloud][authorization][unit]")
{
    device::identity::DeviceCredential credential{};
    credential.bytes[0U] = 0x00U;
    credential.bytes[1U] = 0x0FU;
    credential.bytes[2U] = 0xA5U;
    credential.bytes[31U] = 0xFEU;

    const auto header = cloud::device_api::makeAuthorization(credential);
    REQUIRE(header.view() == "Bearer 000fa5" + std::string(56U, '0') + "fe");
    REQUIRE(header.size() == cloud::device_api::AuthorizationHeader::capacity());
}
