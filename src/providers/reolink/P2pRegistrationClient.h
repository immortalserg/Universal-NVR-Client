#pragma once
#include "P2pRegistration.h"
#include <QUdpSocket>
#include <QTimer>
#include <QRandomGenerator>
#include <QPointer>
#include <QVariant>
#include <functional>
#include <utility>

namespace rl::bcudp {

// Single-use registration. On success socket() remains bound for negotiation.
// Keep this object alive until the session ends.
class P2pRegistrationClient final : public QObject {
public:
    using Completion = std::function<void(std::optional<Registration>)>;
    explicit P2pRegistrationClient(QObject *parent = nullptr)
        : QObject(parent), socket_(new QUdpSocket(this)), retry_(new QTimer(this))
    {
        retry_->setInterval(500);
    }

    QUdpSocket *socket() const { return socket_; }
    qint32 clientId() const { return cid_; }

    void start(QString uid, UidRoute route, Completion completion)
    {
        if (started_) return;
        started_ = true;
        uid_ = uid.trimmed();
        route_ = std::move(route);
        completion_ = std::move(completion);
        if (uid_.isEmpty() || uid_.size() > 128 ||
            !route_.registration.valid() || !route_.relay.valid() ||
            !socket_->bind(QHostAddress(QHostAddress::AnyIPv4), quint16(0))) {
            finish(std::nullopt);
            return;
        }
        // A separate connected UDP socket determines the outgoing interface
        // without restricting the session socket to a single remote peer.
        QUdpSocket probe;
        probe.connectToHost(route_.registration.address.toString(),
                            route_.registration.port, QIODevice::ReadWrite,
                            QAbstractSocket::IPv4Protocol);
        if (probe.state() != QAbstractSocket::ConnectedState &&
            !probe.waitForConnected(1000)) {
            finish(std::nullopt);
            return;
        }
        local_ = {probe.localAddress(), socket_->localPort()};
        if (!local_.valid() || local_.address == QHostAddress(QHostAddress::AnyIPv4)) {
            finish(std::nullopt);
            return;
        }
        cid_ = qint32(QRandomGenerator::global()->bounded(1u, 0x7fffffffu));
        socket_->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption,
                                 QVariant(4 * 1024 * 1024));
        connect(retry_, &QTimer::timeout, this, [this] { send(); });
        reader_ = connect(socket_, &QUdpSocket::readyRead, this, [this] {
            while (!finished_ && socket_->hasPendingDatagrams()) {
                QHostAddress sender;
                quint16 port = 0;
                QByteArray bytes(65507, char(0));
                const auto n = socket_->readDatagram(bytes.data(), bytes.size(), &sender, &port);
                if (n < 0 || sender != route_.registration.address ||
                    port != route_.registration.port) continue;
                bytes.resize(n);
                if (auto result = parseRegistration(bytes)) {
                    finish(std::move(result));
                    return;
                }
            }
        });
        QTimer::singleShot(15000, this, [this] { finish(std::nullopt); });
        retry_->start();
        send();
    }

private:
    void send()
    {
        if (finished_) return;
        const auto tid = QRandomGenerator::global()->generate();
        const auto bytes = registrationRequest(uid_, local_, route_.relay, cid_, tid ? tid : 1);
        socket_->writeDatagram(bytes, route_.registration.address, route_.registration.port);
    }

    void finish(std::optional<Registration> result)
    {
        if (finished_) return;
        finished_ = true;
        retry_->stop();
        QObject::disconnect(reader_);
        if (!result) socket_->close();
        auto callback = std::move(completion_);
        if (callback) callback(std::move(result));
    }

    QUdpSocket *socket_;
    QTimer *retry_;
    QMetaObject::Connection reader_;
    QString uid_;
    UidRoute route_;
    Endpoint local_;
    qint32 cid_ = 0;
    Completion completion_;
    bool started_ = false;
    bool finished_ = false;
};

} // namespace rl::bcudp
