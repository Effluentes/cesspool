#pragma once

#include <configuration/settings/Configuration.hh>

#include <expected>

namespace configuration::settings::interface
{
    enum class ConfigWriterError
    {
        invalidArgument,
        storageError
    };

    class ConfigWriter
    {
    public:
        virtual ~ConfigWriter() = default;

        [[nodiscard]] virtual std::expected<void, ConfigWriterError> writeConfiguration(
            configuration::settings::Configuration const &configuration) = 0;

        [[nodiscard]] virtual std::expected<void, ConfigWriterError> eraseConfiguration() = 0;
    };
} // namespace configuration::settings::interface
