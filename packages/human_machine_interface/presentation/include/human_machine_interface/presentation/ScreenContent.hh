#pragma once

#include <configuration/settings/Configuration.hh>
#include <connectivity/provisioning/ProvisioningProtocol.hh>
#include <human_machine_interface/display/interface/Display.hh>

// Texts of every screen in the selected language. Returned pointers refer to string literals or to
// the arguments, which must outlive the content.
namespace human_machine_interface::presentation
{
    [[nodiscard]] display::interface::DisplayContent localizeScreen(
        display::interface::DisplayScreen screen, configuration::settings::Language language) noexcept;

    [[nodiscard]] display::interface::DisplayContent provisioningContent(
        connectivity::provisioning::ProvisioningPhase phase,
        connectivity::provisioning::ProvisioningError error,
        char const *passkey,
        configuration::settings::Language language) noexcept;

    [[nodiscard]] display::interface::DisplayContent deviceClaimContent(
        char const *claimCode, configuration::settings::Language language) noexcept;
} // namespace human_machine_interface::presentation
