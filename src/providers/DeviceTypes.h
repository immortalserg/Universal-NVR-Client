#pragma once

#include <QString>

namespace rl {

enum class ProviderType {
    Reolink,
    Tenda,
    Onvif,
    Generic
};

enum class ConnectionMode {
    Ip,
    Uid,
    Url
};

struct DeviceConnection {
    ProviderType provider = ProviderType::Reolink;
    ConnectionMode mode = ConnectionMode::Ip;

    QString name;
    QString address;
    QString uid;
    QString username;
    QString transport;

    int port = 0;
    bool https = true;
};

struct DeviceCapabilities {
    bool liveView = false;
    bool playback = false;
    bool ptz = false;
    bool audio = false;
    bool twoWayAudio = false;
    bool snapshot = false;
    bool events = false;
    bool configuration = false;
    bool discovery = false;
};

} // namespace rl
