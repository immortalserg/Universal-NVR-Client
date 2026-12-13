#pragma once
#include "protocol/BcLoginFrame.h"
#include "protocol/BaichuanSession.h"
#include <functional>
#include <optional>
#include <utility>

namespace rl::bcudp {
class P2pLoginClient {
public:
    enum class State { Idle, WaitingNonce, Waiting, Authenticated, Failed };
    using Send = std::function<bool(const QByteArray &)>;
    State state() const { return state_; }
    QByteArray key() const { return state_ == State::Authenticated ? key_ : QByteArray(); }
    BaichuanSession::DeviceInfo deviceInfo() const { return device_; }
    bc::Cipher cipher() const { return cipher_; }
    bool start(const QString &username, const QString &password,
               const QString &nonce, const Send &send)
    {
        if (state_ != State::Idle) return false;
        if (!send) { fail(); return false; }
        send_ = send;
        username_ = username;
        password_ = password;
        if (!nonce.isEmpty()) return login(nonce);
        state_ = State::WaitingNonce;
        QByteArray request(20, char(0));
        qToLittleEndian<quint32>(0x0abcdef0, request.data());
        qToLittleEndian<quint32>(1, request.data()+4);
        qToLittleEndian<quint16>(1, request.data()+14);
        qToLittleEndian<quint16>(0xdc12, request.data()+16);
        qToLittleEndian<quint16>(0x6514, request.data()+18);
        if (!send_(request)) { fail(); return false; }
        return true;
    }
    // Return unconsumed bytes to the subsequent Baichuan message reader.
    QByteArray feed(const QByteArray &bytes)
    {
        if (state_ == State::Authenticated) return bytes;
        if (state_ != State::Waiting && state_ != State::WaitingNonce) return {};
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
            const auto channel = quint8(p[12]);
            const auto body = buffer_.mid(header, size);
            buffer_.remove(0, header + qsizetype(size));
            if (id != 1 || number != 1) continue;
            if (state_ == State::WaitingNonce) {
                const auto xml = bc::xorCrypt(body, channel);
                const auto a = xml.indexOf("<nonce>");
                const auto z = xml.indexOf("</nonce>", a + 7);
                if (a < 0 || z <= a + 7) { fail(); return {}; }
                cipher_ = bc::cipherFromNonceStatus(code);
                if (!login(QString::fromUtf8(xml.mid(a + 7, z - a - 7)))) return {};
                continue;
            }
            if (code != 200) { fail(); return {}; }
            device_ = BaichuanSession::parseDeviceInfo(bc::xorCrypt(body, channel));
            state_ = State::Authenticated;
            return std::exchange(buffer_, QByteArray());
        }
        return {};
    }
    void fail() { state_ = State::Failed; key_.clear(); buffer_.clear(); username_.clear(); password_.clear(); send_ = {}; }
private:
    bool login(const QString &nonce)
    {
        key_ = bc::aesKey(nonce, password_);
        const auto wire = bc::loginFrame(username_, password_, nonce);
        username_.clear();
        password_.clear();
        state_ = State::Waiting;
        auto send = std::move(send_);
        if (!send(wire)) { fail(); return false; }
        return true;
    }
    BaichuanSession::DeviceInfo device_;
    Send send_;
    QString username_, password_;
    bc::Cipher cipher_ = bc::Cipher::Aes;
    State state_ = State::Idle;
    QByteArray key_, buffer_;
};
} // namespace rl::bcudp
