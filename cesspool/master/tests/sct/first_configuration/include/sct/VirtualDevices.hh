#pragma once

#include <cloud/device_api/BinaryPayloadCodec.hh>
#include <cloud/device_api/Endpoint.hh>
#include <cloud/device_api/interface/HttpsClient.hh>
#include <configuration/settings/interface/ConfigurationStore.hh>
#include <connectivity/provisioning/interface/ProvisioningTransport.hh>
#include <connectivity/wifi/interface/WiFi.hh>
#include <device/restart/interface/SystemRestart.hh>
#include <human_machine_interface/display/interface/Display.hh>
#include <human_machine_interface/input/interface/InputDevice.hh>
#include <sct/VirtualClock.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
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
namespace sct
{
    class VirtualEntropy final : public security::entropy::interface::EntropySource
    {
    public:
        std::uint32_t next() noexcept override
        {
            return static_cast<std::uint32_t>(engine_());
        }

    private:
        std::mt19937 engine_{20261223U}; // Fixed seed: reproducible, never for production.
    };

    class VirtualDisplay final : public human_machine_interface::display::interface::Display
    {
    public:
        using Screen = human_machine_interface::display::interface::DisplayScreen;

        void showScreen(
            Screen value,
            human_machine_interface::display::interface::DisplayContent const &content,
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

        Screen screen{Screen::splash};
        std::string title{};
        std::string firstLine{};
        std::string secondLine{};
        std::function<void()> onChange{};
    };

    class VirtualInput final : public human_machine_interface::input::interface::InputDevice
    {
    public:
        using Event = human_machine_interface::input::interface::InputEvent;
        using Error = human_machine_interface::input::interface::InputError;

        void setListener(human_machine_interface::input::interface::InputListener &listener) noexcept override
        {
            listener_ = &listener;
        }

        std::expected<void, Error> start() noexcept override
        {
            started_ = true;
            return {};
        }

        void press(Event event)
        {
            if (started_)
            {
                listener_->onInput(event);
            }
        }

    private:
        human_machine_interface::input::interface::InputListener *listener_{nullptr};
        bool started_{false};
    };

    class VirtualStorage final : public configuration::settings::interface::ConfigurationStore
    {
    public:
        using ReadError = configuration::settings::interface::ConfigReaderError;
        using WriteError = configuration::settings::interface::ConfigWriterError;

        std::expected<configuration::settings::Configuration, ReadError> readConfiguration() override
        {
            if (!stored.has_value())
            {
                return std::unexpected(ReadError::configurationNotFound);
            }
            return *stored;
        }

        std::expected<void, WriteError> writeConfiguration(
            configuration::settings::Configuration const &configuration) override
        {
            if (failWrites)
            {
                return std::unexpected(WriteError::storageError);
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

        std::optional<configuration::settings::Configuration> stored{};
        std::size_t writeCount{0U};
        bool failWrites{false};
    };

    class VirtualRestart final : public device::restart::interface::SystemRestart
    {
    public:
        void restart() noexcept override
        {
            ++count;
        }

        std::size_t count{0U};
    };

    // Station driver plus the access point it can see.
    class VirtualWiFi final : public connectivity::wifi::interface::WiFi
    {
    public:
        using Error = connectivity::wifi::interface::WiFiError;
        using Reason = connectivity::wifi::interface::WiFiDisconnectReason;

        explicit VirtualWiFi(VirtualClock &clock) : clock_{clock} {}

        void setListener(connectivity::wifi::interface::WiFiListener &listener) noexcept override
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
                return std::unexpected(Error::notStarted);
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
                listener_->onDisconnected(Reason::connectionLost);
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
                listener_->onDisconnected(Reason::accessPointNotFound);
            }
            else if (password != accessPointPassword)
            {
                listener_->onDisconnected(Reason::authenticationFailed);
            }
            else
            {
                connected_ = true;
                listener_->onIpAcquired();
            }
        }

        VirtualClock &clock_;
        connectivity::wifi::interface::WiFiListener *listener_{nullptr};
        std::uint64_t generation_{0U};
        bool started_{false};
        bool connected_{false};
    };

    // Bluetooth peripheral together with the phone application talking to it.
    class VirtualPhone final : public connectivity::provisioning::interface::ProvisioningTransport
    {
    public:
        using Error = connectivity::provisioning::interface::ProvisioningTransportError;
        using Status = connectivity::provisioning::ProvisioningStatus;

        // Peripheral side, driven by ProvisioningAO.
        void setListener(connectivity::provisioning::interface::ProvisioningTransportListener &listener) noexcept override
        {
            listener_ = &listener;
        }

        std::expected<void, Error> start(connectivity::provisioning::PairingPasskey passkey) noexcept override
        {
            ++startCount;
            if (failStart)
            {
                return std::unexpected(Error::operationFailed);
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
        connectivity::provisioning::interface::ProvisioningTransportListener *listener_{nullptr};
        connectivity::provisioning::PairingPasskey passkey_{};
        std::uint8_t requestId_{0U};
        bool advertising_{false};
        bool connected_{false};
    };

    // HTTPS client plus the backend behind it. Exercises the real wire format both ways.
    class VirtualBackend final : public cloud::device_api::interface::HttpsClient
    {
    public:
        using Error = cloud::device_api::interface::HttpsError;

        VirtualBackend(VirtualClock &clock, VirtualWiFi const &wifi) : clock_{clock}, wifi_{wifi} {}

        void setListener(cloud::device_api::interface::HttpsListener &listener) noexcept override
        {
            listener_ = &listener;
        }

        std::expected<void, Error> post(cloud::device_api::interface::HttpsRequest const &request) noexcept override
        {
            using namespace std::chrono_literals;
            if (request.url.ends_with(cloud::device_api::LOGS_PATH))
            {
                return postLogs(request);
            }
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
        [[nodiscard]] cloud::device_api::ConfigurationResponse answer(
            std::string const &authorization, cloud::device_api::ConfigurationRequest const &request)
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

            cloud::device_api::ConfigurationResponse response{};
            if (!claimed || authorization != owner_)
            {
                response.kind = cloud::device_api::ResponseKind::awaitingClaim;
                response.pollSeconds = 5U;
                response.flags = flags; // A correct server sends none; the device must not rely on it.
                (void)response.claimCode.assign(
                    claimCodeFor(static_cast<std::size_t>(known - knownCredentials_.begin())));
                return response;
            }
            response.pollSeconds = 60U;
            response.flags = flags;
            if (request.knownRevision != revision)
            {
                response.kind = cloud::device_api::ResponseKind::configured;
                response.revision = revision;
                response.preferences = settings;
            }
            return response;
        }

        void configure(configuration::settings::UserPreferences const &value)
        {
            settings = value;
            ++revision;
        }

        static constexpr std::string_view CLAIM_CODE = "K7M2-Q9P";

        configuration::settings::UserPreferences settings{};
        std::uint32_t revision{1U};
        std::uint32_t lastKnownRevision{0U};
        std::string lastDeviceId{};
        std::string lastUrl{};
        std::string lastAuthorization{};
        std::size_t requestCount{0U};
        bool claimed{false};
        bool online{true};
        bool corruptResponses{false};
        configuration::rnd_flags::FlagOverrides flags{};
        std::string receivedLogs{};
        std::size_t logRequestCount{0U};
        bool acceptLogs{true};

    private:
        [[nodiscard]] static std::string claimCodeFor(std::size_t index)
        {
            return index == 0U ? std::string{CLAIM_CODE} : "OTHER-" + std::to_string(10U + index);
        }

        std::expected<void, Error> postLogs(cloud::device_api::interface::HttpsRequest const &request)
        {
            using namespace std::chrono_literals;
            ++logRequestCount;
            ++generation_;
            std::string text(request.body.size(), '\0');
            std::ranges::transform(
                request.body, text.begin(), [](std::byte value) { return std::to_integer<char>(value); });
            const bool authorized = request.authorization == owner_;
            clock_.schedule(
                200ms,
                [this, current = generation_, authorized, text = std::move(text)]
                {
                    if (current != generation_)
                    {
                        return;
                    }
                    if (!online || !wifi_.connected())
                    {
                        listener_->onFailure(Error::connectionFailed);
                        return;
                    }
                    const bool accepted = acceptLogs && authorized;
                    if (accepted)
                    {
                        receivedLogs += text;
                    }
                    listener_->onResponse(
                        {.status = accepted ? std::uint16_t{200U} : std::uint16_t{503U},
                         .contentType = {},
                         .body = {}});
                });
            return {};
        }

        void respond(std::string const &authorization, std::span<std::byte const> body)
        {
            if (!online || !wifi_.connected())
            {
                listener_->onFailure(Error::connectionFailed);
                return;
            }

            if (!authorization.starts_with("Bearer "))
            {
                listener_->onResponse({.status = 401U, .contentType = {}, .body = {}});
                return;
            }

            const auto request = cloud::device_api::BinaryPayloadCodec::decodeRequest(body);
            if (!request.has_value())
            {
                listener_->onResponse({.status = 400U, .contentType = {}, .body = {}});
                return;
            }
            lastDeviceId = std::string{request->deviceId.view()};
            lastKnownRevision = request->knownRevision;

            const auto response = answer(authorization, *request);
            std::array<std::byte, cloud::device_api::BinaryPayloadCodec::MAX_RESPONSE_SIZE> buffer{};
            const auto size = cloud::device_api::BinaryPayloadCodec::encodeResponse(response, buffer);
            if (!size.has_value())
            {
                listener_->onFailure(Error::connectionFailed);
                return;
            }
            if (corruptResponses)
            {
                buffer[5U] ^= std::byte{0xFFU};
            }
            listener_->onResponse(
                {.status = 200U,
                 .contentType = cloud::device_api::BinaryPayloadCodec::CONTENT_TYPE,
                 .body = std::span{buffer}.first(*size)});
        }

        VirtualClock &clock_;
        VirtualWiFi const &wifi_;
        std::vector<std::string> knownCredentials_{};
        std::string owner_{};
        cloud::device_api::interface::HttpsListener *listener_{nullptr};
        std::uint64_t generation_{0U};
    };
} // namespace sct
