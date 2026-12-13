#pragma once
#include "TendaUid.h"
#include <QObject>
#include <QByteArray>
#include <functional>

namespace rl::tenda {
enum class State { Idle, Connecting, Connected, Closed, Failed };
struct Credentials {
    Uid uid;
    QString username;
    QString password;
};
struct StreamRequest {
    int channel = 0;
    bool mainStream = true;
    qint64 startEpoch = 0;
};
class ITendaTransport : public QObject {
public:
    using QObject::QObject;
    using Completion = std::function<void(bool, QString)>;
    using Data = std::function<void(QByteArray)>;
    using Failure = std::function<void(QString)>;
    virtual ~ITendaTransport() = default;
    virtual Backend backend() const = 0;
    virtual State state() const = 0;
    // Implementations must dispatch callbacks on their owning thread.
    // Completion is delivered once; close cancels pending operations.
    virtual void open(const Credentials &, Completion) = 0;
    virtual void command(const QByteArray &, Data, Failure) = 0;
    virtual void startStream(const StreamRequest &, Data, Failure) = 0;
    virtual void stopStream() = 0;
    virtual void close() = 0;
};
}
