#pragma once
#include "AuthenticatedUidSession.h"
#include "P2pMediaReader.h"
#include "protocol/BcPreviewFrame.h"
#include "protocol/BcPlaybackFrame.h"

namespace rl::bcudp {
class P2pLiveStream final : public QObject {
public:
    explicit P2pLiveStream(QObject *parent = nullptr) : QObject(parent), session_(this)
    {
        watchdog_.setSingleShot(true);
        keepalive_.setInterval(5000);
        connect(&keepalive_, &QTimer::timeout, this, [this] {
            if (closed_ || !session_.authenticated()) return;
            QByteArray wire(24, char(0));
            qToLittleEndian<quint32>(0x0abcdef0, wire.data());
            qToLittleEndian<quint32>(93, wire.data()+4);
            qToLittleEndian<quint16>(99, wire.data()+14);
            qToLittleEndian<quint16>(0x6414, wire.data()+18);
            if (!session_.send(wire))
                fail(QStringLiteral("P2P session keepalive failed"));
        });
        connect(&watchdog_, &QTimer::timeout, this, [this] {
            fail(QStringLiteral("P2P media stream timeout"));
        });
    }
    bool start(const QString &uid, const QString &user, const QString &password,
               int channel, bool mainStream,
               std::function<void(const BcMediaParser::VideoFrame &)> video,
               std::function<void(const QByteArray &)> audio,
               BcUdpConnection::Failure failure, qint64 startEpoch = 0,
               const QString &channelUid = {})
    {
        if (started_ || closed_ || channel < 0 || channel > 255 || !video) return false;
        started_ = true;
        mediaTimeoutMs_ = startEpoch > 0 ? 60000 : 15000;
        failure_ = std::move(failure);
        reader_.parser.onVideo = [this, video = std::move(video)](const auto &frame) {
            if (closed_) return;
            watchdog_.start(mediaTimeoutMs_);
            video(frame);
        };
        reader_.parser.onAudio = [this, audio = std::move(audio)](const auto &data) {
            if (!closed_ && audio) audio(data);
        };
        return session_.start(uid,user,password,
            [this,channel,mainStream,startEpoch,channelUid](QByteArray key) {
                key_ = std::move(key);
                const auto request = startEpoch > 0
                    ? bc::playbackFrame(channel,mainStream,channelUid,startEpoch,session_.cipher(),key_)
                    : bc::previewFrame(channel,mainStream,session_.cipher(),key_);
                watchdog_.start(mediaTimeoutMs_);
                if (request.isEmpty() || !session_.send(request)) {
                    fail(QStringLiteral("P2P stream request failed"));
                    return;
                }
                keepalive_.start();
            },
            [this,startEpoch](QByteArray bytes) {
                if (!closed_ && !reader_.feed(bytes,session_.cipher(),key_,20,startEpoch > 0 ? 143 : 3))
                    fail(QStringLiteral("Invalid or rejected P2P media message"));
            },
            [this](QString reason) { fail(reason); });
    }
    void close()
    {
        if (closed_) return;
        closed_ = true;
        watchdog_.stop();
        keepalive_.stop();
        session_.close();
        key_.clear();
    }
private:
    void fail(const QString &reason)
    {
        if (closed_) return;
        close();
        auto callback = failure_;
        if (callback) callback(reason);
    }
    AuthenticatedUidSession session_;
    P2pMediaReader reader_;
    QTimer watchdog_, keepalive_;
    int mediaTimeoutMs_ = 15000;
    QByteArray key_;
    BcUdpConnection::Failure failure_;
    bool started_ = false, closed_ = false;
};
}
