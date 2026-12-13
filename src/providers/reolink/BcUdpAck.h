#pragma once
#include "BcUdpReassembly.h"

namespace rl::bcudp {
inline constexpr int ackIntervalMs = 31;

inline Datagram makeAck(const Reassembly &receiver, quint32 remoteConnection,
                        quint32 bytesPerSecond)
{
    Datagram ack;
    ack.kind = Kind::Ack;
    ack.connection = remoteConnection;
    ack.rate = bytesPerSecond;
    const auto next = receiver.nextSequence();
    ack.sequence = next - 1u;
    if (next == 0) {
        ack.group = 0xffffffffu;
        return ack;
    }
    ack.group = 0;
    for (quint32 offset = 0; offset < Reassembly::windowSize; ++offset) {
        if (receiver.contains(next + offset)) {
            ack.payload.resize(offset + 1, char(0));
            ack.payload[offset] = char(1);
        }
    }
    return ack;
}

// Sequence rollover is deliberately not supported by this ACK interpretation:
// the protocol reserves UINT32_MAX as its initial acknowledgement sentinel.
inline bool acknowledges(const Datagram &ack, quint32 sequence,
                         quint32 localConnection, quint32 nextSent)
{
    if (ack.kind != Kind::Ack || ack.connection != localConnection ||
        ack.group != 0 || ack.sequence == 0xffffffffu ||
        ack.sequence >= nextSent || sequence >= nextSent ||
        ack.payload.size() > Reassembly::windowSize)
        return false;
    if (sequence <= ack.sequence) return true;
    const quint32 offset = sequence - ack.sequence - 1u;
    return offset < quint32(ack.payload.size()) && ack.payload.at(offset) == char(1);
}
} // namespace rl::bcudp
