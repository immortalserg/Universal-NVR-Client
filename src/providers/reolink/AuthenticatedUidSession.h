#pragma once
#include "UidSession.h"
#include "P2pLoginClient.h"

namespace rl::bcudp {
class AuthenticatedUidSession final : public QObject {
public:
    using Ready = std::function<void(QByteArray)>;
    explicit AuthenticatedUidSession(QObject *parent = nullptr) : QObject(parent), session_(this)
    {
        timeout_.setSingleShot(true);
        connect(&timeout_, &QTimer::timeout, this, [this] {
            fail(QStringLiteral("Baichuan login timeout"));
        });
    }
    bool start(const QString &uid, QString username, QString password,
               Ready ready, BcUdpConnection::Receiver receive, BcUdpConnection::Failure failure)
    {
        if (started_ || closed_ || !ready || !receive) return false;
        started_ = true;
        ready_ = std::move(ready);
        receive_ = std::move(receive);
        failure_ = std::move(failure);
        return session_.start(uid,
            [this, username = std::move(username), password = std::move(password)](NegotiatedPeer peer) {
                if (closed_) return;
                timeout_.start(12000);
                if (!login_.start(username, password, peer.confirmation.nonce,
                                  [this](const QByteArray &wire) { return session_.send(wire); }))
                    fail(QStringLiteral("Baichuan login send failed"));
            },
            [this](QByteArray bytes) {
                if (closed_) return;
                if (authenticated_) {
                    auto callback = receive_;
                    callback(std::move(bytes));
                    return;
                }
                auto tail = login_.feed(bytes);
                if (login_.state() == P2pLoginClient::State::Failed) {
                    fail(QStringLiteral("Baichuan authentication failed")); return;
                }
                if (login_.state() != P2pLoginClient::State::Authenticated) return;
                timeout_.stop();
                authenticated_ = true;
                auto callback = ready_;
                QPointer<AuthenticatedUidSession> guard(this);
                callback(login_.key());
                if (guard && !closed_ && !tail.isEmpty()) {
                    auto receiver = receive_;
                    receiver(std::move(tail));
                }
            },
            [this](QString reason) { fail(reason); });
    }
    BaichuanSession::DeviceInfo deviceInfo() const { return authenticated() ? login_.deviceInfo() : BaichuanSession::DeviceInfo{}; }
    bc::Cipher cipher() const { return login_.cipher(); }
    bool authenticated() const { return authenticated_ && !closed_; }
    bool send(const QByteArray &bytes) { return authenticated() && session_.send(bytes); }
    void close()
    {
        if (closed_) return;
        closed_ = true;
        authenticated_ = false;
        timeout_.stop();
        session_.close();
        login_.fail();
    }
private:
    void fail(const QString &reason)
    {
        if (closed_) return;
        close();
        auto callback = failure_;
        if (callback) callback(reason);
    }
    UidSession session_;
    P2pLoginClient login_;
    QTimer timeout_;
    Ready ready_;
    BcUdpConnection::Receiver receive_;
    BcUdpConnection::Failure failure_;
    bool started_ = false, closed_ = false, authenticated_ = false;
};
} // namespace rl::bcudp
