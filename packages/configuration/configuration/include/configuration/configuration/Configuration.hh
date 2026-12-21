#pragma once

#include <cstdint>
#include <string>

namespace configuration
{
    enum class Language : std::uint8_t
    {
        english = 0,
        polish,
        // Persisted numeric values: append new languages before count; do not reorder.
        count
    };
    struct WifiConfiguration
    {
        std::string ssid;
        std::string password;
    };
    struct Configuration
    {
        Language language = Language::english;
        WifiConfiguration wifi;
    };
}