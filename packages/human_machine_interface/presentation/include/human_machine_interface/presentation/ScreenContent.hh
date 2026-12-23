#pragma once

#include <configuration/configuration/Configuration.hh>
#include <connectivity/provisioning/ProvisioningProtocol.hh>
#include <human_machine_interface/display/interface/Display.hh>

// Texts of every screen in the selected language. Returned pointers refer to string literals or to
// the arguments, which must outlive the content.
namespace human_machine_interface::presentation
{
    [[nodiscard]] interface::DisplayContent localizeScreen(
        interface::DisplayScreen screen, configuration::Language language) noexcept;

    [[nodiscard]] interface::DisplayContent provisioningContent(
        connectivity::provisioning::ProvisioningPhase phase,
        connectivity::provisioning::ProvisioningError error,
        char const *passkey,
        configuration::Language language) noexcept;

    [[nodiscard]] interface::DisplayContent deviceClaimContent(
        char const *claimCode, configuration::Language language) noexcept;
} // namespace human_machine_interface::presentation
