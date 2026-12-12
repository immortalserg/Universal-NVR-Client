#include "providers/ProviderRegistry.h"
#include "providers/reolink/ReolinkProvider.h"

#include "providers/reolink/BcUdpCodec.h"
#include <QtTest>

using namespace rl;

class TestProviders : public QObject
{
    Q_OBJECT

private slots:
    void bcUdpFraming()
    {
        using namespace rl::bcudp;
        const auto wire = QByteArray::fromHex(
            "10cf872a07000000000000000c0000000500000068656c6c6f");
        const auto data = decode(wire);
        QVERIFY(data.has_value());
        QCOMPARE(data->connection, quint32(7));
        QCOMPARE(data->sequence, quint32(12));
        QCOMPARE(data->payload, QByteArray("hello"));
        QCOMPARE(encode(*data), wire);
        QVERIFY(!decode(wire.chopped(1)));
        QVERIFY(!decode(wire + QByteArray("x")));
        for (auto kind : {Kind::Ack, Kind::Discovery}) {
            Datagram packet;
            packet.kind = kind;
            packet.connection = 9;
            packet.sequence = 15;
            packet.group = 2;
            packet.rate = 12345;
            packet.transaction = 42;
            packet.checksum = 0x12345678;
            packet.payload = QByteArray::fromHex("000102");
            const auto bytes = encode(packet);
            const auto parsed = decode(bytes);
            QVERIFY(parsed.has_value());
            QCOMPARE(encode(*parsed), bytes);
            QVERIFY(!decode(bytes.chopped(1)));
        }
        QVERIFY(!decode(QByteArray(20, '\\0')));
    }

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
