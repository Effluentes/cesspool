#include <esp32/connectivity/BleProvisioningTransport.hh>

#include <algorithm>
#include <span>

#include <host/ble_gap.h>
#include <host/ble_gatt.h>
#include <host/ble_hs.h>
#include <host/util/util.h>
#include <nimble/nimble_port.h>
#include <nimble/nimble_port_freertos.h>
#include <services/gap/ble_svc_gap.h>
#include <services/gatt/ble_svc_gatt.h>

// Provided by the NimBLE RAM store; not declared in any public header.
extern "C" void ble_store_config_init(void);

namespace esp32::connectivity
{
    namespace
    {
        namespace provisioning = ::connectivity::provisioning;

        constexpr std::uint32_t SESSION_CHANGED = 1U << 0U;
        constexpr std::uint32_t STATUS_CHANGED = 1U << 1U;
        constexpr std::uint32_t HOST_SYNCED = 1U << 2U;

        // stop() directly followed by start() only swaps the passkey, so the stack survives a
        // short idle period. After that its memory is returned, which the TLS client needs.
        constexpr TickType_t HOST_IDLE_TICKS = pdMS_TO_TICKS(500U);
        constexpr UBaseType_t WORKER_PRIORITY = 5U;
        constexpr std::uint8_t REQUIRED_KEY_SIZE = 16U;

        [[nodiscard]] constexpr ble_uuid128_t toNimbleUuid(provisioning::Uuid128 const &uuid) noexcept
        {
            ble_uuid128_t result{};
            result.u.type = BLE_UUID_TYPE_128;
            std::copy(uuid.begin(), uuid.end(), result.value);
            return result;
        }

        constexpr ble_uuid128_t SERVICE_ATTRIBUTE = toNimbleUuid(provisioning::SERVICE_UUID);
        constexpr ble_uuid128_t COMMAND_ATTRIBUTE = toNimbleUuid(provisioning::COMMAND_UUID);
        constexpr ble_uuid128_t STATUS_ATTRIBUTE = toNimbleUuid(provisioning::STATUS_UUID);
    } // namespace

    BleProvisioningTransport *BleProvisioningTransport::instance_{nullptr};

    BleProvisioningTransport::BleProvisioningTransport(
        std::string_view deviceName, ::observability::logs::LogEmitter logEmitter) noexcept
        : logger_(::observability::logs::scopes::BLE_PROVISIONING, logEmitter)
    {
        const auto visible = deviceName.substr(0U, MAX_NAME_LENGTH);
        std::copy(visible.begin(), visible.end(), name_.begin());
        instance_ = this;
    }

    // --- Port, called by ProvisioningAO -----------------------------------------------------

    void BleProvisioningTransport::setListener(
        ::connectivity::provisioning::interface::ProvisioningTransportListener &listener) noexcept
    {
        listener_ = &listener;
    }

    std::expected<void, BleProvisioningTransport::Error> BleProvisioningTransport::start(
        provisioning::PairingPasskey passkey) noexcept
    {
        if (worker_ == nullptr)
        {
            worker_ = xTaskCreateStatic(
                &BleProvisioningTransport::workerEntry,
                "ble_prov",
                workerStack_.size(),
                this,
                WORKER_PRIORITY,
                workerStack_.data(),
                &workerControl_);
            if (worker_ == nullptr)
            {
                return std::unexpected(Error::operationFailed);
            }
        }
        passkey_ = passkey.value();
        sessionRequested_ = true;
        xTaskNotify(worker_, SESSION_CHANGED, eSetBits);
        return {};
    }

    void BleProvisioningTransport::stop() noexcept
    {
        sessionRequested_ = false;
        if (worker_ != nullptr)
        {
            xTaskNotify(worker_, SESSION_CHANGED, eSetBits);
        }
    }

    void BleProvisioningTransport::publishStatus(provisioning::ProvisioningStatus const &status) noexcept
    {
        const auto encoded = provisioning::encodeStatus(status);
        taskENTER_CRITICAL(&statusLock_);
        status_ = encoded;
        taskEXIT_CRITICAL(&statusLock_);
        if (worker_ != nullptr)
        {
            xTaskNotify(worker_, STATUS_CHANGED, eSetBits);
        }
    }

    // --- Worker task: every blocking operation ----------------------------------------------

    void BleProvisioningTransport::workerEntry(void *context)
    {
        static_cast<BleProvisioningTransport *>(context)->runWorker();
    }

    void BleProvisioningTransport::runWorker() noexcept
    {
        for (;;)
        {
            const bool idle = hostRunning_ && !sessionRequested_;
            std::uint32_t events = 0U;
            if (xTaskNotifyWait(0U, 0xFFFFFFFFU, &events, idle ? HOST_IDLE_TICKS : portMAX_DELAY) != pdTRUE)
            {
                if (!sessionRequested_)
                {
                    stopHost();
                }
                continue;
            }
            if ((events & SESSION_CHANGED) != 0U)
            {
                applySession();
            }
            if ((events & HOST_SYNCED) != 0U)
            {
                advertise();
            }
            if ((events & STATUS_CHANGED) != 0U)
            {
                sendStatusNotification();
            }
        }
    }

    void BleProvisioningTransport::applySession() noexcept
    {
        // Any existing peer paired with a passkey that is no longer valid.
        if (const auto connection = connection_.load(); connection != NO_CONNECTION)
        {
            evicting_ = true;
            (void)ble_gap_terminate(connection, BLE_ERR_REM_USER_CONN_TERM);
        }
        if (!sessionRequested_)
        {
            if (hostRunning_ && ble_gap_adv_active() != 0)
            {
                (void)ble_gap_adv_stop();
            }
            return;
        }
        if (!hostRunning_ && !startHost())
        {
            reportFailure();
            return;
        }
        advertise();
    }

    bool BleProvisioningTransport::startHost() noexcept
    {
        if (const auto result = nimble_port_init(); result != ESP_OK)
        {
            logger_.error("Bluetooth start failed (err={})", static_cast<std::int32_t>(result));
            return false;
        }

        ble_hs_cfg.sync_cb = &BleProvisioningTransport::onHostSynced;
        ble_hs_cfg.reset_cb = &BleProvisioningTransport::onHostReset;
        ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
        ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_ONLY;
        ble_hs_cfg.sm_mitm = 1;
        ble_hs_cfg.sm_sc = 1;
        ble_hs_cfg.sm_sc_only = 1;
        ble_hs_cfg.sm_bonding = 0;
        ble_hs_cfg.sm_our_key_dist = 0;
        ble_hs_cfg.sm_their_key_dist = 0;

        int result = registerAttributes();
        if (result == 0)
        {
            result = ble_svc_gap_device_name_set(name_.data());
        }
        if (result == 0)
        {
            ble_store_config_init();
            nimble_port_freertos_init(&BleProvisioningTransport::hostEntry);
        }
        if (result != 0)
        {
            logger_.error("Bluetooth configuration failed (rc={})", static_cast<std::int32_t>(result));
            (void)nimble_port_deinit();
            return false;
        }
        hostRunning_ = true;
        return true;
    }

    void BleProvisioningTransport::stopHost() noexcept
    {
        synced_ = false;
        if (const int result = nimble_port_stop(); result != 0)
        {
            logger_.error("Bluetooth stop failed (rc={})", static_cast<std::int32_t>(result));
            synced_ = ble_hs_synced() != 0;
            return;
        }
        if (nimble_port_deinit() != ESP_OK)
        {
            logger_.error("Bluetooth memory was not fully released");
        }
        connection_ = NO_CONNECTION;
        authenticated_ = false;
        evicting_ = false;
        hostRunning_ = false;
        logger_.info("Bluetooth stopped");
    }

    int BleProvisioningTransport::registerAttributes() noexcept
    {
        // NimBLE keeps pointers to these tables for as long as the host runs.
        static std::array<ble_gatt_chr_def, 3U> characteristics{};
        static std::array<ble_gatt_svc_def, 2U> services{};

        auto &command = characteristics[0U];
        command.uuid = &COMMAND_ATTRIBUTE.u;
        command.access_cb = &BleProvisioningTransport::onAttributeAccess;
        command.arg = this;
        command.flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN;
        command.min_key_size = REQUIRED_KEY_SIZE;

        auto &status = characteristics[1U];
        status.uuid = &STATUS_ATTRIBUTE.u;
        status.access_cb = &BleProvisioningTransport::onAttributeAccess;
        status.arg = this;
        status.flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN |
                       BLE_GATT_CHR_F_NOTIFY;
        status.min_key_size = REQUIRED_KEY_SIZE;
        status.val_handle = &statusHandle_;

        services[0U].type = BLE_GATT_SVC_TYPE_PRIMARY;
        services[0U].uuid = &SERVICE_ATTRIBUTE.u;
        services[0U].characteristics = characteristics.data();

        ble_svc_gap_init();
        ble_svc_gatt_init();
        const int result = ble_gatts_count_cfg(services.data());
        return result != 0 ? result : ble_gatts_add_svcs(services.data());
    }

    // Called by the worker and by the host task; both may race, which NimBLE reports as EALREADY.
    void BleProvisioningTransport::advertise() noexcept
    {
        if (!sessionRequested_ || !synced_ || connection_ != NO_CONNECTION || ble_gap_adv_active() != 0)
        {
            return;
        }

        std::uint8_t addressType = 0U;
        int result = ble_hs_util_ensure_addr(0);
        if (result == 0)
        {
            result = ble_hs_id_infer_auto(0, &addressType);
        }

        ble_hs_adv_fields fields{};
        fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
        fields.uuids128 = &SERVICE_ATTRIBUTE;
        fields.num_uuids128 = 1U;
        fields.uuids128_is_complete = 1U;
        if (result == 0)
        {
            result = ble_gap_adv_set_fields(&fields);
        }

        const std::string_view name{name_.data()};
        ble_hs_adv_fields scanResponse{};
        scanResponse.name = reinterpret_cast<std::uint8_t const *>(name.data());
        scanResponse.name_len = static_cast<std::uint8_t>(name.size());
        scanResponse.name_is_complete = 1U;
        if (result == 0)
        {
            result = ble_gap_adv_rsp_set_fields(&scanResponse);
        }

        ble_gap_adv_params parameters{};
        parameters.conn_mode = BLE_GAP_CONN_MODE_UND;
        parameters.disc_mode = BLE_GAP_DISC_MODE_GEN;
        if (result == 0)
        {
            result = ble_gap_adv_start(
                addressType,
                nullptr,
                BLE_HS_FOREVER,
                &parameters,
                &BleProvisioningTransport::onGapEvent,
                this);
        }
        if (result != 0 && result != BLE_HS_EALREADY && result != BLE_HS_EBUSY)
        {
            logger_.error("Bluetooth advertising failed (rc={})", static_cast<std::int32_t>(result));
            reportFailure();
        }
    }

    void BleProvisioningTransport::sendStatusNotification() noexcept
    {
        const auto connection = connection_.load();
        if (connection == NO_CONNECTION || !authenticated_)
        {
            return;
        }
        const auto status = currentStatus();
        auto *const buffer = ble_hs_mbuf_from_flat(status.data(), static_cast<std::uint16_t>(status.size()));
        if (buffer != nullptr)
        {
            // Consumes the buffer. A lost notification is harmless: the status is also readable.
            (void)ble_gatts_notify_custom(connection, statusHandle_, buffer);
        }
    }

    void BleProvisioningTransport::reportFailure() noexcept
    {
        if (sessionRequested_ && listener_ != nullptr)
        {
            listener_->onTransportFailed();
        }
    }

    provisioning::EncodedStatus BleProvisioningTransport::currentStatus() noexcept
    {
        taskENTER_CRITICAL(&statusLock_);
        const auto copy = status_;
        taskEXIT_CRITICAL(&statusLock_);
        return copy;
    }

    // --- NimBLE host task -------------------------------------------------------------------

    void BleProvisioningTransport::hostEntry(void *)
    {
        nimble_port_run(); // Returns after nimble_port_stop().
        nimble_port_freertos_deinit();
    }

    void BleProvisioningTransport::onHostSynced()
    {
        instance_->synced_ = true;
        xTaskNotify(instance_->worker_, HOST_SYNCED, eSetBits);
    }

    void BleProvisioningTransport::onHostReset(int reason)
    {
        // The host resynchronizes by itself and calls onHostSynced() again.
        instance_->synced_ = false;
        instance_->logger_.warn("Bluetooth controller reset (reason={})", static_cast<std::int32_t>(reason));
    }

    int BleProvisioningTransport::onGapEvent(ble_gap_event *event, void *context)
    {
        return static_cast<BleProvisioningTransport *>(context)->handleGapEvent(*event);
    }

    int BleProvisioningTransport::handleGapEvent(ble_gap_event const &event) noexcept
    {
        switch (event.type)
        {
        case BLE_GAP_EVENT_CONNECT:
            if (event.connect.status == 0)
            {
                handleConnected(event.connect.conn_handle);
            }
            else
            {
                advertise();
            }
            return 0;

        case BLE_GAP_EVENT_DISCONNECT:
            handleDisconnected();
            return 0;

        case BLE_GAP_EVENT_ENC_CHANGE:
            handleEncryptionChange(event.enc_change.conn_handle, event.enc_change.status);
            return 0;

        case BLE_GAP_EVENT_PASSKEY_ACTION:
            if (event.passkey.params.action == BLE_SM_IOACT_DISP && !evicting_)
            {
                passkeyUsed_ = true;
                ble_sm_io response{};
                response.action = BLE_SM_IOACT_DISP;
                response.passkey = passkey_;
                return ble_sm_inject_io(event.passkey.conn_handle, &response);
            }
            // Any other method would not prove that the user can see the display.
            (void)ble_gap_terminate(event.passkey.conn_handle, BLE_ERR_AUTH_FAIL);
            return 0;

        case BLE_GAP_EVENT_ADV_COMPLETE:
            advertise();
            return 0;

        default:
            return 0;
        }
    }

    void BleProvisioningTransport::handleConnected(std::uint16_t connection) noexcept
    {
        authenticated_ = false;
        passkeyUsed_ = false;
        evicting_ = false;
        connection_ = connection;
        if (!sessionRequested_)
        {
            evicting_ = true;
            (void)ble_gap_terminate(connection, BLE_ERR_REM_USER_CONN_TERM);
            return;
        }
        // Ask for pairing right away so the phone prompts for the passkey.
        if (const int result = ble_gap_security_initiate(connection); result != 0)
        {
            logger_.warn("Pairing request failed (rc={})", static_cast<std::int32_t>(result));
            (void)ble_gap_terminate(connection, BLE_ERR_AUTH_FAIL);
        }
    }

    void BleProvisioningTransport::handleEncryptionChange(std::uint16_t connection, int status) noexcept
    {
        ble_gap_conn_desc descriptor{};
        // sm_sc_only is enabled: the stack rejects legacy pairing before encryption completes.
        const bool secure = status == 0 && ble_gap_conn_find(connection, &descriptor) == 0 &&
                            descriptor.sec_state.encrypted != 0U && descriptor.sec_state.authenticated != 0U &&
                            descriptor.sec_state.key_size >= REQUIRED_KEY_SIZE;
        if (!secure)
        {
            logger_.warn("Pairing failed (status={})", static_cast<std::int32_t>(status));
            (void)ble_gap_terminate(connection, BLE_ERR_AUTH_FAIL); // Reported on disconnect.
            return;
        }
        if (!evicting_ && !authenticated_.exchange(true) && listener_ != nullptr)
        {
            listener_->onPeerConnected();
        }
    }

    void BleProvisioningTransport::handleDisconnected() noexcept
    {
        const bool wasAuthenticated = authenticated_.exchange(false);
        const bool passkeyExposed = passkeyUsed_.exchange(false);
        const bool evicted = evicting_.exchange(false);
        connection_ = NO_CONNECTION;

        if (listener_ != nullptr)
        {
            if (wasAuthenticated)
            {
                listener_->onPeerDisconnected();
            }
            else if (passkeyExposed && !evicted)
            {
                listener_->onPairingFailed();
            }
        }
        advertise();
    }

    int BleProvisioningTransport::onAttributeAccess(
        std::uint16_t, std::uint16_t, ble_gatt_access_ctxt *access, void *context)
    {
        auto &self = *static_cast<BleProvisioningTransport *>(context);
        // Defense in depth: the attribute flags already require an authenticated link.
        if (!self.authenticated_)
        {
            return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
        }
        if (access->op == BLE_GATT_ACCESS_OP_WRITE_CHR && ble_uuid_cmp(access->chr->uuid, &COMMAND_ATTRIBUTE.u) == 0)
        {
            return self.handleCommandWrite(*access);
        }
        if (access->op == BLE_GATT_ACCESS_OP_READ_CHR && ble_uuid_cmp(access->chr->uuid, &STATUS_ATTRIBUTE.u) == 0)
        {
            return self.handleStatusRead(*access);
        }
        return BLE_ATT_ERR_UNLIKELY;
    }

    int BleProvisioningTransport::handleCommandWrite(ble_gatt_access_ctxt &access) noexcept
    {
        std::array<std::byte, provisioning::MAX_COMMAND_SIZE> frame{};
        std::uint16_t size = 0U;
        const int result =
            ble_hs_mbuf_to_flat(access.om, frame.data(), static_cast<std::uint16_t>(frame.size()), &size);
        if (result != 0)
        {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        if (listener_ != nullptr)
        {
            listener_->onCommand(std::span{frame}.first(size));
        }
        return 0;
    }

    int BleProvisioningTransport::handleStatusRead(ble_gatt_access_ctxt &access) noexcept
    {
        const auto status = currentStatus();
        return os_mbuf_append(access.om, status.data(), static_cast<std::uint16_t>(status.size())) == 0
                   ? 0
                   : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
} // namespace esp32::connectivity
