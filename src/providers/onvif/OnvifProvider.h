#pragma once

#include "providers/IDeviceProvider.h"

namespace rl {

class OnvifProvider final : public IDeviceProvider
{
public:
    ProviderType type() const override
    {
        return ProviderType::Onvif;
    }

    QString id() const override
    {
        return QStringLiteral("onvif");
    }

    QString displayName() const override
    {
        return QStringLiteral("ONVIF");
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
