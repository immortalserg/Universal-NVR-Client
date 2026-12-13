#pragma once
#include "AuthenticatedUidSession.h"
#include "P2pMediaReader.h"
#include "protocol/BcPreviewFrame.h"

namespace rl::bcudp {
class P2pLiveStream final : public QObject {
public:
    explicit P2pLiveStream(QObject *parent = nullptr) : QObject(parent), session_(this)
    {
        watchdog_.setSingleShot(true);
        connect(&watchdog_, &QTimer::timeout, this, [this] {
            fail(QStringLiteral("P2P live stream timeout"));
        });
    }
    bool start(const QString &uid, const QString &user, const QString &password,
               int channel, bool mainStream,
               std::function<void(const BcMediaParser::VideoFrame &)> video,
               std::function<void(const QByteArray &)> audio,
               BcUdpConnection::Failure failure)
    {
        if (started_ || closed_ || channel < 0 || channel > 255 || !video) return false;
        started_ = true;
        failure_ = std::move(failure);
        reader_.parser.onVideo = [this, video = std::move(video)](const auto &frame) {
            if (closed_) return;
            watchdog_.start(15000);
            video(frame);
        };
        reader_.parser.onAudio = [this, audio = std::move(audio)](const auto &data) {
            if (!closed_ && audio) audio(data);
        };
        return session_.start(uid,user,password,
            [this,channel,mainStream](QByteArray key) {
                key_ = std::move(key);
                const auto request = bc::previewFrame(channel,mainStream,session_.cipher(),key_);
                watchdog_.start(15000);
                if (!session_.send(request)) fail(QStringLiteral("P2P preview request failed"));
            },
            [this](QByteArray bytes) {
                if (!closed_ && !reader_.feed(bytes,session_.cipher(),key_))
                    fail(QStringLiteral("Invalid or rejected P2P media message"));
            },
            [this](QString reason) { fail(reason); });
    }
    void close()
    {
        if (closed_) return;
        closed_ = true;
        watchdog_.stop();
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
    QTimer watchdog_;
    QByteArray key_;
    BcUdpConnection::Failure failure_;
    bool started_ = false, closed_ = false;
};
}
