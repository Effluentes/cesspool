#pragma once

#include <configuration/configuration/interface/ConfigurationStore.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

#include <expected>

namespace esp32::configuration
{
    class ConfigurationStore final : public ::configuration::interface::ConfigurationStore
    {
    public:
        explicit ConfigurationStore(::observability::logs::LogEmitter logEmitter = {}) noexcept
            : logger_(::observability::logs::scopes::CONFIGURATION_STORE, logEmitter)
        {
        }

        [[nodiscard]] std::expected<
            ::configuration::Configuration,
            ::configuration::interface::ConfigReaderError>
        readConfiguration() override;

        [[nodiscard]] std::expected<void, ::configuration::interface::ConfigWriterError>
        writeConfiguration(::configuration::Configuration const &configuration) override;

        [[nodiscard]] std::expected<void, ::configuration::interface::ConfigWriterError>
        eraseConfiguration() override;

    private:
        ::observability::logs::Logger logger_;
    };
} // namespace esp32::configuration
