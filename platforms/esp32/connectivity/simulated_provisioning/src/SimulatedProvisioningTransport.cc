#include <esp32/connectivity/SimulatedProvisioningTransport.hh>

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

#include <esp_err.h>

namespace esp32::connectivity
{
    namespace
    {
        namespace provisioning = ::connectivity::provisioning;

        // Open network offered by the simulator.
        constexpr std::string_view NETWORK_NAME = "Wokwi-GUEST";

        // Long enough to see each screen.
        constexpr std::uint64_t CONNECT_DELAY_US = 3'000'000U;
        constexpr std::uint64_t COMMAND_DELAY_US = 1'000'000U;
        constexpr std::uint64_t RETRY_DELAY_US = 10'000'000U;
    } // namespace

    SimulatedProvisioningTransport::SimulatedProvisioningTransport(
        ::observability::logs::LogEmitter logEmitter) noexcept
        : logger_(::observability::logs::scopes::SIMULATED_PROVISIONING, logEmitter)
    {
    }

    void SimulatedProvisioningTransport::setListener(
        ::connectivity::provisioning::interface::ProvisioningTransportListener &listener) noexcept
    {
        listener_ = &listener;
    }

    std::expected<void, SimulatedProvisioningTransport::Error> SimulatedProvisioningTransport::start(
        provisioning::PairingPasskey) noexcept
    {
        if (timer_ == nullptr)
        {
            esp_timer_create_args_t arguments{};
            arguments.callback = &SimulatedProvisioningTransport::onTimer;
            arguments.arg = this;
            arguments.dispatch_method = ESP_TIMER_TASK;
            arguments.name = "sim_phone";
            if (esp_timer_create(&arguments, &timer_) != ESP_OK)
            {
                return std::unexpected(Error::operationFailed);
            }
        }
        return {};
    }

    void SimulatedProvisioningTransport::stop() noexcept
    {
        nextAction_ = PhoneAction::none;
        if (timer_ != nullptr)
        {
            (void)esp_timer_stop(timer_); // Fails only when the timer is not running.
        }
    }

    // The phone follows the reported phase, so it also retries after a rejected attempt.
    void SimulatedProvisioningTransport::publishStatus(provisioning::ProvisioningStatus const &status) noexcept
    {
        if (status.phase == provisioning::ProvisioningPhase::advertising)
        {
            schedule(PhoneAction::connect, CONNECT_DELAY_US);
        }
        else if (status.phase == provisioning::ProvisioningPhase::awaitingCredentials)
        {
            const bool firstAttempt = status.error == provisioning::ProvisioningError::none;
            schedule(PhoneAction::sendCommand, firstAttempt ? COMMAND_DELAY_US : RETRY_DELAY_US);
        }
    }

    void SimulatedProvisioningTransport::schedule(PhoneAction action, std::uint64_t delayUs) noexcept
    {
        if (timer_ == nullptr)
        {
            return;
        }
        (void)esp_timer_stop(timer_);
        nextAction_ = action;
        if (const auto result = esp_timer_start_once(timer_, delayUs); result != ESP_OK)
        {
            logger_.error("Simulated phone timer failed (err={})", static_cast<std::int32_t>(result));
        }
    }

    void SimulatedProvisioningTransport::onTimer(void *context)
    {
        auto &self = *static_cast<SimulatedProvisioningTransport *>(context);
        const auto action = self.nextAction_.exchange(PhoneAction::none);
        if (self.listener_ == nullptr)
        {
            return;
        }
        if (action == PhoneAction::connect)
        {
            self.logger_.info("Simulated phone connected");
            self.listener_->onPeerConnected();
        }
        else if (action == PhoneAction::sendCommand)
        {
            self.sendCommand();
        }
    }

    void SimulatedProvisioningTransport::sendCommand() noexcept
    {
        provisioning::ProvisionCommand command{};
        command.requestId = ++requestId_;
        (void)command.credentials.ssid.assign(NETWORK_NAME);

        // Encoded like a real phone would, so the device-side decoder is exercised too.
        std::array<std::byte, provisioning::MAX_COMMAND_SIZE> frame{};
        const auto size = provisioning::encodeCommand(command, frame);
        logger_.info("Simulated phone sent network credentials");
        listener_->onCommand(std::span{frame}.first(size));
    }
} // namespace esp32::connectivity
