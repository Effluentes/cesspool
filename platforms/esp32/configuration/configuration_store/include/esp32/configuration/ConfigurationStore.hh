#pragma once

#include <configuration/settings/interface/ConfigurationStore.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

#include <expected>

namespace esp32::configuration
{
    class ConfigurationStore final : public ::configuration::settings::interface::ConfigurationStore
    {
    public:
        explicit ConfigurationStore(::observability::logs::LogEmitter logEmitter = {}) noexcept
            : logger_(::observability::logs::scopes::CONFIGURATION_STORE, logEmitter)
        {
        }

        [[nodiscard]] std::expected<
            ::configuration::settings::Configuration,
            ::configuration::settings::interface::ConfigReaderError>
        readConfiguration() override;

        [[nodiscard]] std::expected<void, ::configuration::settings::interface::ConfigWriterError>
        writeConfiguration(::configuration::settings::Configuration const &configuration) override;

        [[nodiscard]] std::expected<void, ::configuration::settings::interface::ConfigWriterError>
        eraseConfiguration() override;

    private:
        ::observability::logs::Logger logger_;
    };
} // namespace esp32::configuration
