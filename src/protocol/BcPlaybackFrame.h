#pragma once
#include "BcCrypto.h"
#include <QDateTime>
#include <QtEndian>

namespace rl::bc {
inline QByteArray playbackFrame(int channel, bool mainStream, const QString &uid,
                                qint64 epoch, Cipher cipher, const QByteArray &key,
                                quint16 number = 20)
{
    if (channel < 0 || channel > 255 || epoch <= 0) return {};
    const auto start = QDateTime::fromSecsSinceEpoch(epoch);
    if (!start.isValid()) return {};
    const auto time = [](const QByteArray &tag, const QDateTime &dt) {
        const auto d = dt.date(); const auto t = dt.time();
        return "<"+tag+"><year>"+QByteArray::number(d.year())+"</year><month>"+
            QByteArray::number(d.month())+"</month><day>"+QByteArray::number(d.day())+
            "</day><hour>"+QByteArray::number(t.hour())+"</hour><minute>"+
            QByteArray::number(t.minute())+"</minute><second>"+QByteArray::number(t.second())+
            "</second></"+tag+">";
    };
    const QByteArray uidEl = uid.isEmpty() ? QByteArray() :
        "<uid>"+uid.toHtmlEscaped().toUtf8()+"</uid>";
    const QByteArray xml = "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<body><FileInfoList version=\"1.1\"><FileInfo>"
        "<logicChnBitmap>255</logicChnBitmap><channelId>"+QByteArray::number(channel)+
        "</channelId>"+uidEl+"<supportSub>"+QByteArray(mainStream?"0":"1")+
        "</supportSub><streamType>"+QByteArray(mainStream?"mainStream":"subStream")+
        "</streamType>"+time("startTime",start)+time("endTime",QDateTime(start.date(),QTime(23,59,59)))+
        "</FileInfo></FileInfoList></body>";
    const auto body = seal(cipher,xml,key,quint8(channel));
    QByteArray wire(24,char(0));
    qToLittleEndian<quint32>(0x0abcdef0,wire.data());
    qToLittleEndian<quint32>(143,wire.data()+4);
    qToLittleEndian<quint32>(quint32(body.size()),wire.data()+8);
    wire[12]=char(channel); wire[13]=char(mainStream?0:1);
    qToLittleEndian<quint16>(number,wire.data()+14);
    qToLittleEndian<quint16>(0x6414,wire.data()+18);
    wire.append(body);
    return wire;
}
}
