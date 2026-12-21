#pragma once

#include <configuration/configuration/interface/ConfigurationStore.hh>

#include <expected>

namespace esp32::configuration
{
    class ConfigurationStore final : public ::configuration::interface::ConfigurationStore
    {
    public:
        std::expected<::configuration::Configuration, ::configuration::interface::ConfigReaderError>
        readConfiguration() override;

        std::expected<void, ::configuration::interface::ConfigWriterError> writeConfiguration(
            ::configuration::Configuration const &configuration) override;
    };
} // namespace esp32::configuration
