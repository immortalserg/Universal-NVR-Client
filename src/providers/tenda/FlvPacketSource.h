#pragma once
#include "media/StreamPlayer.h"
#include <QByteArray>
#include <QMutex>
#include <QWaitCondition>
#include <cstring>

namespace rl::tenda {
class FlvPacketSource {
public:
    bool append(const QByteArray &packet) {
        QMutexLocker lock(&mutex_);
        if (closed_) return false;
        if (packet.size() > limit - buffer_.size()) {
            closed_ = true; buffer_.clear(); ready_.wakeAll(); return false;
        }
        buffer_.append(packet);
        ready_.wakeAll();
        return true;
    }
    int read(unsigned char *out, int count) {
        if (!out || count <= 0) return 0;
        QMutexLocker lock(&mutex_);
        while (buffer_.isEmpty() && !closed_)
            ready_.wait(&mutex_);
        if (buffer_.isEmpty()) return 0;
        const int n = int(qMin(qsizetype(count),buffer_.size()));
        std::memcpy(out,buffer_.constData(),n);
        buffer_.remove(0,n);
        return n;
    }
    void close() {
        QMutexLocker lock(&mutex_);
        closed_=true; buffer_.clear(); ready_.wakeAll();
    }
    // Call on the player's owning thread before start().
    static void attach(StreamPlayer &player, const std::shared_ptr<FlvPacketSource> &source) {
        player.setPacketSource([source](unsigned char *out,int n){return source->read(out,n);},
            QStringLiteral("flv"),[source]{source->close();},QStringLiteral("Tenda FLV"));
    }
private:
    static constexpr qsizetype limit=16*1024*1024;
    QMutex mutex_;
    QWaitCondition ready_;
    QByteArray buffer_;
    bool closed_=false;
};
}
