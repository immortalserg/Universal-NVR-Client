#pragma once
#include "Xp2pHelperProcess.h"
#include "FlvLocalChannel.h"
#include <QPointer>

namespace rl::tenda {
class TencentXp2pTransport : public ITendaTransport {
public:
    explicit TencentXp2pTransport(QString helperPath,QObject *parent=nullptr)
        : ITendaTransport(parent), path_(std::move(helperPath)) {}
    ~TencentXp2pTransport() override { close(); }
    Backend backend() const override { return Backend::TencentXp2p; }
    State state() const override { return helper_.state(); }
    void open(const Credentials &credentials,Completion cb) override {
        if(state()!=State::Idle) { if(cb) cb(false,QStringLiteral("Transport already used")); return; }
        helper_.start(path_,credentials,std::move(cb));
    }
    void command(const QByteArray &bytes,Data receive,Failure failure) override {
        if(bytes.size()>45000) { if(failure) failure(QStringLiteral("Command too large")); return; }
        const bool sent=helper_.command(QStringLiteral("command"),
            QJsonObject{{QStringLiteral("payload"),QString::fromLatin1(bytes.toBase64())}},
            [receive,failure](bool ok,QJsonObject data){
                if(!ok) { if(failure) failure(QStringLiteral("XP2P command failed")); return; }
                const auto decoded=QByteArray::fromBase64Encoding(data.value(QStringLiteral("payload")).toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
                if(!decoded) { if(failure) failure(QStringLiteral("Invalid command payload")); return; }
                if(receive) receive(decoded.decoded);
            });
        if(!sent && state()==State::Connected && failure) failure(QStringLiteral("XP2P helper busy or command rejected"));
        else if(!sent && state()!=State::Failed && state()!=State::Connected && failure) failure(QStringLiteral("XP2P helper not connected"));
    }
    void startStream(const StreamRequest &request,Data receive,Failure failure) override {
        if(state()!=State::Connected || streaming_ || !receive || request.channel<0 || request.channel>255 || request.startEpoch<0) {
            if(failure) failure(QStringLiteral("Invalid stream request or transport busy")); return;
        }
        streaming_=true;
        const auto generation=++generation_;
        streamFailure_=std::move(failure);
        const auto socket=media_.start([this,receive,generation](const QByteArray &packet){
            if(streaming_ && generation==generation_) receive(packet);
        },[this,generation](QString reason){ if(generation==generation_) failStream(reason); });
        if(socket.isEmpty()) { failStream(QStringLiteral("Cannot create media socket")); return; }
        const bool sent=helper_.command(QStringLiteral("start_stream"),QJsonObject{
            {QStringLiteral("socket"),socket},{QStringLiteral("channel"),request.channel},
            {QStringLiteral("main"),request.mainStream},{QStringLiteral("startEpoch"),QString::number(request.startEpoch)}
        },[this,generation](bool ok,QJsonObject){
            if(generation==generation_ && !ok) failStream(QStringLiteral("XP2P stream rejected"));
        });
        if(!sent && generation==generation_) failStream(QStringLiteral("XP2P helper busy"));
    }
    void stopStream() override {
        if(!streaming_) return;
        streaming_=false; ++generation_; streamFailure_={}; media_.close();
        // If a start/command is still pending, close the session rather than
        // leave a remote stream running without a consumer.
        if(!helper_.command(QStringLiteral("stop_stream"),{},[this](bool ok,QJsonObject){
            if(!ok) close();
        })) close();
    }
    void close() override {
        streaming_=false; ++generation_; streamFailure_={};
        media_.close(); helper_.close();
    }
private:
    void failStream(const QString &reason) {
        if(!streaming_) return;
        auto cb=std::move(streamFailure_);
        close();
        if(cb) cb(reason);
    }
    QString path_;
    Xp2pHelperProcess helper_;
    FlvLocalChannel media_;
    Failure streamFailure_;
    quint64 generation_=0;
    bool streaming_=false;
};
}
