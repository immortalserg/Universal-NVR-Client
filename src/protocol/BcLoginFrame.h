#pragma once
#include "BcCrypto.h"
#include <QtEndian>

namespace rl::bc {
inline QByteArray loginFrame(const QString &username, const QString &password, const QString &nonce)
{
    const QByteArray user = modernHash(username, nonce);
    const QByteArray pass = modernHash(password, nonce);
    const QByteArray xml = "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<body>\n<LoginUser version=\"1.1\">\n"
        "<userName>" + user + "</userName>\n<password>" + pass +
        "</password>\n<userVer>1</userVer>\n</LoginUser>\n"
        "<LoginNet version=\"1.1\"><type>LAN</type><udpPort>0</udpPort></LoginNet>\n</body>\n";
    const auto body = xorCrypt(xml, 0);
    QByteArray wire(24, char(0));
    qToLittleEndian<quint32>(0x0abcdef0, wire.data());
    qToLittleEndian<quint32>(1, wire.data() + 4);
    qToLittleEndian<quint32>(quint32(body.size()), wire.data() + 8);
    qToLittleEndian<quint16>(1, wire.data() + 14);
    qToLittleEndian<quint16>(0x6414, wire.data() + 18);
    wire.append(body);
    return wire;
}
} // namespace rl::bc
