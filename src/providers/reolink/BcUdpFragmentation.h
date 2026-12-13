#pragma once
#include "BcUdpCodec.h"
#include <QList>

namespace rl::bcudp {
class Fragmentation {
public:
    explicit Fragmentation(quint32 firstSequence = 0) : next_(firstSequence) {}

    std::optional<QList<Datagram>> split(const QByteArray &bytes, quint32 connection,
                                         qsizetype maxDatagram = 1350)
    {
        constexpr qsizetype header = 20;
        if (maxDatagram <= header || maxDatagram > 65507 ||
            bytes.size() > 8 * 1024 * 1024)
            return std::nullopt;
        const qsizetype capacity = maxDatagram - header;
        const qsizetype count = bytes.size() / capacity + (bytes.size() % capacity != 0);
        if (count > 4096) return std::nullopt;
        QList<Datagram> packets;
        packets.reserve(count);
        for (qsizetype offset = 0; offset < bytes.size(); offset += capacity) {
            Datagram packet;
            packet.kind = Kind::Data;
            packet.connection = connection;
            packet.sequence = next_++;
            packet.payload = bytes.mid(offset, capacity);
            packets.append(std::move(packet));
        }
        return packets;
    }

    quint32 nextSequence() const { return next_; }
private:
    quint32 next_;
};
} // namespace rl::bcudp
