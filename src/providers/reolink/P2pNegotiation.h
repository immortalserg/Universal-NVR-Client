#pragma once
#include "P2pRegistration.h"

namespace rl::bcudp {
struct PeerConfirmation {
    quint32 sid = 0;
    qint32 cid = 0;
    qint32 did = 0;
    QString route;
    QString nonce;
};

inline QByteArray negotiationMessage(const QString &tag, const PeerConfirmation &peer,
                                     quint32 tid)
{
    if (peer.route != QStringLiteral("local") && peer.route != QStringLiteral("map") &&
        peer.route != QStringLiteral("relay")) return {};
    if (tag != QStringLiteral("C2D_T") && tag != QStringLiteral("C2R_CFM")) return {};
    QByteArray xml;
    QXmlStreamWriter w(&xml);
    w.writeStartElement(QStringLiteral("P2P"));
    w.writeStartElement(tag);
    w.writeTextElement(QStringLiteral("sid"), QString::number(peer.sid));
    w.writeTextElement(QStringLiteral("conn"), peer.route);
    if (tag == QStringLiteral("C2R_CFM"))
        w.writeTextElement(QStringLiteral("rsp"), QStringLiteral("0"));
    w.writeTextElement(QStringLiteral("cid"), QString::number(peer.cid));
    if (tag == QStringLiteral("C2D_T")) {
        w.writeTextElement(QStringLiteral("mtu"), QStringLiteral("1350"));
        w.writeEmptyElement(QStringLiteral("pl"));
        w.writeTextElement(QStringLiteral("lver"), QStringLiteral("3"));
    } else {
        w.writeTextElement(QStringLiteral("did"), QString::number(peer.did));
    }
    w.writeEndElement();
    w.writeEndElement();
    return encodeDiscovery(tid, xml);
}

inline std::optional<PeerConfirmation> parsePeerConfirmation(const QByteArray &wire,
    quint32 sid, qint32 cid, const QString &route)
{
    const auto xml = decodeDiscovery(wire);
    if (!xml || xml->size() > 8192 || xml->contains("<!DOCTYPE")) return std::nullopt;
    QXmlStreamReader r(*xml);
    if (!r.readNextStartElement() || r.name() != QStringLiteral("P2P") ||
        !r.readNextStartElement() || r.name() != QStringLiteral("D2C_CFM"))
        return std::nullopt;
    PeerConfirmation p;
    bool sidOk = false, cidOk = false, didOk = false, rspOk = false;
    while (r.readNextStartElement()) {
        const auto name = r.name().toString();
        if (name == QStringLiteral("sid")) p.sid = r.readElementText().toUInt(&sidOk);
        else if (name == QStringLiteral("cid")) p.cid = r.readElementText().toInt(&cidOk);
        else if (name == QStringLiteral("did")) p.did = r.readElementText().toInt(&didOk);
        else if (name == QStringLiteral("conn")) p.route = r.readElementText();
        else if (name == QStringLiteral("nc")) p.nonce = r.readElementText();
        else if (name == QStringLiteral("rsp")) {
            bool ok = false;
            const auto code = r.readElementText().toInt(&ok);
            rspOk = ok && code == 0;
        } else r.skipCurrentElement();
    }
    while (!r.atEnd()) r.readNext();
    if (r.hasError() || !sidOk || !cidOk || !didOk || !rspOk ||
        p.sid != sid || p.cid != cid || p.route != route) return std::nullopt;
    return p;
}
} // namespace rl::bcudp
