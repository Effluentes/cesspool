#pragma once

#include <qpcpp.hpp>

namespace runtime::actors
{
    class WiFiAO final : public QP::QActive
    {
    public:
        WiFiAO() noexcept;

        WiFiAO(WiFiAO const &) = delete;
        WiFiAO &operator=(WiFiAO const &) = delete;

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(operational);
        Q_STATE_DECL(off);
        Q_STATE_DECL(initializing);
        Q_STATE_DECL(provisioning);
        Q_STATE_DECL(stationMode);
        Q_STATE_DECL(disconnected);
        Q_STATE_DECL(connecting);
        Q_STATE_DECL(scanning);
        Q_STATE_DECL(associating);
        Q_STATE_DECL(acquiringIp);
        Q_STATE_DECL(connected);
        Q_STATE_DECL(healthy);
        Q_STATE_DECL(degraded);
    };
}
