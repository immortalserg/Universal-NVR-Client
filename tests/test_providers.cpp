#include "providers/ProviderRegistry.h"
#include "providers/reolink/ReolinkProvider.h"

#include <QtTest>

using namespace rl;

class TestProviders : public QObject
{
    Q_OBJECT

private slots:
    void defaultProviders()
    {
        auto registry = ProviderRegistry::createDefault();

        QCOMPARE(registry.providers().size(), size_t(4));

        QVERIFY(registry.provider(ProviderType::Reolink));
        QVERIFY(registry.provider(ProviderType::Tenda));
        QVERIFY(registry.provider(ProviderType::Onvif));
        QVERIFY(registry.provider(ProviderType::Generic));

        QVERIFY(!registry.provider(QStringLiteral("unknown")));
    }

    void availability()
    {
        auto registry = ProviderRegistry::createDefault();

        QVERIFY(registry.provider("reolink")->isAvailable());
        QVERIFY(registry.provider("generic")->isAvailable());

        QVERIFY(!registry.provider("tenda")->isAvailable());
        QVERIFY(!registry.provider("onvif")->isAvailable());
    }

    void connectionModes()
    {
        auto registry = ProviderRegistry::createDefault();

        auto reolink = registry.provider("reolink");
        auto generic = registry.provider("generic");

        QVERIFY(reolink->supports(ConnectionMode::Ip));
        QVERIFY(!reolink->supports(ConnectionMode::Uid));

        QVERIFY(generic->supports(ConnectionMode::Url));
        QVERIFY(!generic->supports(ConnectionMode::Uid));
    }

    void duplicateProvider()
    {
        auto registry = ProviderRegistry::createDefault();

        QVERIFY(!registry.registerProvider(
            std::make_shared<ReolinkProvider>()));

        QVERIFY(!registry.registerProvider(nullptr));

        QCOMPARE(registry.providers().size(), size_t(4));
    }
};

QTEST_GUILESS_MAIN(TestProviders)
#include "test_providers.moc"
