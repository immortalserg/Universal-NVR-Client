#pragma once

#include "DeviceTypes.h"

#include <QList>
#include <QString>

namespace rl {

class IDeviceProvider
{
public:
    virtual ~IDeviceProvider() = default;

    virtual ProviderType type() const = 0;
    virtual QString id() const = 0;
    virtual QString displayName() const = 0;

    virtual bool isAvailable() const = 0;

    virtual QList<ConnectionMode>
        supportedConnectionModes() const = 0;

    virtual DeviceCapabilities capabilities() const = 0;

    virtual bool supports(ConnectionMode mode) const
    {
        return supportedConnectionModes().contains(mode);
    }
};

} // namespace rl
