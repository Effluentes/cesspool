#pragma once

#include <configuration/settings/Configuration.hh>

#include <expected>

namespace configuration::settings::interface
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

        virtual std::expected<configuration::settings::Configuration, ConfigReaderError> readConfiguration() = 0;
    };
} // namespace configuration::settings::interface
