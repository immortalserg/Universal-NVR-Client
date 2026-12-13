#pragma once
#include "AuthenticatedUidSession.h"
#include <QEventLoop>
#include <QTimer>

namespace rl::bcudp {
struct UidProbeResult {
    bool ok = false;
    BaichuanSession::DeviceInfo device;
    QString error;
};
// Run on a worker thread, never the GUI thread.
inline UidProbeResult probeUid(const QString &uid, const QString &user, const QString &password)
{
    UidProbeResult result;
    QEventLoop loop;
    AuthenticatedUidSession session;
    QTimer deadline;
    deadline.setSingleShot(true);
    bool done = false;
    auto finish = [&] { done = true; loop.quit(); };
    QObject::connect(&deadline, &QTimer::timeout, &loop, [&] {
        result.error = QStringLiteral("UID probe timeout");
        finish();
    });
    deadline.start(65000);
    const bool started = session.start(uid.trimmed(), user, password,
        [&](QByteArray) {
            result.device = session.deviceInfo();
            result.ok = true;
            finish();
        }, [](QByteArray) {}, [&](QString reason) {
            result.error = reason;
            finish();
        });
    if (started && !done) loop.exec();
    if (!result.ok && result.error.isEmpty())
        result.error = QStringLiteral("UID probe could not start");
    session.close();
    return result;
}
}
