#include "ProviderRegistry.h"
#include "reolink/ReolinkProvider.h"
#include "generic/GenericProvider.h"
#include "tenda/TendaProvider.h"
#include "onvif/OnvifProvider.h"

#include <utility>

namespace rl {

ProviderRegistry ProviderRegistry::createDefault()
{
    ProviderRegistry registry;

    registry.registerProvider(
        std::make_shared<ReolinkProvider>());
    registry.registerProvider(
        std::make_shared<TendaProvider>());
    registry.registerProvider(
        std::make_shared<OnvifProvider>());
    registry.registerProvider(
        std::make_shared<GenericProvider>());

    return registry;
}


bool ProviderRegistry::registerProvider(
    std::shared_ptr<IDeviceProvider> p)
{
    if (!p || p->id().isEmpty())
        return false;

    if (provider(p->id()) || provider(p->type()))
        return false;

    m_providers.push_back(std::move(p));
    return true;
}

std::shared_ptr<IDeviceProvider>
ProviderRegistry::provider(ProviderType type) const
{
    for (const auto &p : m_providers) {
        if (p->type() == type)
            return p;
    }

    return nullptr;
}

std::shared_ptr<IDeviceProvider>
ProviderRegistry::provider(const QString &id) const
{
    for (const auto &p : m_providers) {
        if (p->id() == id)
            return p;
    }

    return nullptr;
}

const std::vector<std::shared_ptr<IDeviceProvider>> &
ProviderRegistry::providers() const
{
    return m_providers;
}

} // namespace rl
