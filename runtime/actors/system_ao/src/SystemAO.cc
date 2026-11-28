#include "runtime/actors/system_ao/SystemAO.hh"
#include <cstdio>

namespace runtime::actors
{
    namespace
    {
        // Opóźnienie ponowień zapobiega ciasnej pętli błędów; okres ochronny oddziela
        // końcowe logowanie od punktu resetu sprzętowego (obecnie wyłączonego).
        constexpr QP::QTimeEvtCtr RETRY_DELAY_TICKS = 2000U;
        constexpr QP::QTimeEvtCtr REBOOT_GRACE_TICKS = 200U;
    } // namespace

    SystemAO::SystemAO(
        QP::QActive &provisioningAO,
        configuration::interface::ConfigurationLoader &configurationLoader) noexcept
        : QP::QActive(Q_STATE_CAST(&SystemAO::initial)),
          provisioningAO_(provisioningAO),
          configurationLoader_(configurationLoader),
          // Stany odzyskiwania i restartu nie działają równocześnie, więc współdzielą timer
          // zamiast utrzymywać dwa niezależne źródła timeoutów.
          retryTimer_(this, static_cast<QP::QSignal>(Signals::RETRY_TIMEOUT_SIG), 0U)
    {
    }

    void SystemAO::raiseCriticalFault(FaultCode code, bool recoverable) noexcept
    {
        // Zdarzenie przechodzi przez wspólną obsługę w stanie alive, dzięki czemu błędy
        // z provisioningu i pracy operacyjnej korzystają z tej samej polityki odzyskiwania.
        auto *fault = Q_NEW(FaultRaisedEvt, static_cast<QP::QSignal>(Signals::FAULT_RAISED_SIG));
        fault->faultCode = code;
        fault->severity = FaultSeverity::Critical;
        fault->recoverable = recoverable;
        POST(fault, this);
    }

    void SystemAO::notifyDisplayConfigReady() noexcept
    {
        // Publikacja utrzymuje SystemAO niezależny od DisplayAO; każdy zainteresowany
        // subskrybent może zareagować na gotową konfigurację bez bezpośredniego wywołania.
        auto *const evt = Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::CONFIG_LOADED_SIG));
        QP::QF::PUBLISH(evt, this);
    }

    Q_STATE_DEF(SystemAO, initial)
    {
        (void)e;
        std::printf("[SystemAO] Initializing SystemAO\n");
        // Wchodzimy przez alive, bo to wspólny rodzic faz startowych i pracy operacyjnej.
        return tran(&alive);
    }

    // Stan nadrzędny skupia obsługę błędów i resetu, wspólną dla inicjalizacji i pracy.
    Q_STATE_DEF(SystemAO, alive)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: ALIVE\n");
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            // Fazy startowe są stanami potomnymi, więc QP przechodzi przez nie wewnątrz
            // maszyny stanów zamiast wymagać samopostowania podczas inicjalizacji aktora.
            return tran(&initializing);
        }

        case Signals::FAULT_RAISED_SIG:
        {
            auto const &fault = *Q_EVT_CAST(FaultRaisedEvt);
            faultCode_ = fault.faultCode;

            // Ostrzeżenie nie blokuje pracy, więc tylko je zapamiętujemy; fault krytyczny
            // wymaga przejścia do wspólnej ścieżki odzyskiwania.
            if (fault.severity == FaultSeverity::Warning)
            {
                warningFaultActive_ = true;
                std::printf("[SystemAO] Warning fault raised (code=0x%04lX)\n",
                            static_cast<unsigned long>(static_cast<std::uint32_t>(faultCode_)));
                return Q_HANDLED();
            }

            faultRecoverable_ = fault.recoverable;
            std::printf("[SystemAO] Critical fault raised (code=0x%04lX, recoverable=%d)\n",
                        static_cast<unsigned long>(static_cast<std::uint32_t>(faultCode_)), faultRecoverable_);
            return tran(&faulted);
        }

        case Signals::SYSTEM_RESET_REQ_SIG:
        {
            // Żądanie resetu operatora ma pierwszeństwo przed zwykłym cyklem odzyskiwania.
            return tran(&rebooting);
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(SystemAO, initializing)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: INITIALIZING\n");
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            // Odczyt konfiguracji jest osobnym krokiem po wejściu w tryb startowy,
            // aby operacje I/O nie wykonywały się w ramach inicjalizacji HSM.
            return tran(&readingConfig);
        }

        default:
        {
            // Nieznane dla podstanu zdarzenia przekazujemy rodzicowi, by nie dublować
            // obsługi wspólnych żądań systemowych w każdym podstanie.
            return super(&alive);
        }
        }
    }

    Q_STATE_DEF(SystemAO, readingConfig)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: READING_CONFIG\n");
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOAD_REQ_SIG:
        {
            // Ładujemy na żądanie dostarczone po uruchomieniu AO, a nie w Q_ENTRY_SIG:
            // loader może blokować, a inicjalizacja QP powinna pozostać krótka.
            std::printf("[SystemAO] CONFIG_LOAD_REQ_SIG\n");
            const auto configuration = configurationLoader_.loadConfiguration();
            if (configuration.has_value())
            {
                activeConfiguration_ = configuration.value();
                hasConfiguration_ = true;
                std::printf("[SystemAO] Configuration loaded successfully; starting system\n");
                // Dopiero po zapisaniu aktywnej kopii konfiguracji informujemy odbiorców i
                // przechodzimy do stanu, który zakłada istnienie poprawnej konfiguracji.
                notifyDisplayConfigReady();
                return tran(&operational);
            }

            // Brak pliku i niepoprawne dane wymagają tej samej naprawy: utworzenia
            // konfiguracji przez provisioning zamiast pracy na wartościach domyślnych.
            std::printf("[SystemAO] Configuration missing or invalid -> first configuration\n");
            return tran(&firstConfiguration);
        }

        default:
        {
            // Zdarzenia nieobsługiwane podczas odczytu mogą nadal należeć do initializing/alive.
            return super(&initializing);
        }
        }
    }

    Q_STATE_DEF(SystemAO, firstConfiguration)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: FIRST_CONFIGURATION\n");

            // Provisioning jest osobnym AO, bo protokół BLE może trwać długo; SystemAO
            // pozostaje dzięki temu dostępny do obsługi zdarzeń systemowych.
            // TODO [Bluetooth provisioning]:
            // Brak konfiguracji — uruchomienie trybu konfiguracji/parowania po Bluetooth (BLE).
            // provisioningAO_.POST(
            //     Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::BLE_PROVISIONING_START_REQ_SIG)),
            //     this);

            return Q_HANDLED();
        }

        case Signals::PROVISIONING_DONE_SIG:
        {
            // Sygnał oznacza zakończenie provisioningu, ale trwałym źródłem prawdy jest
            // konfiguracja zapisana przez loader, więc weryfikujemy ją ponownie.
            const auto configuration = configurationLoader_.loadConfiguration();
            if (!configuration.has_value())
            {
                std::printf("[SystemAO] Provisioning completed without a valid configuration\n");
                // Bez poprawnej konfiguracji urządzenie nie może przejść do pracy;
                // delegujemy decyzję o ponowieniu lub resecie do wspólnej obsługi faultów.
                raiseCriticalFault(FaultCode::ProvisioningInvalidConfiguration, true);
                return Q_HANDLED();
            }

            activeConfiguration_ = configuration.value();
            hasConfiguration_ = true;
            std::printf("[SystemAO] Initial configuration saved; starting system\n");
            notifyDisplayConfigReady();
            return tran(&operational);
        }

        case Signals::PROVISIONING_FAILED_SIG:
        case Signals::PROVISIONING_CANCELLED_SIG:
        {
            // To pierwsza konfiguracja, więc anulowanie pozostawia system bez warunków
            // do pracy i wymaga tej samej ścieżki odzyskiwania co błąd provisioningu.
            std::printf("[SystemAO] Initial provisioning failed or cancelled\n");
            raiseCriticalFault(FaultCode::ProvisioningAborted, true);
            return Q_HANDLED();
        }

        default:
        {
            return super(&initializing);
        }
        }
    }

    Q_STATE_DEF(SystemAO, operational)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            // Ten stan jest osiągalny dopiero po uzyskaniu poprawnej konfiguracji.
            std::printf("[SystemAO] State: OPERATIONAL\n");
            return Q_HANDLED();
        }

        case Signals::RECONFIGURE_REQ_SIG:
        {
            // Nie opuszczamy stanu operational: dotychczasowa konfiguracja nadal działa,
            // dopóki nowa nie zostanie poprawnie zapisana i zweryfikowana.
            // TODO [Bluetooth / reconfiguration]:
            // Ponowne uruchomienie konfiguracji po Bluetooth / provisioningAO_.
            // provisioningAO_.POST(
            //     Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::PROVISIONING_RECONFIGURE_SIG)),
            //     this);
            return Q_HANDLED();
        }

        case Signals::CONFIG_CHANGED_SIG:
        case Signals::PROVISIONING_DONE_SIG:
        {
            // Zmiana jest zatwierdzana dopiero po odczytaniu poprawnego zapisu; błędna
            // aktualizacja nie może zastąpić konfiguracji, na której system już działa.
            const auto configuration = configurationLoader_.loadConfiguration();
            if (!configuration.has_value())
            {
                std::printf("[SystemAO] Updated configuration invalid; keeping active configuration\n");
                return Q_HANDLED();
            }
            activeConfiguration_ = configuration.value();
            hasConfiguration_ = true;
            std::printf("[SystemAO] Configuration updated\n");
            notifyDisplayConfigReady();
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_FAILED_SIG:
        case Signals::PROVISIONING_CANCELLED_SIG:
        {
            // Nie traktujemy przerwanej rekonfiguracji jak awarii krytycznej, bo aktywna
            // konfiguracja pozostała niezmieniona i system może dalej pracować.
            std::printf("[SystemAO] Reconfiguration aborted or failed; keeping active configuration\n");
            return Q_HANDLED();
        }

        case Signals::OPERATIONAL_STABLE_SIG:
        {
            // Licznik zerujemy dopiero po potwierdzeniu stabilnej pracy, a nie przy
            // samym wejściu po retry, by kolejne szybkie awarie zużywały limit prób.
            retryAttempts_ = 0U;
            warningFaultActive_ = false;
            return Q_HANDLED();
        }

        default:
        {
            return super(&alive);
        }
        }
    }

    Q_STATE_DEF(SystemAO, faulted)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: FAULTED (code=0x%04lX, attempt=%u/%u)\n",
                        static_cast<unsigned long>(static_cast<std::uint32_t>(faultCode_)),
                        retryAttempts_,
                        maxRecoveryAttempts_);

            // Ponawiamy tylko błędy oznaczone jako odwracalne i tylko w ramach limitu;
            // pozostałe przypadki eskalujemy, zamiast zapętlać nieudaną naprawę.
            if (faultRecoverable_ && (retryAttempts_ < maxRecoveryAttempts_))
            {
                retryTimer_.armX(RETRY_DELAY_TICKS, 0U);
            }
            else
            {
                std::printf("[SystemAO] Unrecoverable fault or max retries reached -> escalating to REBOOT\n");
                return tran(&rebooting);
            }
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            // Współdzielony timer musi być wyłączony przy opuszczaniu stanu, żeby
            // timeout starej próby nie został obsłużony już w innym stanie.
            retryTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::RETRY_TIMEOUT_SIG:
        {
            // Każde faktyczne wznowienie zużywa jedną próbę; licznik pozostaje aktywny
            // aż do OPERATIONAL_STABLE_SIG, które potwierdza udany powrót.
            ++retryAttempts_;
            return tran(&alive);
        }

        case Signals::SYSTEM_RESET_REQ_SIG:
        {
            // Ręczne żądanie resetu nie zużywa budżetu automatycznych prób naprawy.
            return tran(&rebooting);
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(SystemAO, rebooting)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: REBOOTING\n");
            // Krótki timeout oddziela decyzję o resecie od jego wykonania, dając
            // ścieżce restartu własny, kontrolowany punkt zakończenia.
            retryTimer_.armX(REBOOT_GRACE_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            // Anulujemy timeout, jeśli reset zostanie zastąpiony innym przejściem.
            retryTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::RETRY_TIMEOUT_SIG:
        {
            std::printf("[SystemAO] Executing hardware reset now!\n");
            // Wywołanie pozostaje wyłączone, aby podczas testów można było obserwować
            // przejście do REBOOTING bez automatycznego restartowania płytki.
            // esp_restart();
            return Q_HANDLED();
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

} // namespace runtime::actors