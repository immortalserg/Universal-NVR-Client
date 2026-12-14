#pragma once
#include "FlvStreamReader.h"
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QPointer>

namespace rl::tenda {
class FlvLocalChannel : public QObject {
public:
    using Failure = std::function<void(QString)>;
    explicit FlvLocalChannel(QObject *parent=nullptr):QObject(parent) {
        timer_.setSingleShot(true);
        connect(&timer_, &QTimer::timeout,this,[this]{ fail(QStringLiteral("FLV channel timeout")); });
        connect(&server_, &QLocalServer::newConnection,this,[this]{
            auto *s=server_.nextPendingConnection();
            if (!s) return;
            if (socket_ || !active_) { s->abort(); s->deleteLater(); return; }
            socket_=s;
            server_.close();
            s->setReadBufferSize(256*1024);
            connect(s,&QLocalSocket::readyRead,this,[this]{ drain(); });
            connect(s,&QLocalSocket::disconnected,this,[this]{ if(active_) fail(QStringLiteral("FLV channel disconnected")); });
            drain();
        });
    }
    ~FlvLocalChannel() override { close(); }
    QString start(FlvStreamReader::Receiver receiver, Failure failure,int timeoutMs=15000) {
        if(active_ || !dir_.isValid() || !receiver) return {};
        reader_.reset();
        receiver_=std::move(receiver); failure_=std::move(failure);
        timeout_=qBound(100,timeoutMs,60000);
        server_.setSocketOptions(QLocalServer::UserAccessOption);
        if(!server_.listen(dir_.filePath(QStringLiteral("media.sock")))) {
            receiver_={}; failure_={}; return {};
        }
        active_=true; timer_.start(timeout_);
        return server_.fullServerName();
    }
    void close() {
        active_=false; timer_.stop(); server_.close();
        if(socket_) {
            auto *s=socket_.data(); socket_.clear();
            disconnect(s,nullptr,this,nullptr); s->abort(); s->deleteLater();
        }
        receiver_={}; failure_={};
    }
private:
    void drain() {
        if(!active_ || !socket_) return;
        const auto bytes=socket_->readAll();
        if(bytes.isEmpty()) return;
        timer_.start(timeout_);
        // Collect complete packets before invoking external callbacks.
        QList<QByteArray> packets;
        if(!reader_.feed(bytes,[&](const QByteArray &p){ packets.append(p); })) {
            fail(QStringLiteral("Invalid FLV stream")); return;
        }
        QPointer<FlvLocalChannel> guard(this);
        for(const auto &packet:packets) {
            auto cb=receiver_;
            if(cb) cb(packet);
            if(!guard || !active_) return;
        }
    }
    void fail(const QString &reason) {
        auto cb=std::move(failure_); close(); if(cb) cb(reason);
    }
    QTemporaryDir dir_;
    QLocalServer server_;
    QPointer<QLocalSocket> socket_;
    QTimer timer_;
    FlvStreamReader reader_;
    FlvStreamReader::Receiver receiver_;
    Failure failure_;
    int timeout_=15000;
    bool active_=false;
};
}
