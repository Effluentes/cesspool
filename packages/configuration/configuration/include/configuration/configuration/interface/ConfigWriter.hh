#pragma once

#include <configuration/configuration/Configuration.hh>
#include <expected>

namespace configuration::interface
{
    enum class ConfigWriterError
    {
        INVALID_ARGUMENT,
        STORAGE_ERROR
    };

    class ConfigWriter
    {
    public:
        virtual ~ConfigWriter() = default;

        [[nodiscard]] virtual std::expected<void, ConfigWriterError> writeConfiguration(
            configuration::Configuration const &configuration) = 0;

        [[nodiscard]] virtual std::expected<void, ConfigWriterError> eraseConfiguration() = 0;
    };
} // namespace configuration::interface
