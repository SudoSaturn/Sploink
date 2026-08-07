#pragma once

#include <QString>
#include <QStringList>

namespace sploink {

class AppPaths {
public:
    static QString ffprobePath();
    static QString ffmpegPath();
    static QString ffplayPath();

    static QString cacheDir();
    static QString clipCacheDir(const QString& videoId);
    static QString captionIndexPath();

    static QString tempClipPath(const QString& videoId, double start, double end);
    static QString tempPcmPath(const QString& videoId, double start, double end);

    static QString searchHistoryPath();

    static bool ensureDir(const QString& path);
};

} // namespace sploink
