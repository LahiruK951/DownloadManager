#pragma once
#include <QString>

// FDM's "Traffic Usage Mode" (TUM): Low / Medium / High presets.
namespace TrafficMode {
enum Mode { Low = 0, Medium = 1, High = 2 };

struct Limits {
    int maxDownloads = 5;
    int maxConnections = 8;   // per download
    int speedLimitKBps = 0;   // 0 = unlimited
};

inline QString prefix(int mode) {
    switch (mode) {
    case Low: return QStringLiteral("Low");
    case Medium: return QStringLiteral("Medium");
    default: return QStringLiteral("High");
    }
}

inline Limits defaults(int mode) {
    switch (mode) {
    case Low: return {1, 4, 512};
    case Medium: return {3, 8, 0};
    default: return {6, 16, 0};
    }
}

// One download's part of a pool's speed limit shared equally by `tasksInPool` downloads, combined
// with the download's own cap. Bytes/s; 0 = unlimited. (BitTorrent splits limits this way while
// some torrents ignore traffic rules: libtorrent's session-wide limit can't leave one out.)
inline qint64 poolShare(qint64 poolLimit, int tasksInPool, qint64 ownCap) {
    if (poolLimit <= 0)
        return ownCap > 0 ? ownCap : 0;
    const qint64 share = qMax<qint64>(1024, poolLimit / qMax(1, tasksInPool));
    return ownCap > 0 ? qMin(ownCap, share) : share;
}
} // namespace TrafficMode
