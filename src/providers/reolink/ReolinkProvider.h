#pragma once

#include "providers/IDeviceProvider.h"

namespace rl {

class ReolinkProvider final : public IDeviceProvider
{
public:
    ProviderType type() const override
    {
        return ProviderType::Reolink;
    }

    QString id() const override
    {
        return QStringLiteral("reolink");
    }

    QString displayName() const override
    {
        return QStringLiteral("Reolink");
    }

    bool isAvailable() const override
    {
        return true;
    }

    QList<ConnectionMode> supportedConnectionModes() const override
    {
        return {ConnectionMode::Ip};
    }

    DeviceCapabilities capabilities() const override
    {
        DeviceCapabilities c;
        c.liveView = true;
        c.playback = true;
        c.ptz = true;
        c.audio = true;
        c.snapshot = true;
        c.events = true;
        c.configuration = true;
        c.discovery = true;
        return c;
    }
};

} // namespace rl
