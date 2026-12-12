#pragma once

#include "providers/IDeviceProvider.h"

namespace rl {

class GenericProvider final : public IDeviceProvider
{
public:
    ProviderType type() const override
    {
        return ProviderType::Generic;
    }

    QString id() const override
    {
        return QStringLiteral("generic");
    }

    QString displayName() const override
    {
        return QStringLiteral("RTSP / HTTP");
    }

    bool isAvailable() const override
    {
        return true;
    }

    QList<ConnectionMode> supportedConnectionModes() const override
    {
        return {ConnectionMode::Url};
    }

    DeviceCapabilities capabilities() const override
    {
        DeviceCapabilities c;
        c.liveView = true;
        c.audio = true;
        return c;
    }
};

} // namespace rl
