#pragma once
#include "UidResolver.h"
#include <QHostInfo>
#include <QUdpSocket>
#include <QTimer>
#include <QRandomGenerator>
#include <functional>
#include <utility>

namespace rl::bcudp {

// Single-use asynchronous lookup. Construct on a thread with an event loop.
// Destroying the object cancels pending callbacks.
class UidLookupClient final : public QObject {
public:
    using Completion = std::function<void(std::optional<UidRoute>)>;
    explicit UidLookupClient(QObject *parent = nullptr) : QObject(parent) {}

    void start(QString uid, Completion completion)
    {
        if (started_) return;
        started_ = true;
        uid_ = uid.trimmed();
        completion_ = std::move(completion);
        if (uid_.isEmpty() || uid_.size() > 128) {
            finish(std::nullopt);
            return;
        }
        QTimer::singleShot(15000, this, [this] { finish(std::nullopt); });
        for (const auto &host : lookupHosts()) {
            QHostInfo::lookupHost(host, this, [this](const QHostInfo &info) {
                if (finished_) return;
                for (const auto &address : info.addresses()) {
                    if (address.protocol() == QAbstractSocket::IPv4Protocol)
                        query(address);
                }
            });
        }
    }

private:
    void query(const QHostAddress &address)
    {
        auto *socket = new QUdpSocket(this);
        if (!socket->bind(QHostAddress(QHostAddress::AnyIPv4), quint16(0))) {
            socket->deleteLater();
            return;
        }
        auto *timer = new QTimer(socket);
        timer->setInterval(500);
        auto send = [this, socket, address] {
            if (finished_) return;
            quint32 tid = QRandomGenerator::global()->generate();
            socket->writeDatagram(uidLookupRequest(uid_, tid ? tid : 1),
                                  address, lookupPort);
        };
        connect(timer, &QTimer::timeout, this, send);
        connect(socket, &QUdpSocket::readyRead, this, [this, socket, address] {
            while (!finished_ && socket->hasPendingDatagrams()) {
                QHostAddress sender;
                quint16 port = 0;
                QByteArray bytes(65507, char(0));
                const auto n = socket->readDatagram(bytes.data(), bytes.size(), &sender, &port);
                if (n < 0 || sender != address || port != lookupPort) continue;
                bytes.resize(n);
                if (auto route = parseUidReply(bytes)) {
                    finish(std::move(route));
                    return;
                }
            }
        });
        timer->start();
        send();
    }

    void finish(std::optional<UidRoute> route)
    {
        if (finished_) return;
        finished_ = true;
        for (auto *socket : findChildren<QUdpSocket *>()) {
            socket->close();
            socket->deleteLater();
        }
        auto callback = std::move(completion_);
        if (callback) callback(std::move(route));
    }

    QString uid_;
    Completion completion_;
    bool started_ = false;
    bool finished_ = false;
};

} // namespace rl::bcudp
