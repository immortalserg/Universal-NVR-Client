#pragma once
#include "BcUdpCrypto.h"
#include <QHostAddress>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QStringList>

namespace rl::bcudp {

struct Endpoint {
    QHostAddress address;
    quint16 port = 0;
    bool valid() const { return !address.isNull() && port != 0; }
};
struct UidRoute {
    Endpoint registration;
    Endpoint relay;
    QString debug;
};

inline QStringList lookupHosts()
{
    QStringList hosts;
    for (int i = 1; i <= 16; ++i)
        if (i != 4 && i != 5)
            hosts.append(QStringLiteral("p2p%1.reolink.com").arg(i));
    return hosts;
}
inline constexpr quint16 lookupPort = 9999;

inline QByteArray uidLookupRequest(const QString &uid, quint32 tid)
{
    if (uid.trimmed().isEmpty() || uid.size() > 128)
        return {};
    QByteArray xml;
    QXmlStreamWriter w(&xml);
    w.writeStartElement(QStringLiteral("P2P"));
    w.writeStartElement(QStringLiteral("C2M_Q"));
    w.writeTextElement(QStringLiteral("uid"), uid.trimmed());
    w.writeTextElement(QStringLiteral("ver"), QStringLiteral("3"));
    w.writeTextElement(QStringLiteral("p"), QStringLiteral("WIN"));
    w.writeEndElement();
    w.writeEndElement();
    return encodeDiscovery(tid, xml);
}

inline std::optional<UidRoute> parseUidReply(const QByteArray &wire)
{
    const auto xml = decodeDiscovery(wire);
    if (!xml || xml->size() > 8192 || xml->contains("<!DOCTYPE"))
        return std::nullopt;
    QXmlStreamReader r(*xml);
    if (!r.readNextStartElement() || r.name() != QStringLiteral("P2P") ||
        !r.readNextStartElement() || r.name() != QStringLiteral("M2C_Q_R"))
        return std::nullopt;
    UidRoute route;
    while (r.readNextStartElement()) {
        const auto name = r.name().toString();
        if (name == QStringLiteral("debug")) {
            route.debug = r.readElementText();
        } else if (name == QStringLiteral("reg") || name == QStringLiteral("relay")) {
            Endpoint endpoint;
            while (r.readNextStartElement()) {
                if (r.name() == QStringLiteral("ip")) {
                    endpoint.address.setAddress(r.readElementText().trimmed());
                } else if (r.name() == QStringLiteral("port")) {
                    bool ok = false;
                    const auto port = r.readElementText().toUShort(&ok);
                    endpoint.port = ok ? port : 0;
                } else {
                    r.skipCurrentElement();
                }
            }
            if (name == QStringLiteral("reg"))
                route.registration = endpoint;
            else
                route.relay = endpoint;
        } else {
            r.skipCurrentElement();
        }
    }
    while (!r.atEnd())
        r.readNext();
    if (r.hasError() || !route.registration.valid() || !route.relay.valid())
        return std::nullopt;
    return route;
}

} // namespace rl::bcudp
