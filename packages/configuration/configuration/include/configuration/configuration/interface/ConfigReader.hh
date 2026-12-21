#pragma once

#include <configuration/configuration/Configuration.hh>
#include <expected>

namespace configuration::interface
{
    enum class ConfigReaderError
    {
        CONFIGURATION_NOT_FOUND,
        INVALID_FORMAT,
        STORAGE_ERROR
    };

    class ConfigReader
    {
    public:
        virtual ~ConfigReader() = default;

        virtual std::expected<configuration::Configuration, ConfigReaderError> readConfiguration() = 0;
    };
} // namespace configuration::interface
