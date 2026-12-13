#pragma once
#include "AuthenticatedUidSession.h"
#include <QEventLoop>
#include <QTimer>
#include <utility>

namespace rl::bcudp {
// Worker-thread adapter: pump UDP events while waiting for control replies.
class UidControlTransport {
public:
    bool open(const QString &uid, const QString &user, const QString &password)
    {
        if (started_) return false;
        started_ = true;
        if (!session_.start(uid, user, password,
            [this](QByteArray key) { key_ = std::move(key); wake(); },
            [this](QByteArray bytes) {
                if (bytes.size() > 16 * 1024 * 1024 - pending_.size()) {
                    failed_ = true;
                    session_.close();
                } else pending_.append(bytes);
                wake();
            },
            [this](QString reason) { error_ = std::move(reason); failed_ = true; wake(); }))
            return false;
        if (!session_.authenticated() && !failed_) wait(65000);
        if (!isOpen()) { close(); return false; }
        return true;
    }
    bool isOpen() const { return !failed_ && session_.authenticated(); }
    QByteArray key() const { return key_; }
    bc::Cipher cipher() const { return session_.cipher(); }
    bool send(const QByteArray &bytes) { return isOpen() && session_.send(bytes); }
    QByteArray read(int timeoutMs)
    {
        if (pending_.isEmpty() && isOpen() && timeoutMs > 0) wait(timeoutMs);
        return std::exchange(pending_, QByteArray{});
    }
    void close() { session_.close(); key_.clear(); pending_.clear(); wake(); }
    QString error() const { return error_; }
private:
    void wake() { if (loop_) loop_->quit(); }
    void wait(int ms)
    {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        loop_ = &loop;
        timer.start(ms);
        loop.exec();
        loop_ = nullptr;
    }
    AuthenticatedUidSession session_;
    QEventLoop *loop_ = nullptr;
    QByteArray pending_, key_;
    QString error_;
    bool started_ = false, failed_ = false;
};
}
