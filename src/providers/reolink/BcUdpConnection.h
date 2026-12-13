#pragma once
#include "BcUdpFragmentation.h"
#include "BcUdpRetransmission.h"
#include "P2pHeartbeat.h"
#include <QElapsedTimer>
#include <functional>

namespace rl::bcudp {
class BcUdpConnection final : public QObject {
public:
    using Receiver = std::function<void(QByteArray)>;
    using Failure = std::function<void(QString)>;
    explicit BcUdpConnection(QObject *parent = nullptr)
        : QObject(parent), heartbeat_(this)
    {
        connect(&tick_, &QTimer::timeout, this, [this] { service(); });
    }
    bool start(QUdpSocket *socket, const NegotiatedPeer &peer,
               Receiver receive, Failure failure)
    {
        if (started_ || !socket || socket->state() != QAbstractSocket::BoundState ||
            !peer.endpoint.valid() || !receive) return false;
        started_ = true;
        socket_ = socket;
        peer_ = peer;
        receive_ = std::move(receive);
        failure_ = std::move(failure);
        clock_.start();
        reader_ = connect(socket, &QUdpSocket::readyRead, this, [this] { drain(); });
        tick_.start(ackIntervalMs);
        heartbeat_.start(socket, peer);
        return true;
    }
    void stop()
    {
        tick_.stop();
        heartbeat_.stop();
        disconnect(reader_);
        socket_.clear();
    }
    bool send(const QByteArray &bytes)
    {
        if (!socket_) return false;
        auto candidate = sender_;
        auto packets = candidate.split(bytes, quint32(peer_.confirmation.did));
        if (!packets || candidate.nextSequence() < sender_.nextSequence() ||
            candidate.nextSequence() == 0xffffffffu ||
            packets->size() > Retransmission::maxPackets - pending_.size() ||
            bytes.size() > Retransmission::maxBytes - pending_.bytes()) return false;
        sender_ = candidate;
        for (const auto &packet : *packets) {
            if (!pending_.track(packet, clock_.elapsed()) || !write(packet)) {
                fail(QStringLiteral("BCUDP send failed"));
                return false;
            }
        }
        return true;
    }
private:
    bool write(const Datagram &packet)
    {
        if (!socket_) return false;
        const auto wire = encode(packet);
        return !wire.isEmpty() && socket_->writeDatagram(wire, peer_.endpoint.address,
                                                         peer_.endpoint.port) == wire.size();
    }
    void fail(const QString &reason)
    {
        stop();
        auto callback = failure_;
        if (callback) callback(reason);
    }
    void drain()
    {
        while (socket_ && socket_->hasPendingDatagrams()) {
            QHostAddress address;
            quint16 port = 0;
            QByteArray wire;
            wire.resize(socket_->pendingDatagramSize());
            if (socket_->readDatagram(wire.data(), wire.size(), &address, &port) < 0) break;
            if (address != peer_.endpoint.address || port != peer_.endpoint.port) continue;
            const auto packet = decode(wire);
            if (!packet || packet->connection != quint32(peer_.confirmation.cid)) continue;
            if (packet->kind == Kind::Ack) {
                pending_.acknowledge(*packet, quint32(peer_.confirmation.cid), sender_.nextSequence());
            } else if (packet->kind == Kind::Data) {
                receivedBytes_ += packet->payload.size();
                if (receiver_.insert(*packet, quint32(peer_.confirmation.cid)) == Reassembly::Result::Accepted) {
                    auto data = receiver_.takeContiguous();
                    if (!data.isEmpty()) {
                        auto callback = receive_;
                        QPointer<BcUdpConnection> guard(this);
                        callback(std::move(data));
                        if (!guard) return;
                    }
                }
            }
        }
    }
    void service()
    {
        if (!socket_ || socket_->state() != QAbstractSocket::BoundState) {
            fail(QStringLiteral("BCUDP socket closed")); return;
        }
        const auto now = clock_.elapsed();
        if (pending_.expired(now)) { fail(QStringLiteral("BCUDP ACK timeout")); return; }
        if (now - rateStart_ >= 1000) {
            rate_ = quint32(qMin<quint64>(receivedBytes_ * 1000 / quint64(now - rateStart_), 0xffffffffu));
            receivedBytes_ = 0;
            rateStart_ = now;
        }
        if (!write(makeAck(receiver_, quint32(peer_.confirmation.did), rate_))) {
            fail(QStringLiteral("BCUDP ACK send failed")); return;
        }
        for (const auto &packet : pending_.due(now)) {
            if (!write(packet)) { fail(QStringLiteral("BCUDP retry failed")); return; }
        }
    }
    bool started_ = false;
    QPointer<QUdpSocket> socket_;
    NegotiatedPeer peer_;
    Receiver receive_;
    Failure failure_;
    QMetaObject::Connection reader_;
    QTimer tick_;
    QElapsedTimer clock_;
    P2pHeartbeat heartbeat_;
    Fragmentation sender_;
    Reassembly receiver_;
    Retransmission pending_;
    quint64 receivedBytes_ = 0;
    qint64 rateStart_ = 0;
    quint32 rate_ = 0;
};
} // namespace rl::bcudp
