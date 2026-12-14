#pragma once
#include "ITendaTransport.h"
#include <QProcess>
#include <QTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>

namespace rl::tenda {
class Xp2pHelperProcess : public QObject {
public:
    explicit Xp2pHelperProcess(QObject *parent = nullptr) : QObject(parent) {
        timer_.setSingleShot(true);
        connect(&timer_, &QTimer::timeout, this, [this]{ fail(QStringLiteral("Helper response timeout")); });
        connect(&process_, &QProcess::started, this, [this]{
            if (state_ != State::Connecting) { process_.kill(); return; }
            const auto n = process_.write(request_);
            const auto size = request_.size();
            request_.fill('\0'); request_.clear();
            if (n != size) fail(QStringLiteral("Helper input failed"));
        });
        connect(&process_, &QProcess::readyReadStandardOutput, this, [this]{
            const auto bytes = process_.readAllStandardOutput();
            if (state_ != State::Connecting && state_ != State::Connected) return;
            if (bytes.size() > 65536 - buffer_.size()) { fail(QStringLiteral("Helper reply too large")); return; }
            buffer_ += bytes;
            while (true) {
                const auto end = buffer_.indexOf('\n');
                if (end < 0) return;
                QJsonParseError err;
                const auto doc = QJsonDocument::fromJson(buffer_.left(end), &err);
                buffer_.remove(0,end+1);
                if (err.error != QJsonParseError::NoError || !doc.isObject()) {
                    fail(QStringLiteral("Invalid helper reply")); return;
                }
                const auto obj = doc.object();
                QPointer<Xp2pHelperProcess> guard(this);
                if (state_ == State::Connecting) {
                    if (obj.value(QStringLiteral("status")).toString() != QStringLiteral("ready")) {
                        fail(QStringLiteral("Helper rejected handshake")); return;
                    }
                    timer_.stop(); state_ = State::Connected;
                    auto cb = std::move(completion_);
                    if (cb) cb(true, {});
                } else {
                    if (!reply_ || obj.value(QStringLiteral("id")).toString() != pendingId_) {
                        fail(QStringLiteral("Unexpected helper response ID")); return;
                    }
                    timer_.stop();
                    auto cb = std::move(reply_);
                    pendingId_.clear();
                    const bool ok = obj.value(QStringLiteral("status")).toString() == QStringLiteral("ok");
                    cb(ok, ok ? obj.value(QStringLiteral("data")).toObject() : QJsonObject{});
                }
                if (!guard || state_ != State::Connected) return;
            }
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
    using Reply = std::function<void(bool, QJsonObject)>;
    bool command(const QString &op, const QJsonObject &data, Reply reply, int timeoutMs = 12000) {
        if (state_ != State::Connected || reply_ || !reply || op.isEmpty() || op == QStringLiteral("open")) return false;
        const auto id = QString::number(++sequence_);
        const auto wire = QJsonDocument(QJsonObject{
            {QStringLiteral("op"),op}, {QStringLiteral("id"),id}, {QStringLiteral("data"),data}
        }).toJson(QJsonDocument::Compact) + '\n';
        if (wire.size() > 65536 || process_.bytesToWrite() > 65536) return false;
        pendingId_ = id;
        reply_ = std::move(reply);
        timer_.start(qBound(100,timeoutMs,60000));
        if (process_.write(wire) != wire.size()) {
            fail(QStringLiteral("Helper command write failed")); return false;
        }
        return true;
    }
    void close() {
        state_ = State::Closed; timer_.stop(); completion_ = {}; reply_ = {}; pendingId_.clear();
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
        auto reply = std::move(reply_);
        pendingId_.clear();
        if (cb) cb(false, reason);
        else if (reply) reply(false, {});
    }
    QProcess process_;
    QTimer timer_;
    State state_ = State::Idle;
    QByteArray request_, buffer_;
    ITendaTransport::Completion completion_;
    Reply reply_;
    QString pendingId_;
    quint64 sequence_ = 0;
};
}
