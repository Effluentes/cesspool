#pragma once

#include <configuration/configuration/interface/ConfigReader.hh>
#include <configuration/configuration/interface/ConfigWriter.hh>

namespace configuration::interface
{
    class ConfigurationStore : public ConfigReader, public ConfigWriter
    {
    public:
        ~ConfigurationStore() override = default;
    };
} // namespace configuration::interface
