#pragma once

#include <configuration/configuration/Configuration.hh>

#include <expected>

namespace configuration::interface
{
    enum class ConfigReaderError
    {
        configurationNotFound,
        invalidFormat,
        storageError
    };

    class ConfigReader
    {
    public:
        virtual ~ConfigReader() = default;

        virtual std::expected<configuration::Configuration, ConfigReaderError> readConfiguration() = 0;
    };
} // namespace configuration::interface
