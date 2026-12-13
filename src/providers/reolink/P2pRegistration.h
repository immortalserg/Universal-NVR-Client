#pragma once
#include "UidResolver.h"

namespace rl::bcudp {

struct Registration {
    quint32 sid = 0;
    Endpoint local;
    Endpoint mapped;
    Endpoint relay;
};

inline QByteArray registrationRequest(const QString &uid, const Endpoint &client,
                                      const Endpoint &relay, qint32 cid, quint32 tid)
{
    if (uid.trimmed().isEmpty() || uid.size() > 128 ||
        !client.valid() || !relay.valid())
        return {};
    QByteArray xml;
    QXmlStreamWriter w(&xml);
    auto field = [&](const QString &name, const QString &value) {
        w.writeTextElement(name, value);
    };
    auto endpoint = [&](const QString &name, const Endpoint &ep) {
        w.writeStartElement(name);
        field(QStringLiteral("ip"), ep.address.toString());
        field(QStringLiteral("port"), QString::number(ep.port));
        w.writeEndElement();
    };
    w.writeStartElement(QStringLiteral("P2P"));
    w.writeStartElement(QStringLiteral("C2R_C"));
    field(QStringLiteral("uid"), uid.trimmed());
    endpoint(QStringLiteral("cli"), client);
    endpoint(QStringLiteral("relay"), relay);
    field(QStringLiteral("cid"), QString::number(cid));
    field(QStringLiteral("debug"), QStringLiteral("false"));
    field(QStringLiteral("family"), QStringLiteral("4"));
    field(QStringLiteral("p"), QStringLiteral("WIN"));
    field(QStringLiteral("r"), QStringLiteral("3"));
    w.writeEndElement();
    w.writeEndElement();
    return encodeDiscovery(tid, xml);
}

inline std::optional<Registration> parseRegistration(const QByteArray &wire)
{
    const auto xml = decodeDiscovery(wire);
    if (!xml || xml->size() > 8192 || xml->contains("<!DOCTYPE"))
        return std::nullopt;
    QXmlStreamReader r(*xml);
    if (!r.readNextStartElement() || r.name() != QStringLiteral("P2P") ||
        !r.readNextStartElement() || r.name() != QStringLiteral("R2C_C_R"))
        return std::nullopt;
    Registration result;
    bool sidOk = false, responseOk = false;
    while (r.readNextStartElement()) {
        const auto name = r.name().toString();
        if (name == QStringLiteral("sid")) {
            result.sid = r.readElementText().toUInt(&sidOk);
        } else if (name == QStringLiteral("rsp")) {
            bool ok = false;
            const int response = r.readElementText().toInt(&ok);
            responseOk = ok && response == 0;
        } else if (name == QStringLiteral("dev") || name == QStringLiteral("dmap") ||
                   name == QStringLiteral("relay")) {
            Endpoint ep;
            while (r.readNextStartElement()) {
                if (r.name() == QStringLiteral("ip"))
                    ep.address.setAddress(r.readElementText().trimmed());
                else if (r.name() == QStringLiteral("port")) {
                    bool ok = false;
                    const auto port = r.readElementText().toUShort(&ok);
                    ep.port = ok ? port : 0;
                } else r.skipCurrentElement();
            }
            if (name == QStringLiteral("dev")) result.local = ep;
            else if (name == QStringLiteral("dmap")) result.mapped = ep;
            else result.relay = ep;
        } else r.skipCurrentElement();
    }
    while (!r.atEnd()) r.readNext();
    if (r.hasError() || !sidOk || !responseOk ||
        (!result.local.valid() && !result.mapped.valid() && !result.relay.valid()))
        return std::nullopt;
    return result;
}

} // namespace rl::bcudp
