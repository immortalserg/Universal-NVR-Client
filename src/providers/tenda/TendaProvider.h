#pragma once

#include "providers/IDeviceProvider.h"

namespace rl {

class TendaProvider final : public IDeviceProvider
{
public:
    ProviderType type() const override
    {
        return ProviderType::Tenda;
    }

    QString id() const override
    {
        return QStringLiteral("tenda");
    }

    QString displayName() const override
    {
        return QStringLiteral("Tenda");
    }

    bool isAvailable() const override
    {
        return false;
    }

    QList<ConnectionMode> supportedConnectionModes() const override
    {
        return {};
    }

    DeviceCapabilities capabilities() const override
    {
        return {};
    }
};

} // namespace rl
