#pragma once
#include "P2pNegotiation.h"
#include <QUdpSocket>
#include <QPointer>
#include <QTimer>
#include <QRandomGenerator>
#include <functional>
#include <utility>
#include <vector>

namespace rl::bcudp {
struct NegotiatedPeer {
    Endpoint endpoint;
    PeerConfirmation confirmation;
};

class P2pNegotiationClient final : public QObject {
public:
    using Completion = std::function<void(std::optional<NegotiatedPeer>)>;
    explicit P2pNegotiationClient(QObject *parent = nullptr) : QObject(parent) {}
    void start(QUdpSocket *socket, const Endpoint &server, const Registration &reg,
               qint32 cid, Completion completion)
    {
        if (started_) return;
        started_ = true;
        socket_ = socket;
        server_ = server;
        sid_ = reg.sid;
        cid_ = cid;
        completion_ = std::move(completion);
        if (!socket_ || !server.valid() || socket_->state() != QAbstractSocket::BoundState) {
            finish(std::nullopt);
            return;
        }
        auto add = [&](const Endpoint &ep, const QString &mode) {
            if (ep.valid()) candidates_.push_back({ep, mode});
        };
        add(reg.local, QStringLiteral("local"));
        add(reg.mapped, QStringLiteral("map"));
        add(reg.relay, QStringLiteral("relay"));
        if (candidates_.empty()) { finish(std::nullopt); return; }
        reader_ = connect(socket, &QUdpSocket::readyRead, this, [this] { receive(); });
        connect(socket, &QObject::destroyed, this, [this] { finish(std::nullopt); });
        retry_ = new QTimer(this);
        connect(retry_, &QTimer::timeout, this, [this] { send(); });
        retry_->start(500);
        QTimer::singleShot(15000, this, [this] { finish(std::nullopt); });
        send();
    }
private:
    struct Candidate { Endpoint endpoint; QString mode; };
    static quint32 transaction() {
        const auto n = QRandomGenerator::global()->generate();
        return n ? n : 1;
    }
    void send()
    {
        if (finished_ || !socket_) return;
        for (const auto &candidate : candidates_) {
            PeerConfirmation p;
            p.sid = sid_;
            p.cid = cid_;
            p.route = candidate.mode;
            socket_->writeDatagram(negotiationMessage(QStringLiteral("C2D_T"), p, transaction()),
                                   candidate.endpoint.address, candidate.endpoint.port);
        }
    }
    void receive()
    {
        while (!finished_ && socket_ && socket_->hasPendingDatagrams()) {
            QHostAddress sender;
            quint16 port = 0;
            QByteArray bytes(65507, char(0));
            const auto n = socket_->readDatagram(bytes.data(), bytes.size(), &sender, &port);
            if (n < 0) continue;
            bytes.resize(n);
            for (const auto &candidate : candidates_) {
                if (sender != candidate.endpoint.address || port != candidate.endpoint.port) continue;
                auto p = parsePeerConfirmation(bytes, sid_, cid_, candidate.mode);
                if (!p) continue;
                const auto confirmation = negotiationMessage(QStringLiteral("C2R_CFM"), *p, transaction());
                if (socket_->writeDatagram(confirmation, server_.address, server_.port) != confirmation.size())
                    continue;
                finish(NegotiatedPeer{candidate.endpoint, *p});
                return;
            }
        }
    }
    void finish(std::optional<NegotiatedPeer> result)
    {
        if (finished_) return;
        finished_ = true;
        if (retry_) retry_->stop();
        QObject::disconnect(reader_);
        auto callback = std::move(completion_);
        if (callback) callback(std::move(result));
    }
    QPointer<QUdpSocket> socket_;
    Endpoint server_;
    quint32 sid_ = 0;
    qint32 cid_ = 0;
    std::vector<Candidate> candidates_;
    QTimer *retry_ = nullptr;
    QMetaObject::Connection reader_;
    Completion completion_;
    bool started_ = false;
    bool finished_ = false;
};
} // namespace rl::bcudp
