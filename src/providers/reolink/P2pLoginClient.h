#pragma once
#include "protocol/BcLoginFrame.h"
#include <functional>
#include <optional>
#include <utility>

namespace rl::bcudp {
class P2pLoginClient {
public:
    enum class State { Idle, Waiting, Authenticated, Failed };
    using Send = std::function<bool(const QByteArray &)>;
    State state() const { return state_; }
    QByteArray key() const { return state_ == State::Authenticated ? key_ : QByteArray(); }
    bool start(const QString &username, const QString &password,
               const QString &nonce, const Send &send)
    {
        if (state_ != State::Idle) return false;
        if (nonce.isEmpty() || !send) { state_ = State::Failed; return false; }
        key_ = bc::aesKey(nonce, password);
        state_ = State::Waiting;
        if (!send(bc::loginFrame(username, password, nonce))) {
            state_ = State::Failed;
            key_.clear();
            return false;
        }
        return true;
    }
    // Return unconsumed bytes to the subsequent Baichuan message reader.
    QByteArray feed(const QByteArray &bytes)
    {
        if (state_ == State::Authenticated) return bytes;
        if (state_ != State::Waiting) return {};
        if (bytes.size() > 1024 * 1024 - buffer_.size()) { fail(); return {}; }
        buffer_.append(bytes);
        while (buffer_.size() >= 20) {
            const auto *p = buffer_.constData();
            const auto magic = qFromLittleEndian<quint32>(p);
            if (magic != 0x0abcdef0 && magic != 0x0fedcba0) { fail(); return {}; }
            const auto size = qFromLittleEndian<quint32>(p + 8);
            const auto cls = qFromLittleEndian<quint16>(p + 18);
            const int header = (cls == 0x6414 || cls == 0) ? 24 : 20;
            if (size > 1024 * 1024 - header) { fail(); return {}; }
            if (buffer_.size() < header + qsizetype(size)) return {};
            const auto id = qFromLittleEndian<quint32>(p + 4);
            const auto number = qFromLittleEndian<quint16>(p + 14);
            const auto code = qFromLittleEndian<quint16>(p + 16);
            buffer_.remove(0, header + qsizetype(size));
            if (id != 1 || number != 1) continue;
            if (code != 200) { fail(); return {}; }
            state_ = State::Authenticated;
            return std::exchange(buffer_, QByteArray());
        }
        return {};
    }
    void fail() { state_ = State::Failed; key_.clear(); buffer_.clear(); }
private:
    State state_ = State::Idle;
    QByteArray key_, buffer_;
};
} // namespace rl::bcudp
