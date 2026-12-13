#pragma once
#include "protocol/BcCrypto.h"
#include "media/BcMediaParser.h"
#include <QtEndian>

namespace rl::bcudp {
class P2pMediaReader {
public:
    BcMediaParser parser;
    bool feed(const QByteArray &bytes, bc::Cipher cipher, const QByteArray &key,
              quint16 streamNumber = 20, quint32 streamCommand = 3)
    {
        constexpr qsizetype limit = 16 * 1024 * 1024;
        if (bytes.size() > limit - buffer_.size()) return false;
        buffer_.append(bytes);
        while (buffer_.size() >= 20) {
            const auto *p = buffer_.constData();
            const auto magic = qFromLittleEndian<quint32>(p);
            if (magic != 0x0abcdef0 && magic != 0x0fedcba0) return false;
            const auto id = qFromLittleEndian<quint32>(p+4);
            const auto size = qFromLittleEndian<quint32>(p+8);
            const auto channel = quint8(p[12]);
            const auto number = qFromLittleEndian<quint16>(p+14);
            const auto status = qFromLittleEndian<quint16>(p+16);
            const auto cls = qFromLittleEndian<quint16>(p+18);
            const int header = (cls == 0x6414 || cls == 0) ? 24 : 20;
            if (size > limit-header) return false;
            if (buffer_.size() < header+qsizetype(size)) return true;
            const auto offset = header == 24 ? qFromLittleEndian<quint32>(p+20) : 0;
            if (offset > size) return false;
            const auto body = buffer_.mid(header, size);
            buffer_.remove(0, header+qsizetype(size));
            if (id == streamCommand && status >= 300 && offset == 0) return false;
            if (number != streamNumber || id != streamCommand || body.isEmpty()) continue;
            if (!offset && bc::open(cipher, body.left(64), key, channel).startsWith("<?xml"))
                continue;
            auto payload = body.mid(offset);
            if (offset) {
                const auto ext = bc::open(cipher, body.left(offset), key, channel);
                const auto a = ext.indexOf("<encryptLen>");
                if (a >= 0) {
                    const auto z = ext.indexOf("</encryptLen>", a+12);
                    bool ok = false;
                    if (z < 0) return false;
                    const auto n = ext.mid(a+12,z-a-12).toInt(&ok);
                    if (!ok || n < 0 || n > payload.size()) return false;
                    if (n && cipher == bc::Cipher::Aes)
                        payload = bc::aesCfb(payload.left(n),key,true)+payload.mid(n);
                }
            }
            parser.append(payload);
        }
        return true;
    }
    void reset() { buffer_.clear(); parser.reset(); }
private:
    QByteArray buffer_;
};
}
