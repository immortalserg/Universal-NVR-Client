#pragma once
#include "P2pNegotiationClient.h"

namespace rl::bcudp {
inline QByteArray heartbeatPacket(qint32 cid, qint32 did, quint32 tid)
{
    QByteArray xml;
    QXmlStreamWriter w(&xml);
    w.writeStartElement(QStringLiteral("P2P"));
    w.writeStartElement(QStringLiteral("C2D_HB"));
    w.writeTextElement(QStringLiteral("cid"), QString::number(cid));
    w.writeTextElement(QStringLiteral("did"), QString::number(did));
    w.writeEndElement();
    w.writeEndElement();
    return encodeDiscovery(tid, xml);
}

class P2pHeartbeat final : public QObject {
public:
    explicit P2pHeartbeat(QObject *parent = nullptr) : QObject(parent)
    {
        timer_ = new QTimer(this);
        connect(timer_, &QTimer::timeout, this, [this] { send(); });
    }

    bool start(QUdpSocket *socket, const NegotiatedPeer &peer, int intervalMs = 1000)
    {
        stop();
        if (!socket || socket->state() != QAbstractSocket::BoundState ||
            !peer.endpoint.valid() || intervalMs <= 0 ||
            peer.confirmation.route == QStringLiteral("relay"))
            return false;
        socket_ = socket;
        peer_ = peer;
        timer_->start(intervalMs);
        send();
        return timer_->isActive();
    }

    void stop()
    {
        timer_->stop();
        socket_.clear();
    }

private:
    void send()
    {
        if (!socket_ || socket_->state() != QAbstractSocket::BoundState) {
            stop();
            return;
        }
        const auto tid = QRandomGenerator::global()->generate();
        const auto bytes = heartbeatPacket(peer_.confirmation.cid,
                                           peer_.confirmation.did, tid ? tid : 1);
        socket_->writeDatagram(bytes, peer_.endpoint.address, peer_.endpoint.port);
    }
    QPointer<QUdpSocket> socket_;
    NegotiatedPeer peer_;
    QTimer *timer_;
};
} // namespace rl::bcudp
