#include <catch2/catch_test_macros.hpp>

#include <human_machine_interface/presentation/ScreenContent.hh>

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <utility>

namespace
{
    using configuration::settings::Language;
    using connectivity::provisioning::ProvisioningError;
    using connectivity::provisioning::ProvisioningPhase;
    using human_machine_interface::display::interface::DisplayScreen;
    using namespace human_machine_interface::presentation;

    // The 6x10 font on a display 128 pixels wide.
    constexpr std::size_t MAX_LINE_LENGTH = 21U;

    [[nodiscard]] bool fits(char const *text)
    {
        return text == nullptr || (std::string_view{text}.size() <= MAX_LINE_LENGTH &&
                                   std::ranges::all_of(std::string_view{text}, [](char ch) { return ch >= ' '; }));
    }
} // namespace

TEST_CASE("Every screen has a title and fits the display in every language", "[presentation][content][unit]")
{
    for (int language = 0; language < std::to_underlying(Language::count); ++language)
    {
        for (int screen = 0; screen <= std::to_underlying(DisplayScreen::deviceClaim); ++screen)
        {
            CAPTURE(language, screen);
            const auto content =
                localizeScreen(static_cast<DisplayScreen>(screen), static_cast<Language>(language));
            REQUIRE(content.title != nullptr);
            REQUIRE(fits(content.title));
            REQUIRE(fits(content.firstLine));
            REQUIRE(fits(content.secondLine));
            REQUIRE(std::ranges::all_of(content.menuItems, fits));
        }
    }
}

TEST_CASE("Texts follow the language and fall back to English", "[presentation][content][unit]")
{
    REQUIRE(std::string_view{localizeScreen(DisplayScreen::settings, Language::english).title} == "SETTINGS");
    REQUIRE(std::string_view{localizeScreen(DisplayScreen::settings, Language::polish).title} == "USTAWIENIA");
    REQUIRE(std::string_view{localizeScreen(DisplayScreen::settings, static_cast<Language>(0xFFU)).title} ==
            "SETTINGS");
}

TEST_CASE("Passkey is shown only while the device waits for pairing", "[presentation][content][security][unit]")
{
    constexpr auto PASSKEY = "123456";
    for (int value = 0; value <= std::to_underlying(ProvisioningPhase::completed); ++value)
    {
        CAPTURE(value);
        const auto phase = static_cast<ProvisioningPhase>(value);
        const auto content = provisioningContent(phase, ProvisioningError::none, PASSKEY, Language::english);
        REQUIRE(content.firstLine != nullptr);
        REQUIRE(fits(content.firstLine));
        const bool shown = content.secondLine != nullptr && std::string_view{content.secondLine} == PASSKEY;
        REQUIRE(shown == (phase == ProvisioningPhase::advertising));
    }
}

TEST_CASE("Rejected credentials are explained to the user", "[presentation][content][unit]")
{
    const auto explanation = [](ProvisioningError error)
    {
        return provisioningContent(ProvisioningPhase::awaitingCredentials, error, "", Language::english).secondLine;
    };
    REQUIRE(explanation(ProvisioningError::none) == nullptr);
    REQUIRE(std::string_view{explanation(ProvisioningError::authenticationFailed)} == "Wrong password");
    REQUIRE(std::string_view{explanation(ProvisioningError::accessPointNotFound)} == "Network not found");
    REQUIRE(std::string_view{explanation(ProvisioningError::invalidServerUrl)} == "Bad server address");
    REQUIRE(std::string_view{explanation(ProvisioningError::storageFailure)} == "Save failed");
}

TEST_CASE("Claim screen shows the code from the server", "[presentation][content][unit]")
{
    const auto content = deviceClaimContent("K7M2-Q9P", Language::polish);
    REQUIRE(std::string_view{content.title} == "DODAJ URZADZENIE");
    REQUIRE(std::string_view{content.secondLine} == "K7M2-Q9P");
}
