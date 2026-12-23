#pragma once

#include <configuration/settings/interface/ConfigReader.hh>
#include <configuration/settings/interface/ConfigWriter.hh>

namespace configuration::settings::interface
{
    class ConfigurationStore : public ConfigReader, public ConfigWriter
    {
    public:
        ~ConfigurationStore() override = default;
    };
} // namespace configuration::settings::interface
