#pragma once
#include "BcUdpCodec.h"
#include <array>

namespace rl::bcudp {

// Protocol constants for the discovery wire transform; not authentication.
inline QByteArray transformXml(QByteArray xml, quint32 transaction)
{
    constexpr std::array<quint32, 8> words{
        0x1f2d3c4b, 0x5a6c7f8d, 0x38172e4b, 0x8271635a,
        0x863f1a2b, 0xa5c6f7d8, 0x8371e1b4, 0x17f2d3a5
    };
    for (qsizetype i = 0; i < xml.size(); ++i) {
        const quint32 word = words[(i / 4) % 8] + transaction;
        xml[i] = char(quint8(xml.at(i)) ^ quint8(word >> (8 * (i % 4))));
    }
    return xml;
}

inline quint32 discoveryCrc(const QByteArray &payload)
{
    quint32 remainder = 0;
    for (unsigned char byte : payload) {
        remainder ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            remainder = (remainder >> 1) ^
                ((remainder & 1u) ? 0xedb88320u : 0u);
    }
    return remainder;
}

inline QByteArray encodeDiscovery(quint32 transaction, const QByteArray &xml)
{
    Datagram packet;
    packet.kind = Kind::Discovery;
    packet.transaction = transaction;
    packet.payload = transformXml(xml, transaction);
    packet.checksum = discoveryCrc(packet.payload);
    return encode(packet);
}

inline std::optional<QByteArray> decodeDiscovery(const QByteArray &wire)
{
    const auto packet = decode(wire);
    if (!packet || packet->kind != Kind::Discovery ||
        packet->checksum != discoveryCrc(packet->payload))
        return std::nullopt;
    return transformXml(packet->payload, packet->transaction);
}

} // namespace rl::bcudp
