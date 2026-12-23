#pragma once

#include <qpcpp.hpp>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

namespace runtime::actors
{
    class ProvisioningAO final : public QP::QActive
    {
    public:
        explicit ProvisioningAO(observability::logs::LogEmitter logEmitter = {}) noexcept;

        ProvisioningAO(ProvisioningAO const &) = delete;
        ProvisioningAO &operator=(ProvisioningAO const &) = delete;
        ProvisioningAO(ProvisioningAO &&) = delete;
        ProvisioningAO &operator=(ProvisioningAO &&) = delete;

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(idle);
        Q_STATE_DECL(provisioning);

        observability::logs::Logger logger_;
    };
} // namespace runtime::actors
