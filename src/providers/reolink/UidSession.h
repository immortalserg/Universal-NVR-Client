#pragma once
#include "UidLookupClient.h"
#include "P2pRegistrationClient.h"
#include "BcUdpConnection.h"

namespace rl::bcudp {
class UidSession final : public QObject {
public:
    enum class State { Idle, Lookup, Registration, Negotiation, Connected, Closed, Failed };
    using Ready = std::function<void(NegotiatedPeer)>;
    explicit UidSession(QObject *parent = nullptr) : QObject(parent) {}
    State state() const { return state_; }

    bool start(QString uid, Ready ready, BcUdpConnection::Receiver receive,
               BcUdpConnection::Failure failure)
    {
        if (state_ != State::Idle || !ready || !receive) return false;
        uid_ = uid.trimmed();
        ready_ = std::move(ready);
        receive_ = std::move(receive);
        failure_ = std::move(failure);
        state_ = State::Lookup;
        lookup_ = new UidLookupClient(this);
        lookup_->start(uid_, [this](std::optional<UidRoute> route) {
            if (state_ != State::Lookup) return;
            if (!route) { fail(QStringLiteral("UID lookup failed")); return; }
            route_ = *route;
            state_ = State::Registration;
            registration_ = new P2pRegistrationClient(this);
            registration_->start(uid_, route_, [this](std::optional<Registration> reg) {
                if (state_ != State::Registration) return;
                if (!reg) { fail(QStringLiteral("P2P registration failed")); return; }
                state_ = State::Negotiation;
                negotiation_ = new P2pNegotiationClient(this);
                negotiation_->start(registration_->socket(), route_.registration, *reg,
                                    registration_->clientId(), [this](std::optional<NegotiatedPeer> peer) {
                    if (state_ != State::Negotiation) return;
                    if (!peer) { fail(QStringLiteral("P2P negotiation failed")); return; }
                    transport_ = new BcUdpConnection(this);
                    if (!transport_->start(registration_->socket(), *peer, receive_,
                                           [this](QString reason) { fail(reason); })) {
                        fail(QStringLiteral("BCUDP startup failed")); return;
                    }
                    state_ = State::Connected;
                    auto callback = ready_;
                    callback(*peer);
                });
            });
        });
        return true;
    }

    bool send(const QByteArray &bytes)
    {
        return state_ == State::Connected && transport_ && transport_->send(bytes);
    }

    void close()
    {
        if (state_ == State::Closed || state_ == State::Failed) return;
        state_ = State::Closed;
        release();
    }

private:
    void release()
    {
        if (transport_) { transport_->stop(); transport_->deleteLater(); transport_ = nullptr; }
        if (negotiation_) { negotiation_->deleteLater(); negotiation_ = nullptr; }
        if (registration_) { registration_->socket()->close(); registration_->deleteLater(); registration_ = nullptr; }
        if (lookup_) { lookup_->deleteLater(); lookup_ = nullptr; }
    }
    void fail(const QString &reason)
    {
        if (state_ == State::Failed || state_ == State::Closed) return;
        state_ = State::Failed;
        release();
        auto callback = failure_;
        if (callback) callback(reason);
    }
    State state_ = State::Idle;
    QString uid_;
    UidRoute route_;
    Ready ready_;
    BcUdpConnection::Receiver receive_;
    BcUdpConnection::Failure failure_;
    UidLookupClient *lookup_ = nullptr;
    P2pRegistrationClient *registration_ = nullptr;
    P2pNegotiationClient *negotiation_ = nullptr;
    BcUdpConnection *transport_ = nullptr;
};
} // namespace rl::bcudp
