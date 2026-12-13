#pragma once
#include "BcUdpCodec.h"
#include <QHash>
#include <utility>

namespace rl::bcudp {
class Reassembly {
public:
    explicit Reassembly(quint32 firstSequence = 0) : next_(firstSequence) {}
    enum class Result { Accepted, Duplicate, OutsideWindow, Invalid };

    Result insert(const Datagram &packet, quint32 connection)
    {
        if (packet.kind != Kind::Data || packet.connection != connection ||
            packet.payload.size() > 65507)
            return Result::Invalid;
        const quint32 distance = packet.sequence - next_;
        if (distance >= 0x80000000u || pending_.contains(packet.sequence))
            return Result::Duplicate;
        if (distance >= windowSize || buffered_ + packet.payload.size() > maxBytes)
            return Result::OutsideWindow;
        pending_.insert(packet.sequence, packet.payload);
        buffered_ += packet.payload.size();
        return Result::Accepted;
    }

    QByteArray takeContiguous()
    {
        QByteArray result;
        while (pending_.contains(next_)) {
            auto payload = pending_.take(next_++);
            buffered_ -= payload.size();
            result.append(payload);
        }
        return result;
    }

    quint32 nextSequence() const { return next_; }
    qsizetype bufferedBytes() const { return buffered_; }
    bool contains(quint32 sequence) const { return pending_.contains(sequence); }
    static constexpr quint32 windowSize = 4096;
    static constexpr qsizetype maxBytes = 8 * 1024 * 1024;

private:
    quint32 next_;
    qsizetype buffered_ = 0;
    QHash<quint32, QByteArray> pending_;
};
} // namespace rl::bcudp
