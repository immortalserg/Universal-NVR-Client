#pragma once
#include "BcUdpAck.h"
#include <QMap>
#include <QList>

namespace rl::bcudp {
class Retransmission {
public:
    static constexpr qsizetype maxPackets = 4096;
    static constexpr qsizetype maxBytes = 8 * 1024 * 1024;
    static constexpr qint64 retryMs = 100;
    static constexpr qint64 deadlineMs = 15000;

    bool track(const Datagram &packet, qint64 nowMs)
    {
        if (packet.kind != Kind::Data || packet.sequence == 0xffffffffu ||
            pending_.contains(packet.sequence) || pending_.size() >= maxPackets ||
            packet.payload.size() > maxBytes - bytes_)
            return false;
        pending_.insert(packet.sequence, Entry{packet, nowMs, nowMs});
        bytes_ += packet.payload.size();
        return true;
    }

    void acknowledge(const Datagram &ack, quint32 localConnection, quint32 nextSent)
    {
        for (auto it = pending_.begin(); it != pending_.end();) {
            if (acknowledges(ack, it.key(), localConnection, nextSent)) {
                bytes_ -= it.value().packet.payload.size();
                it = pending_.erase(it);
            } else ++it;
        }
    }

    QList<Datagram> due(qint64 nowMs, qsizetype limit = 64)
    {
        QList<Datagram> packets;
        for (auto it = pending_.begin(); it != pending_.end() && packets.size() < limit; ++it) {
            auto &entry = it.value();
            if (nowMs - entry.first >= deadlineMs) continue;
            if (nowMs - entry.last < retryMs) continue;
            packets.append(entry.packet);
            entry.last = nowMs;
        }
        return packets;
    }

    bool expired(qint64 nowMs) const
    {
        for (const auto &entry : pending_)
            if (nowMs - entry.first >= deadlineMs) return true;
        return false;
    }

    qsizetype size() const { return pending_.size(); }
    qsizetype bytes() const { return bytes_; }
private:
    struct Entry { Datagram packet; qint64 first; qint64 last; };
    QMap<quint32, Entry> pending_;
    qsizetype bytes_ = 0;
};
} // namespace rl::bcudp
