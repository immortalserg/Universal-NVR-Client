#pragma once

#include "IDeviceProvider.h"

#include <memory>
#include <vector>

namespace rl {

class ProviderRegistry
{
public:

    static ProviderRegistry createDefault();

    bool registerProvider(
        std::shared_ptr<IDeviceProvider> provider);

    std::shared_ptr<IDeviceProvider>
        provider(ProviderType type) const;

    std::shared_ptr<IDeviceProvider>
        provider(const QString &id) const;

    const std::vector<std::shared_ptr<IDeviceProvider>> &
        providers() const;

private:
    std::vector<std::shared_ptr<IDeviceProvider>> m_providers;
};

} // namespace rl
