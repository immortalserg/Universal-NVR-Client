#pragma once
#include <QByteArray>
#include <QtEndian>
#include <optional>

namespace rl::bcudp {

enum class Kind : quint32 {
    Discovery = 0x2a87cf3a,
    Ack = 0x2a87cf20,
    Data = 0x2a87cf10
};

// Wire framing only. Discovery payload remains encrypted; checksum
// validation and session authentication belong to the negotiation layer.
struct Datagram {
    Kind kind = Kind::Data;
    quint32 connection = 0;
    quint32 group = 0;
    quint32 sequence = 0;
    quint32 rate = 0;
    quint32 transaction = 0;
    quint32 checksum = 0;
    QByteArray payload;
};

inline std::optional<Datagram> decode(const QByteArray &bytes)
{
    if (bytes.size() < 20 || bytes.size() > 65507)
        return std::nullopt;
    auto word = [&](int offset) {
        return qFromLittleEndian<quint32>(bytes.constData() + offset);
    };
    Datagram d;
    d.kind = static_cast<Kind>(word(0));
    int header = 20;
    quint32 length = 0;
    switch (d.kind) {
    case Kind::Discovery:
        length = word(4);
        d.transaction = word(12);
        d.checksum = word(16);
        break;
    case Kind::Data:
        d.connection = word(4);
        d.sequence = word(12);
        length = word(16);
        break;
    case Kind::Ack:
        header = 28;
        if (bytes.size() < header)
            return std::nullopt;
        d.connection = word(4);
        d.group = word(12);
        d.sequence = word(16);
        d.rate = word(20);
        length = word(24);
        break;
    default:
        return std::nullopt;
    }
    if (length != quint32(bytes.size() - header))
        return std::nullopt;
    d.payload = bytes.mid(header);
    return d;
}

inline QByteArray encode(const Datagram &d)
{
    if (d.kind != Kind::Discovery && d.kind != Kind::Ack && d.kind != Kind::Data)
        return {};
    const int header = d.kind == Kind::Ack ? 28 : 20;
    if (d.payload.size() > 65507 - header)
        return {};
    QByteArray bytes(header, '\0');
    auto put = [&](int offset, quint32 value) {
        qToLittleEndian(value, bytes.data() + offset);
    };
    put(0, quint32(d.kind));
    if (d.kind == Kind::Discovery) {
        put(4, quint32(d.payload.size()));
        put(8, 1);
        put(12, d.transaction);
        put(16, d.checksum);
    } else {
        put(4, d.connection);
        if (d.kind == Kind::Ack) {
            put(12, d.group);
            put(16, d.sequence);
            put(20, d.rate);
            put(24, quint32(d.payload.size()));
        } else {
            put(12, d.sequence);
            put(16, quint32(d.payload.size()));
        }
    }
    bytes.append(d.payload);
    return bytes;
}

} // namespace rl::bcudp
