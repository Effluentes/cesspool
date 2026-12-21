#pragma once

#include <configuration/configuration/Configuration.hh>
#include <expected>

namespace configuration::interface
{
    enum class ConfigWriterError
    {
        STORAGE_ERROR
    };

    class ConfigWriter
    {
    public:
        virtual ~ConfigWriter() = default;

        virtual std::expected<void, ConfigWriterError> writeConfiguration(
            configuration::Configuration const &configuration) = 0;
    };
} // namespace configuration::interface
