#include "providers/tenda/TencentXp2pTransport.h"
#include "providers/tenda/FlvPacketSource.h"
#include <future>
#include "providers/tenda/FlvLocalChannel.h"
#include "providers/tenda/FlvStreamReader.h"
#include <QTemporaryDir>
#include <QFile>
#include "providers/tenda/Xp2pHelperProcess.h"
#include "providers/tenda/Xp2pLibrary.h"
#include "providers/tenda/ITendaTransport.h"
#include "providers/reolink/P2pLiveStream.h"
#include "protocol/BcPreviewFrame.h"
#include "providers/ProviderRegistry.h"
#include "providers/reolink/ReolinkProvider.h"

#include "providers/reolink/BcUdpCodec.h"
#include "providers/reolink/BcUdpCrypto.h"
#include "providers/reolink/UidLookupClient.h"
#include "providers/reolink/P2pRegistration.h"
#include "providers/reolink/P2pRegistrationClient.h"
#include "providers/reolink/P2pNegotiationClient.h"
#include "providers/reolink/BcUdpReassembly.h"
#include "providers/reolink/P2pHeartbeat.h"
#include "providers/reolink/BcUdpFragmentation.h"
#include "providers/reolink/BcUdpAck.h"
#include "providers/reolink/BcUdpRetransmission.h"
#include "providers/reolink/BcUdpConnection.h"
#include "providers/reolink/UidSession.h"
#include "providers/reolink/P2pLoginClient.h"
#include "providers/reolink/AuthenticatedUidSession.h"
#include <QtTest>

using namespace rl;

class TestProviders : public QObject
{
    Q_OBJECT

private slots:
    void tendaTransportLifecycle()
    {
        using namespace rl::tenda;
        TencentXp2pTransport transport("/nonexistent/xp2p-helper");
        QVERIFY(transport.backend()==Backend::TencentXp2p);
        QVERIFY(transport.state()==State::Idle);
        int failures=0;
        transport.startStream({},[](QByteArray){},[&](QString){++failures;});
        QCOMPARE(failures,1);
        transport.open(Credentials{Uid::parse("LB123456"),"admin","test"},
            [&](bool ok,QString){ QVERIFY(!ok); ++failures; });
        QCOMPARE(failures,2);
        QVERIFY(transport.state()==State::Failed);
        transport.close();
        QVERIFY(transport.state()==State::Closed);
    }

    void tendaPacketSource()
    {
        rl::tenda::FlvPacketSource source;
        QVERIFY(source.append("abcdef"));
        unsigned char out[8]{};
        QCOMPARE(source.read(out,2),2);
        QCOMPARE(QByteArray(reinterpret_cast<char *>(out),2),QByteArray("ab"));
        QCOMPARE(source.read(out,8),4);
        QCOMPARE(QByteArray(reinterpret_cast<char *>(out),4),QByteArray("cdef"));
        auto pending=std::async(std::launch::async,[&]{
            unsigned char b[8]{};
            return source.read(b,8);
        });
        source.close();
        QCOMPARE(pending.get(),0);
        QVERIFY(!source.append("late"));
        rl::tenda::FlvPacketSource overflow;
        QVERIFY(!overflow.append(QByteArray(16*1024*1024+1,'x')));
        QCOMPARE(overflow.read(out,8),0);
    }

    void tendaLocalMedia()
    {
        rl::tenda::FlvLocalChannel channel;
        QList<QByteArray> packets;
        QString error;
        const auto path = channel.start([&](const QByteArray &p){ packets.append(p); },
            [&](QString reason){ error=reason; },5000);
        QVERIFY(!path.isEmpty());
        QLocalSocket sender;
        sender.connectToServer(path);
        QTRY_COMPARE(sender.state(),QLocalSocket::ConnectedState);
        const auto header=QByteArray::fromHex("464c5601050000000900000000");
        const auto tag=QByteArray::fromHex("09000003000000000000001701000000000e");
        sender.write(header.left(5)); sender.flush();
        sender.write(header.mid(5)+tag); sender.flush();
        QTRY_COMPARE(packets.size(),qsizetype(2));
        QCOMPARE(packets[0],header);
        QCOMPARE(packets[1],tag);
        QVERIFY(error.isEmpty());
        auto bad=tag; bad[bad.size()-1]=char(0);
        sender.write(bad); sender.flush();
        QTRY_VERIFY(!error.isEmpty());
        channel.close();
    }

    void tendaFlvFraming()
    {
        rl::tenda::FlvStreamReader reader;
        const auto header = QByteArray::fromHex("464c5601050000000900000000");
        const auto tag = QByteArray::fromHex("09000003000000000000001701000000000e");
        QList<QByteArray> packets;
        auto receive = [&](const QByteArray &packet){ packets.append(packet); };
        const auto wire = header + tag + tag;
        for (char c : wire)
            QVERIFY(reader.feed(QByteArray(1,c),receive));
        QCOMPARE(packets.size(),qsizetype(3));
        QCOMPARE(packets[0],header);
        QCOMPARE(packets[1],tag);
        QCOMPARE(packets[2],tag);
        auto bad = tag;
        bad[bad.size()-1] = char(0);
        QVERIFY(!reader.feed(bad,receive));
        QVERIFY(!reader.feed(tag,receive));
        reader.reset();
        QVERIFY(!reader.feed(QByteArray("BAD123456"),receive));
        reader.reset();
        QVERIFY(reader.feed(wire,receive));
        QCOMPARE(packets.size(),qsizetype(6));
    }

    void xp2pHelperExchange()
    {
        using namespace rl::tenda;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile script(dir.filePath("helper"));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write(R"SH(#!/bin/sh
IFS= read -r request || exit 1
printf '{"status":"ready"}\n'
IFS= read -r request || exit 1
printf '{"id":"1","status":"ok","data":{"channel":2}}\n'
IFS= read -r request || exit 1
printf '{"id":"999","status":"ok"}\n'
IFS= read -r request
)SH");
        script.close();
        QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        Xp2pHelperProcess helper;
        bool ready = false;
        QVERIFY(helper.start(script.fileName(), Credentials{Uid::parse("LB123456"),"admin","test"},
            [&](bool ok, QString){ ready = ok; }, 5000));
        QTRY_VERIFY_WITH_TIMEOUT(ready, 5000);
        bool received = false;
        QVERIFY(helper.command("channels", {}, [&](bool ok,QJsonObject data){
            QVERIFY(ok);
            QCOMPARE(data.value("channel").toInt(),2);
            received = true;
        }));
        QVERIFY(!helper.command("busy", {}, [](bool,QJsonObject){}));
        QTRY_VERIFY_WITH_TIMEOUT(received,5000);
        bool rejected = false;
        QVERIFY(helper.command("status", {}, [&](bool ok,QJsonObject){ rejected = !ok; }));
        QTRY_VERIFY_WITH_TIMEOUT(rejected,5000);
        QVERIFY(helper.state() == State::Failed);
        helper.close();
    }

    void xp2pHelperInvalidPath()
    {
        using namespace rl::tenda;
        Xp2pHelperProcess helper;
        int calls = 0;
        QVERIFY(!helper.start(QStringLiteral("/nonexistent/xp2p-helper"),
            Credentials{Uid::parse(QStringLiteral("LB123456")),QStringLiteral("admin"),QStringLiteral("secret")},
            [&](bool ok, QString error){ QVERIFY(!ok); QVERIFY(!error.isEmpty()); ++calls; }));
        QCOMPARE(calls,1);
        QVERIFY(helper.state() == State::Failed);
        helper.close();
        QVERIFY(helper.state() == State::Closed);
        QCOMPARE(calls,1);
    }

    void xp2pLibraryDiagnostics()
    {
        rl::tenda::Xp2pLibrary lib;
        QVERIFY(!lib.loaded());
        QVERIFY(!lib.open(QStringLiteral("libxnet.so")));
        QVERIFY(!lib.error().isEmpty());
        QVERIFY(!lib.open(QStringLiteral("/nonexistent/xp2p/libxnet.so")));
        const QStringList names{QStringLiteral("test_symbol")};
        QCOMPARE(lib.missingSymbols(names), names);
        lib.close();
        QVERIFY(!lib.loaded());
        QVERIFY(lib.error().isEmpty());
    }

    void tendaUidClassification()
    {
        using namespace rl::tenda;
        const auto uid = Uid::parse(QStringLiteral(" LB123456 "));
        QVERIFY(uid.valid());
        QVERIFY(uid.hasLbPrefix());
        QVERIFY(selectBackend(uid) == Backend::Unknown);
        QVERIFY(selectBackend(uid, Backend::TencentXp2p) == Backend::TencentXp2p);
        QVERIFY(selectBackend(uid, Backend::AlibabaLinkVisual) == Backend::AlibabaLinkVisual);
        for (const auto &bad : {QString(), QStringLiteral("LB"), QStringLiteral("LB/123"), QStringLiteral("LB 123"), QString(129,u'A')}) {
            QVERIFY(!Uid::parse(bad).valid());
            QVERIFY(selectBackend(Uid::parse(bad), Backend::TencentXp2p) == Backend::Unknown);
        }
    }

    void archiveRequest()
    {
        using namespace rl::bc;
        const auto epoch = QDateTime(QDate(2026,12,13),QTime(10,20,30)).toSecsSinceEpoch();
        for (bool main : {false,true}) {
            const auto wire = playbackFrame(4,main,QStringLiteral("A&B"),epoch,Cipher::Xor,{});
            QVERIFY(wire.size() > 24);
            QCOMPARE(qFromLittleEndian<quint32>(wire.constData()+4),quint32(143));
            QCOMPARE(qFromLittleEndian<quint32>(wire.constData()+8),quint32(wire.size()-24));
            QCOMPARE(quint8(wire[12]),quint8(4));
            QCOMPARE(quint8(wire[13]),quint8(main?0:1));
            const auto xml = xorCrypt(wire.mid(24),4);
            QVERIFY(xml.contains("<uid>A&amp;B</uid>"));
            QVERIFY(xml.contains("<channelId>4</channelId>"));
            QVERIFY(xml.contains("<hour>10</hour><minute>20</minute><second>30</second>"));
            QVERIFY(xml.contains("<hour>23</hour><minute>59</minute><second>59</second>"));
            QVERIFY(xml.contains(main?"<streamType>mainStream</streamType>":"<streamType>subStream</streamType>"));
        }
        QVERIFY(playbackFrame(-1,true,{},epoch,Cipher::None,{}).isEmpty());
        QVERIFY(playbackFrame(0,true,{},0,Cipher::None,{}).isEmpty());
    }

    void archiveMediaReplies()
    {
        using namespace rl::bcudp;
        P2pMediaReader reader;
        QByteArray wire(24,char(0));
        qToLittleEndian<quint32>(0x0abcdef0,wire.data());
        qToLittleEndian<quint32>(143,wire.data()+4);
        qToLittleEndian<quint16>(20,wire.data()+14);
        qToLittleEndian<quint16>(200,wire.data()+16);
        qToLittleEndian<quint16>(0x6414,wire.data()+18);
        QVERIFY(reader.feed(wire.left(19),rl::bc::Cipher::None,{},20,143));
        QVERIFY(reader.feed(wire.mid(19),rl::bc::Cipher::None,{},20,143));
        qToLittleEndian<quint16>(401,wire.data()+16);
        QVERIFY(!reader.feed(wire,rl::bc::Cipher::None,{},20,143));
        reader.reset();
        QVERIFY(reader.feed(wire,rl::bc::Cipher::None,{},20,3));
    }

    void p2pMediaReader()
    {
        using namespace rl::bcudp;
        P2pMediaReader reader;
        QByteArray wire(24, char(0));
        qToLittleEndian<quint32>(0x0abcdef0,wire.data());
        qToLittleEndian<quint32>(3,wire.data()+4);
        qToLittleEndian<quint16>(20,wire.data()+14);
        qToLittleEndian<quint16>(200,wire.data()+16);
        qToLittleEndian<quint16>(0x6414,wire.data()+18);
        QVERIFY(reader.feed(wire.left(13),rl::bc::Cipher::None,{}));
        QVERIFY(reader.feed(wire.mid(13),rl::bc::Cipher::None,{}));
        qToLittleEndian<quint32>(1,wire.data()+20);
        QVERIFY(!reader.feed(wire,rl::bc::Cipher::None,{}));
        reader.reset();
        qToLittleEndian<quint32>(0,wire.data()+20);
        qToLittleEndian<quint16>(401,wire.data()+16);
        QVERIFY(!reader.feed(wire,rl::bc::Cipher::None,{}));
        P2pLiveStream stream;
        stream.close();
        QVERIFY(!stream.start("uid","admin","test",0,true,[](const auto &) {},{},{}));
    }

    void previewRequest()
    {
        using namespace rl::bc;
        const auto wire = previewFrame(2, false, Cipher::Xor, {});
        QVERIFY(wire.size() > 24);
        QCOMPARE(qFromLittleEndian<quint32>(wire.constData()+4), quint32(3));
        QCOMPARE(qFromLittleEndian<quint32>(wire.constData()+8), quint32(wire.size()-24));
        QCOMPARE(quint8(wire[12]), quint8(2));
        QCOMPARE(quint8(wire[13]), quint8(1));
        const auto xml = xorCrypt(wire.mid(24), 2);
        QVERIFY(xml.contains("<channelId>2</channelId>"));
        QVERIFY(xml.contains("<handle>256</handle>"));
        QVERIFY(xml.contains("<streamType>subStream</streamType>"));
        QVERIFY(previewFrame(-1, true, Cipher::Xor, {}).isEmpty());
    }

    void p2pDeviceInfo()
    {
        using namespace rl::bcudp;
        P2pLoginClient login;
        QVERIFY(login.start("admin", "test", "nonce", [](const QByteArray &) { return true; }));
        const auto body = rl::bc::xorCrypt(
            "<body><DeviceInfo><name>Test NVR</name><type>NVR</type>"
            "<channelNum>8</channelNum></DeviceInfo></body>", 0);
        QByteArray reply(24, char(0));
        qToLittleEndian<quint32>(0x0abcdef0, reply.data());
        qToLittleEndian<quint32>(1, reply.data()+4);
        qToLittleEndian<quint32>(quint32(body.size()), reply.data()+8);
        qToLittleEndian<quint16>(1, reply.data()+14);
        qToLittleEndian<quint16>(200, reply.data()+16);
        qToLittleEndian<quint16>(0x6414, reply.data()+18);
        login.feed(reply + body);
        QVERIFY(login.state() == P2pLoginClient::State::Authenticated);
        const auto info = login.deviceInfo();
        QCOMPARE(info.name, QStringLiteral("Test NVR"));
        QCOMPARE(info.channelNum, 8);
        QVERIFY(info.isNvr);
    }

    void p2pNonceFallback()
    {
        using namespace rl::bcudp;
        P2pLoginClient login;
        QList<QByteArray> sent;
        QVERIFY(login.start("admin", "test", "", [&](const QByteArray &wire) {
            sent.append(wire); return true;
        }));
        QVERIFY(login.state() == P2pLoginClient::State::WaitingNonce);
        QCOMPARE(sent.size(), qsizetype(1));
        QCOMPARE(sent.first().toHex(), QByteArray("f0debc0a01000000000000000000010012dc1465"));
        const auto body = rl::bc::xorCrypt("<body><nonce>abc</nonce></body>", 0);
        QByteArray reply(20, char(0));
        qToLittleEndian<quint32>(0x0abcdef0, reply.data());
        qToLittleEndian<quint32>(1, reply.data()+4);
        qToLittleEndian<quint32>(quint32(body.size()), reply.data()+8);
        qToLittleEndian<quint16>(1, reply.data()+14);
        qToLittleEndian<quint16>(0xdd02, reply.data()+16);
        qToLittleEndian<quint16>(0x6514, reply.data()+18);
        reply += body;
        login.feed(reply.left(12));
        QCOMPARE(sent.size(), qsizetype(1));
        login.feed(reply.mid(12));
        QCOMPARE(sent.size(), qsizetype(2));
        QCOMPARE(sent.last(), rl::bc::loginFrame("admin", "test", "abc"));
        QVERIFY(login.state() == P2pLoginClient::State::Waiting);
        QVERIFY(login.cipher() == rl::bc::Cipher::Aes);
    }

    void authenticatedUidLifecycle()
    {
        using namespace rl::bcudp;
        AuthenticatedUidSession session;
        QVERIFY(!session.authenticated());
        QVERIFY(!session.send("command"));
        QString error;
        bool ready = false;
        QVERIFY(session.start(" ", "admin", "test",
                              [&](QByteArray) { ready = true; },
                              [](QByteArray) {}, [&](QString reason) { error = reason; }));
        QVERIFY(!error.isEmpty());
        QVERIFY(!ready);
        QVERIFY(!session.authenticated());
        QVERIFY(!session.send("command"));
        session.close();
        QVERIFY(!session.start("test", "admin", "test", [](QByteArray) {},
                               [](QByteArray) {}, {}));
    }

    void p2pLogin()
    {
        using namespace rl::bcudp;
        P2pLoginClient login;
        QByteArray sent;
        QVERIFY(login.start("admin", "test-password", "nonce", [&](const QByteArray &wire) {
            sent = wire; return true;
        }));
        QCOMPARE(sent, rl::bc::loginFrame("admin", "test-password", "nonce"));
        QVERIFY(login.key().isEmpty());
        QByteArray reply(24, char(0));
        qToLittleEndian<quint32>(0x0abcdef0, reply.data());
        qToLittleEndian<quint32>(1, reply.data()+4);
        qToLittleEndian<quint16>(1, reply.data()+14);
        qToLittleEndian<quint16>(200, reply.data()+16);
        qToLittleEndian<quint16>(0x6414, reply.data()+18);
        QVERIFY(login.feed(reply.left(10)).isEmpty());
        QCOMPARE(login.feed(reply.mid(10) + "tail"), QByteArray("tail"));
        QVERIFY(login.state() == P2pLoginClient::State::Authenticated);
        QCOMPARE(login.key(), rl::bc::aesKey("nonce", "test-password"));
        P2pLoginClient rejected;
        QVERIFY(rejected.start("admin", "bad", "nonce", [](const QByteArray &) { return true; }));
        qToLittleEndian<quint16>(401, reply.data()+16);
        QVERIFY(rejected.feed(reply).isEmpty());
        QVERIFY(rejected.state() == P2pLoginClient::State::Failed);
        QVERIFY(rejected.key().isEmpty());
    }

    void uidSessionLifecycle()
    {
        using namespace rl::bcudp;
        UidSession session;
        QVERIFY(session.state() == UidSession::State::Idle);
        QVERIFY(!session.send("test"));
        QString error;
        bool ready = false;
        QVERIFY(session.start(" ", [&](NegotiatedPeer) { ready = true; },
                              [](QByteArray) {}, [&](QString reason) { error = reason; }));
        QVERIFY(session.state() == UidSession::State::Failed);
        QVERIFY(!error.isEmpty());
        QVERIFY(!ready);
        QVERIFY(!session.send("test"));
        UidSession closed;
        closed.close();
        QVERIFY(closed.state() == UidSession::State::Closed);
        QVERIFY(!closed.start("test", [](NegotiatedPeer) {}, [](QByteArray) {}, {}));
    }

    void socketTransport()
    {
        using namespace rl::bcudp;
        QUdpSocket a, b;
        QVERIFY(a.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        QVERIFY(b.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        NegotiatedPeer peer;
        peer.endpoint.address = QHostAddress::LocalHost;
        peer.endpoint.port = b.localPort();
        peer.confirmation.cid = 11;
        peer.confirmation.did = 22;
        peer.confirmation.route = QStringLiteral("relay");
        QByteArray received;
        QString error;
        BcUdpConnection connection;
        QVERIFY(connection.start(&a, peer, [&](QByteArray data) { received += data; },
                                  [&](QString reason) { error = reason; }));
        QVERIFY(connection.send(QByteArray("request")));
        QVERIFY(b.waitForReadyRead(1000) || b.hasPendingDatagrams());
        // Discard the original datagram, without acknowledging it.
        while (b.hasPendingDatagrams()) {
            QByteArray wire;
            wire.resize(b.pendingDatagramSize());
            b.readDatagram(wire.data(), wire.size());
        }
        bool retried = false;
        QObject::connect(&b, &QUdpSocket::readyRead, &b, [&] {
            while (b.hasPendingDatagrams()) {
                QByteArray wire;
                wire.resize(b.pendingDatagramSize());
                b.readDatagram(wire.data(), wire.size());
                auto p = decode(wire);
                if (!p || p->kind != Kind::Data || p->payload != "request") continue;
                retried = true;
                Datagram ack;
                ack.kind = Kind::Ack;
                ack.connection = 11;
                ack.sequence = p->sequence;
                b.writeDatagram(encode(ack), QHostAddress::LocalHost, a.localPort());
            }
        });
        QTRY_VERIFY_WITH_TIMEOUT(retried, 2000);
        Datagram response;
        response.kind = Kind::Data;
        response.connection = 11;
        response.sequence = 1;
        response.payload = "world";
        b.writeDatagram(encode(response), QHostAddress::LocalHost, a.localPort());
        response.sequence = 0;
        response.payload = "hello ";
        b.writeDatagram(encode(response), QHostAddress::LocalHost, a.localPort());
        QTRY_COMPARE_WITH_TIMEOUT(received, QByteArray("hello world"), 2000);
        QVERIFY(error.isEmpty());
        connection.stop();
    }

    void retransmission()
    {
        using namespace rl::bcudp;
        Retransmission queue;
        Datagram p;
        p.kind = Kind::Data;
        p.payload = "abc";
        for (quint32 i = 0; i < 4; ++i) {
            p.sequence = i;
            QVERIFY(queue.track(p, 0));
        }
        QVERIFY(!queue.track(p, 0));
        QCOMPARE(queue.bytes(), qsizetype(12));
        QVERIFY(queue.due(99).isEmpty());
        QCOMPARE(queue.due(100).size(), qsizetype(4));
        QVERIFY(queue.due(101).isEmpty());
        Datagram ack;
        ack.kind = Kind::Ack;
        ack.connection = 7;
        ack.sequence = 0;
        ack.payload = QByteArray::fromHex("000001");
        queue.acknowledge(ack, 7, 4);
        QCOMPARE(queue.size(), qsizetype(2));
        QCOMPARE(queue.bytes(), qsizetype(6));
        auto retry = queue.due(200);
        QCOMPARE(retry.size(), qsizetype(2));
        QCOMPARE(retry.at(0).sequence, quint32(1));
        QCOMPARE(retry.at(1).sequence, quint32(2));
        QVERIFY(queue.expired(15000));
        QVERIFY(queue.due(15000).isEmpty());
    }

    void acknowledgements()
    {
        using namespace rl::bcudp;
        Reassembly receiver;
        auto initial = makeAck(receiver, 7, 0);
        QCOMPARE(initial.sequence, quint32(0xffffffffu));
        QCOMPARE(initial.group, quint32(0xffffffffu));
        QVERIFY(!acknowledges(initial, 0, 7, 5));
        Datagram p;
        p.kind = Kind::Data;
        p.connection = 9;
        p.payload = "x";
        p.sequence = 0;
        QVERIFY(receiver.insert(p, 9) == Reassembly::Result::Accepted);
        receiver.takeContiguous();
        p.sequence = 3;
        QVERIFY(receiver.insert(p, 9) == Reassembly::Result::Accepted);
        auto ack = makeAck(receiver, 7, 1000000);
        QCOMPARE(ack.sequence, quint32(0));
        QCOMPARE(ack.payload, QByteArray::fromHex("000001"));
        QCOMPARE(ack.rate, quint32(1000000));
        QVERIFY(acknowledges(ack, 0, 7, 5));
        QVERIFY(!acknowledges(ack, 1, 7, 5));
        QVERIFY(acknowledges(ack, 3, 7, 5));
        QVERIFY(!acknowledges(ack, 3, 8, 5));
        QVERIFY(!acknowledges(ack, 3, 7, 3));
    }

    void fragmentationRoundTrip()
    {
        using namespace rl::bcudp;
        Fragmentation sender(0xffffffffu);
        Reassembly receiver(0xffffffffu);
        QByteArray input(3000, 'x');
        input[1330] = 'y';
        auto packets = sender.split(input, 7);
        QVERIFY(packets.has_value());
        QCOMPARE(packets->size(), qsizetype(3));
        QCOMPARE(sender.nextSequence(), quint32(2));
        for (auto it = packets->crbegin(); it != packets->crend(); ++it) {
            auto wire = encode(*it);
            QVERIFY(wire.size() <= 1350);
            auto packet = decode(wire);
            QVERIFY(packet.has_value());
            QVERIFY(receiver.insert(*packet, 7) == Reassembly::Result::Accepted);
        }
        QCOMPARE(receiver.takeContiguous(), input);
        QVERIFY(!sender.split(input, 7, 20));
        QCOMPARE(sender.nextSequence(), quint32(2));
    }

    void reassemblyAndHeartbeat()
    {
        using namespace rl::bcudp;
        Reassembly buffer(0xffffffffu);
        Datagram p;
        p.kind = Kind::Data;
        p.connection = 7;
        p.sequence = 0;
        p.payload = "B";
        QVERIFY(buffer.insert(p, 7) == Reassembly::Result::Accepted);
        QVERIFY(buffer.takeContiguous().isEmpty());
        QVERIFY(buffer.insert(p, 7) == Reassembly::Result::Duplicate);
        p.sequence = 0xffffffffu;
        p.payload = "A";
        QVERIFY(buffer.insert(p, 7) == Reassembly::Result::Accepted);
        QCOMPARE(buffer.takeContiguous(), QByteArray("AB"));
        QCOMPARE(buffer.nextSequence(), quint32(1));
        QCOMPARE(buffer.bufferedBytes(), qsizetype(0));
        p.sequence = 1 + Reassembly::windowSize;
        QVERIFY(buffer.insert(p, 7) == Reassembly::Result::OutsideWindow);
        QVERIFY(buffer.insert(p, 8) == Reassembly::Result::Invalid);
        auto hb = decodeDiscovery(heartbeatPacket(42, -7, 1));
        QVERIFY(hb.has_value());
        QVERIFY(hb->contains("<C2D_HB><cid>42</cid><did>-7</did></C2D_HB>"));
    }

    void negotiationMessages()
    {
        using namespace rl::bcudp;
        PeerConfirmation p;
        p.sid = 123;
        p.cid = 42;
        p.route = QStringLiteral("relay");
        auto request = decodeDiscovery(negotiationMessage(QStringLiteral("C2D_T"), p, 1));
        QVERIFY(request.has_value());
        QVERIFY(request->contains("<mtu>1350</mtu>"));
        const auto reply = encodeDiscovery(2, QByteArray(
            "<P2P><D2C_CFM><sid>123</sid><cid>42</cid><did>-7</did>"
            "<conn>relay</conn><rsp>0</rsp><nc>12345</nc></D2C_CFM></P2P>"));
        auto peer = parsePeerConfirmation(reply, 123, 42, QStringLiteral("relay"));
        QVERIFY(peer.has_value());
        QCOMPARE(peer->did, qint32(-7));
        QCOMPARE(peer->nonce, QStringLiteral("12345"));
        QVERIFY(!parsePeerConfirmation(reply, 124, 42, QStringLiteral("relay")));
        QVERIFY(!parsePeerConfirmation(reply, 123, 42, QStringLiteral("map")));
        P2pNegotiationClient client;
        bool called = false;
        client.start(nullptr, Endpoint{}, Registration{}, 42, [&](auto result) {
            called = true;
            QVERIFY(!result.has_value());
        });
        QVERIFY(called);
    }

    void registrationMessages()
    {
        using namespace rl::bcudp;
        Endpoint client{QHostAddress(QStringLiteral("192.0.2.1")), 12345};
        Endpoint relay{QHostAddress(QStringLiteral("192.0.2.2")), 9999};
        auto xml = decodeDiscovery(registrationRequest(QStringLiteral("TEST"), client, relay, 42, 7));
        QVERIFY(xml.has_value());
        QVERIFY(xml->contains("<cid>42</cid>"));
        QVERIFY(xml->contains("<port>12345</port>"));
        auto packet = encodeDiscovery(8, QByteArray(
            "<P2P><R2C_C_R><sid>123</sid><rsp>0</rsp>"
            "<dmap><ip>192.0.2.3</ip><port>4567</port></dmap>"
            "</R2C_C_R></P2P>"));
        auto registration = parseRegistration(packet);
        QVERIFY(registration.has_value());
        QCOMPARE(registration->sid, quint32(123));
        QCOMPARE(registration->mapped.port, quint16(4567));
        QVERIFY(!registration->local.valid());
        QVERIFY(!parseRegistration(encodeDiscovery(8, QByteArray(
            "<P2P><R2C_C_R><sid>123</sid><rsp>1</rsp></R2C_C_R></P2P>"))));
    }

    void uidLookupMessages()
    {
        using namespace rl::bcudp;
        const auto request = decodeDiscovery(uidLookupRequest(QStringLiteral("TEST&UID"), 42));
        QVERIFY(request.has_value());
        QVERIFY(request->contains("TEST&amp;UID"));
        const auto reply = encodeDiscovery(7, QByteArray(
            "<P2P><M2C_Q_R><reg><ip>192.0.2.1</ip><port>9999</port></reg>"
            "<relay><ip>192.0.2.2</ip><port>1234</port></relay></M2C_Q_R></P2P>"));
        const auto route = parseUidReply(reply);
        QVERIFY(route.has_value());
        QCOMPARE(route->registration.port, quint16(9999));
        QCOMPARE(route->relay.address.toString(), QStringLiteral("192.0.2.2"));
        QVERIFY(!parseUidReply(encodeDiscovery(7, QByteArray("<P2P><M2C_Q_R/></P2P>"))));
        UidLookupClient client;
        bool called = false;
        client.start(QString(), [&](auto result) {
            called = true;
            QVERIFY(!result.has_value());
        });
        QVERIFY(called);
    }

    void discoveryCrypto()
    {
        using namespace rl::bcudp;
        QCOMPARE(discoveryCrc(QByteArray()), quint32(0));
        QCOMPARE(discoveryCrc(QByteArray("123456789")), quint32(0x2dfd2d88));
        QCOMPARE(transformXml(QByteArray(4, char(0)), 1),
                 QByteArray::fromHex("4c3c2d1f"));
        const QByteArray xml("<P2P><test/></P2P>");
        for (quint32 tid : {0u, 42u, 0xffffffffu}) {
            auto wire = encodeDiscovery(tid, xml);
            auto plain = decodeDiscovery(wire);
            QVERIFY(plain.has_value());
            QCOMPARE(*plain, xml);
            wire[wire.size() - 1] = char(wire.at(wire.size() - 1) ^ 1);
            QVERIFY(!decodeDiscovery(wire));
        }
    }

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
