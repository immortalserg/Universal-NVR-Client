#pragma once
#include "BcCrypto.h"
#include <QtEndian>

namespace rl::bc {
inline QByteArray previewFrame(int channel, bool mainStream, Cipher cipher,
                               const QByteArray &key, quint16 number = 20)
{
    if (channel < 0 || channel > 255) return {};
    const QByteArray xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<body><Preview version=\"1.1\">\n"
        "<channelId>" + QByteArray::number(channel) + "</channelId>\n<handle>" +
        QByteArray::number(mainStream ? 0 : 256) + "</handle>\n<streamType>" +
        QByteArray(mainStream ? "mainStream" : "subStream") + "</streamType>\n</Preview></body>\n";
    const auto body = seal(cipher, xml, key, quint8(channel));
    QByteArray wire(24, char(0));
    qToLittleEndian<quint32>(0x0abcdef0, wire.data());
    qToLittleEndian<quint32>(3, wire.data()+4);
    qToLittleEndian<quint32>(quint32(body.size()), wire.data()+8);
    wire[12] = char(channel);
    wire[13] = char(mainStream ? 0 : 1);
    qToLittleEndian<quint16>(number, wire.data()+14);
    qToLittleEndian<quint16>(0x6414, wire.data()+18);
    wire.append(body);
    return wire;
}
}
