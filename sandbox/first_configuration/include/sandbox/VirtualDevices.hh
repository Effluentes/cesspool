#pragma once

#include <cloud/configuration_sync/BinaryPayloadCodec.hh>
#include <cloud/configuration_sync/interface/HttpsClient.hh>
#include <configuration/configuration/interface/ConfigurationStore.hh>
#include <connectivity/provisioning/interface/EntropySource.hh>
#include <connectivity/provisioning/interface/ProvisioningTransport.hh>
#include <connectivity/wifi/interface/WiFi.hh>
#include <human_machine_interface/display/interface/Display.hh>
#include <runtime/actors/common/interface/SystemRestart.hh>
#include <sandbox/VirtualClock.hh>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Virtual counterparts of every external device, with switches for fault injection.
namespace sandbox
{
    class VirtualEntropy final : public connectivity::interface::EntropySource
    {
    public:
        std::uint32_t next() noexcept override
        {
            return static_cast<std::uint32_t>(engine_());
        }

    private:
        std::mt19937 engine_{20261223U}; // Fixed seed: reproducible, never for production.
    };

    class VirtualDisplay final : public human_machine_interface::interface::Display
    {
    public:
        using Screen = human_machine_interface::interface::DisplayScreen;
        using Input = human_machine_interface::interface::DisplayInput;

        void showScreen(
            Screen value,
            human_machine_interface::interface::DisplayContent const &content,
            std::uint8_t) override
        {
            const auto copy = [](char const *text) { return std::string{text != nullptr ? text : ""}; };
            screen = value;
            title = copy(content.title);
            firstLine = copy(content.firstLine);
            secondLine = copy(content.secondLine);
            if (onChange)
            {
                onChange();
            }
        }

        Input readInput() override
        {
            if (inputs.empty())
            {
                return Input::NONE;
            }
            const auto input = inputs.front();
            inputs.pop_front();
            return input;
        }

        Screen screen{Screen::SPLASH};
        std::string title{};
        std::string firstLine{};
        std::string secondLine{};
        std::deque<Input> inputs{};
        std::function<void()> onChange{};
    };

    class VirtualStorage final : public configuration::interface::ConfigurationStore
    {
    public:
        using ReadError = configuration::interface::ConfigReaderError;
        using WriteError = configuration::interface::ConfigWriterError;

        std::expected<configuration::Configuration, ReadError> readConfiguration() override
        {
            if (!stored.has_value())
            {
                return std::unexpected(ReadError::CONFIGURATION_NOT_FOUND);
            }
            return *stored;
        }

        std::expected<void, WriteError> writeConfiguration(
            configuration::Configuration const &configuration) override
        {
            if (failWrites)
            {
                return std::unexpected(WriteError::STORAGE_ERROR);
            }
            stored = configuration;
            ++writeCount;
            return {};
        }

        std::expected<void, WriteError> eraseConfiguration() override
        {
            stored.reset();
            return {};
        }

        std::optional<configuration::Configuration> stored{};
        std::size_t writeCount{0U};
        bool failWrites{false};
    };

    class VirtualRestart final : public runtime::actors::common::interface::SystemRestart
    {
    public:
        void restart() noexcept override
        {
            ++count;
        }

        std::size_t count{0U};
    };

    // Station driver plus the access point it can see.
    class VirtualWiFi final : public connectivity::interface::WiFi
    {
    public:
        using Error = connectivity::interface::WiFiError;
        using Reason = connectivity::interface::WiFiDisconnectReason;

        explicit VirtualWiFi(VirtualClock &clock) : clock_{clock} {}

        void setListener(connectivity::interface::WiFiListener &listener) noexcept override
        {
            listener_ = &listener;
        }

        std::expected<void, Error> start() override
        {
            started_ = true;
            return {};
        }

        std::expected<void, Error> stop() override
        {
            started_ = false;
            return disconnect();
        }

        std::expected<void, Error> connect(std::string_view ssid, std::string_view password) override
        {
            using namespace std::chrono_literals;
            if (!started_)
            {
                return std::unexpected(Error::NOT_STARTED);
            }
            (void)disconnect();
            ++connectCount;
            clock_.schedule(
                1500ms,
                [this,
                 attempt = generation_,
                 ssidCopy = std::string{ssid},
                 passwordCopy = std::string{password}]
                {
                    if (attempt == generation_)
                    {
                        finishAttempt(ssidCopy, passwordCopy);
                    }
                });
            return {};
        }

        std::expected<void, Error> disconnect() override
        {
            ++generation_;
            connected_ = false;
            return {};
        }

        void loseLink()
        {
            if (connected_)
            {
                connected_ = false;
                listener_->onDisconnected(Reason::CONNECTION_LOST);
            }
        }

        [[nodiscard]] bool connected() const noexcept
        {
            return connected_;
        }

        std::string accessPointSsid{"house-wifi"};
        std::string accessPointPassword{"correct-horse"};
        bool accessPointOnline{true};
        std::size_t connectCount{0U};

    private:
        void finishAttempt(std::string_view ssid, std::string_view password)
        {
            if (!accessPointOnline || ssid != accessPointSsid)
            {
                listener_->onDisconnected(Reason::ACCESS_POINT_NOT_FOUND);
            }
            else if (password != accessPointPassword)
            {
                listener_->onDisconnected(Reason::AUTHENTICATION_FAILED);
            }
            else
            {
                connected_ = true;
                listener_->onIpAcquired();
            }
        }

        VirtualClock &clock_;
        connectivity::interface::WiFiListener *listener_{nullptr};
        std::uint64_t generation_{0U};
        bool started_{false};
        bool connected_{false};
    };

    // Bluetooth peripheral together with the phone application talking to it.
    class VirtualPhone final : public connectivity::interface::ProvisioningTransport
    {
    public:
        using Error = connectivity::interface::ProvisioningTransportError;
        using Status = connectivity::provisioning::ProvisioningStatus;

        // Peripheral side, driven by ProvisioningAO.
        void setListener(connectivity::interface::ProvisioningTransportListener &listener) noexcept override
        {
            listener_ = &listener;
        }

        std::expected<void, Error> start(connectivity::provisioning::PairingPasskey passkey) noexcept override
        {
            ++startCount;
            if (failStart)
            {
                return std::unexpected(Error::OPERATION_FAILED);
            }
            passkey_ = passkey;
            advertising_ = true;
            return {};
        }

        void stop() noexcept override
        {
            advertising_ = false;
            connected_ = false;
        }

        void publishStatus(Status const &status) noexcept override
        {
            history.push_back(status);
        }

        // Phone side, driven by the scenario.
        bool pair(std::string_view typedPasskey)
        {
            if (!advertising_)
            {
                return false;
            }
            if (typedPasskey != passkey_.text().view())
            {
                listener_->onPairingFailed();
                return false;
            }
            connected_ = true;
            listener_->onPeerConnected();
            return true;
        }

        bool submit(std::string_view ssid, std::string_view password, std::string_view serverUrl = {})
        {
            connectivity::provisioning::ProvisionCommand command{};
            command.requestId = ++requestId_;
            if (!command.credentials.ssid.assign(ssid) || !command.credentials.password.assign(password) ||
                !command.serverUrl.assign(serverUrl))
            {
                return false;
            }
            std::array<std::byte, connectivity::provisioning::MAX_COMMAND_SIZE> frame{};
            const auto size = connectivity::provisioning::encodeCommand(command, frame);
            return write(std::span{frame}.first(size));
        }

        bool write(std::span<std::byte const> frame)
        {
            if (!connected_)
            {
                return false;
            }
            listener_->onCommand(frame);
            return true;
        }

        void drop()
        {
            if (connected_)
            {
                connected_ = false;
                listener_->onPeerDisconnected();
            }
        }

        // The radio stack dies in the middle of a session.
        void crashRadio()
        {
            advertising_ = false;
            connected_ = false;
            listener_->onTransportFailed();
        }

        [[nodiscard]] bool advertising() const noexcept
        {
            return advertising_;
        }

        // For sessions whose passkey the display does not show yet.
        [[nodiscard]] std::string currentPasskey() const
        {
            return std::string{passkey_.text().view()};
        }

        [[nodiscard]] Status lastStatus() const
        {
            return history.empty() ? Status{} : history.back();
        }

        std::vector<Status> history{};
        std::size_t startCount{0U};
        bool failStart{false};

    private:
        connectivity::interface::ProvisioningTransportListener *listener_{nullptr};
        connectivity::provisioning::PairingPasskey passkey_{};
        std::uint8_t requestId_{0U};
        bool advertising_{false};
        bool connected_{false};
    };

    // HTTPS client plus the backend behind it. Exercises the real wire format both ways.
    class VirtualBackend final : public cloud::interface::HttpsClient
    {
    public:
        using Error = cloud::interface::HttpsError;

        VirtualBackend(VirtualClock &clock, VirtualWiFi const &wifi) : clock_{clock}, wifi_{wifi} {}

        void setListener(cloud::interface::HttpsListener &listener) noexcept override
        {
            listener_ = &listener;
        }

        std::expected<void, Error> post(cloud::interface::HttpsRequest const &request) noexcept override
        {
            using namespace std::chrono_literals;
            lastUrl = std::string{request.url};
            lastAuthorization = std::string{request.authorization};
            ++requestCount;
            ++generation_;
            clock_.schedule(
                200ms,
                [this,
                 current = generation_,
                 authorization = lastAuthorization,
                 body = std::vector<std::byte>{request.body.begin(), request.body.end()}]
                {
                    if (current == generation_)
                    {
                        respond(authorization, body);
                    }
                });
            return {};
        }

        void cancel() noexcept override
        {
            ++generation_;
        }

        // User actions on the website.
        bool claim(std::string_view code)
        {
            for (std::size_t index = 0U; index < knownCredentials_.size(); ++index)
            {
                if (code == claimCodeFor(index))
                {
                    owner_ = knownCredentials_[index];
                    claimed = true;
                    return true;
                }
            }
            return false;
        }

        // Reference server policy: identity is the credential; the device ID is ignored.
        // A real server compares SHA-256 hashes instead of keeping the credential.
        [[nodiscard]] cloud::ConfigurationResponse answer(
            std::string const &authorization, cloud::ConfigurationRequest const &request)
        {
            auto known = std::ranges::find(knownCredentials_, authorization);
            if (known == knownCredentials_.end())
            {
                known = knownCredentials_.insert(known, authorization);
            }
            if (claimed && owner_.empty())
            {
                owner_ = authorization; // Scenario shortcut: device claimed before power-up.
            }

            cloud::ConfigurationResponse response{};
            if (!claimed || authorization != owner_)
            {
                response.kind = cloud::ResponseKind::awaitingClaim;
                response.pollSeconds = 5U;
                (void)response.claimCode.assign(
                    claimCodeFor(static_cast<std::size_t>(known - knownCredentials_.begin())));
                return response;
            }
            response.pollSeconds = 60U;
            if (request.knownRevision != revision)
            {
                response.kind = cloud::ResponseKind::configured;
                response.revision = revision;
                response.settings = settings;
            }
            return response;
        }

        void configure(cloud::RemoteSettings const &value)
        {
            settings = value;
            ++revision;
        }

        static constexpr std::string_view CLAIM_CODE = "K7M2-Q9P";

        cloud::RemoteSettings settings{};
        std::uint32_t revision{1U};
        std::uint32_t lastKnownRevision{0U};
        std::string lastDeviceId{};
        std::string lastUrl{};
        std::string lastAuthorization{};
        std::size_t requestCount{0U};
        bool claimed{false};
        bool online{true};
        bool corruptResponses{false};

    private:
        [[nodiscard]] static std::string claimCodeFor(std::size_t index)
        {
            return index == 0U ? std::string{CLAIM_CODE} : "OTHER-" + std::to_string(10U + index);
        }

        void respond(std::string const &authorization, std::span<std::byte const> body)
        {
            if (!online || !wifi_.connected())
            {
                listener_->onFailure(Error::CONNECTION_FAILED);
                return;
            }

            if (!authorization.starts_with("Bearer "))
            {
                listener_->onResponse({.status = 401U, .contentType = {}, .body = {}});
                return;
            }

            const auto request = cloud::BinaryPayloadCodec::decodeRequest(body);
            if (!request.has_value())
            {
                listener_->onResponse({.status = 400U, .contentType = {}, .body = {}});
                return;
            }
            lastDeviceId = std::string{request->deviceId.view()};
            lastKnownRevision = request->knownRevision;

            const auto response = answer(authorization, *request);
            std::array<std::byte, cloud::BinaryPayloadCodec::MAX_RESPONSE_SIZE> buffer{};
            const auto size = cloud::BinaryPayloadCodec::encodeResponse(response, buffer);
            if (!size.has_value())
            {
                listener_->onFailure(Error::CONNECTION_FAILED);
                return;
            }
            if (corruptResponses)
            {
                buffer[5U] ^= std::byte{0xFFU};
            }
            listener_->onResponse(
                {.status = 200U,
                 .contentType = cloud::BinaryPayloadCodec::CONTENT_TYPE,
                 .body = std::span{buffer}.first(*size)});
        }

        VirtualClock &clock_;
        VirtualWiFi const &wifi_;
        std::vector<std::string> knownCredentials_{};
        std::string owner_{};
        cloud::interface::HttpsListener *listener_{nullptr};
        std::uint64_t generation_{0U};
    };
} // namespace sandbox
