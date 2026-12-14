#pragma once
#include "ITendaTransport.h"
#include <QProcess>
#include <QTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace rl::tenda {
class Xp2pHelperProcess : public QObject {
public:
    explicit Xp2pHelperProcess(QObject *parent = nullptr) : QObject(parent) {
        timer_.setSingleShot(true);
        connect(&timer_, &QTimer::timeout, this, [this]{ fail(QStringLiteral("Helper handshake timeout")); });
        connect(&process_, &QProcess::started, this, [this]{
            if (state_ != State::Connecting) { process_.kill(); return; }
            const auto n = process_.write(request_);
            const auto size = request_.size();
            request_.fill('\0'); request_.clear();
            if (n != size) fail(QStringLiteral("Helper input failed"));
        });
        connect(&process_, &QProcess::readyReadStandardOutput, this, [this]{
            auto bytes = process_.readAllStandardOutput();
            if (state_ != State::Connecting) return;
            if (bytes.size() > 65536 - buffer_.size()) { fail(QStringLiteral("Helper reply too large")); return; }
            buffer_ += bytes;
            const auto end = buffer_.indexOf('\n');
            if (end < 0) return;
            QJsonParseError err;
            const auto doc = QJsonDocument::fromJson(buffer_.left(end), &err);
            buffer_.clear();
            if (err.error != QJsonParseError::NoError || !doc.isObject() ||
                doc.object().value(QStringLiteral("status")).toString() != QStringLiteral("ready")) {
                fail(QStringLiteral("Helper rejected handshake")); return;
            }
            timer_.stop(); state_ = State::Connected;
            auto cb = std::move(completion_);
            if (cb) cb(true, {});
        });
        connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError){
            fail(QStringLiteral("Helper process error"));
        });
        connect(&process_, &QProcess::finished, this, [this](int, QProcess::ExitStatus){
            fail(QStringLiteral("Helper exited"));
        });
        process_.setStandardErrorFile(QProcess::nullDevice());
    }
    ~Xp2pHelperProcess() override { close(); }
    State state() const { return state_; }
    bool start(const QString &path, const Credentials &credentials,
               ITendaTransport::Completion completion, int timeoutMs = 15000) {
        if (state_ != State::Idle) return false;
        completion_ = std::move(completion);
        state_ = State::Connecting;
        const QFileInfo file(path);
        if (!file.isAbsolute() || !file.isFile() || !file.isExecutable() || !credentials.uid.valid()) {
            fail(QStringLiteral("Invalid helper path or UID")); return false;
        }
        request_ = QJsonDocument(QJsonObject{
            {QStringLiteral("op"),QStringLiteral("open")},
            {QStringLiteral("uid"),credentials.uid.value},
            {QStringLiteral("username"),credentials.username},
            {QStringLiteral("password"),credentials.password}
        }).toJson(QJsonDocument::Compact) + '\n';
        if (request_.size() > 65536) { fail(QStringLiteral("Helper request too large")); return false; }
        timer_.start(qBound(100,timeoutMs,60000));
        process_.start(path, QStringList{});
        return true;
    }
    void close() {
        state_ = State::Closed; timer_.stop(); completion_ = {};
        request_.fill('\0'); request_.clear(); buffer_.clear();
        if (process_.state() != QProcess::NotRunning) process_.kill();
    }
private:
    void fail(const QString &reason) {
        if (state_ != State::Connecting && state_ != State::Connected) return;
        state_ = State::Failed; timer_.stop();
        request_.fill('\0'); request_.clear(); buffer_.clear();
        if (process_.state() != QProcess::NotRunning) process_.kill();
        auto cb = std::move(completion_);
        if (cb) cb(false, reason);
    }
    QProcess process_;
    QTimer timer_;
    State state_ = State::Idle;
    QByteArray request_, buffer_;
    ITendaTransport::Completion completion_;
};
}
