#include "AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QProcessEnvironment>

namespace sploink {

static QString resolveExecutable(const QStringList& names, const QStringList& extraDirs = {}) {
    const QString pathEnv = QProcessEnvironment::systemEnvironment().value("PATH");
    QStringList dirs = pathEnv.split(QDir::listSeparator(), Qt::SkipEmptyParts);
    dirs += extraDirs;

    QStringList candidates = names;
#ifdef Q_OS_WIN
    for (const QString& name : names) {
        candidates << name + ".exe";
    }
#endif

    for (const QString& dir : dirs) {
        for (const QString& name : candidates) {
            QFileInfo fi(QDir(dir).filePath(name));
            if (fi.exists() && fi.isFile() && fi.isExecutable()) {
                return fi.absoluteFilePath();
            }
        }
    }
    return QString();
}

QString AppPaths::ffmpegPath() {
    QStringList names = {"ffmpeg"};
    QStringList dirs = {
        QCoreApplication::applicationDirPath(),
        QCoreApplication::applicationDirPath() + "/../Resources",
        QDir::homePath() + "/.local/bin",
        "/usr/local/bin",
        "/opt/homebrew/bin",
    };
    return resolveExecutable(names, dirs);
}

QString AppPaths::ffprobePath() {
    QStringList names = {"ffprobe"};
    QStringList dirs = {
        QCoreApplication::applicationDirPath(),
        QCoreApplication::applicationDirPath() + "/../Resources",
        QDir::homePath() + "/.local/bin",
        "/usr/local/bin",
        "/opt/homebrew/bin",
    };
    return resolveExecutable(names, dirs);
}

QString AppPaths::ffplayPath() {
    QStringList names = {"ffplay"};
    QStringList dirs = {
        QCoreApplication::applicationDirPath(),
        QCoreApplication::applicationDirPath() + "/../Resources",
        QDir::homePath() + "/.local/bin",
        "/usr/local/bin",
        "/opt/homebrew/bin",
    };
    return resolveExecutable(names, dirs);
}

QString AppPaths::cacheDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) {
        base = QDir::homePath() + "/.cache";
    }
    QString dir = base + "/sploink";
    ensureDir(dir);
    return dir;
}

QString AppPaths::clipCacheDir(const QString& videoId) {
    QString dir = cacheDir() + "/clips/" + videoId;
    ensureDir(dir);
    return dir;
}

QString AppPaths::captionIndexPath() {
    return cacheDir() + "/caption-index.json";
}

QString AppPaths::tempClipPath(const QString& videoId, double start, double end) {
    QString dir = clipCacheDir(videoId);
    QString name = QString("clip_%1_%2_tail2.wav").arg(start, 0, 'f', 3).arg(end, 0, 'f', 3);
    return dir + "/" + name;
}

QString AppPaths::tempPcmPath(const QString& videoId, double start, double end) {
    QString dir = clipCacheDir(videoId);
    QString name = QString("pcm_%1_%2.bin").arg(start, 0, 'f', 3).arg(end, 0, 'f', 3);
    return dir + "/" + name;
}

QString AppPaths::searchHistoryPath() {
    QString cfg = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (cfg.isEmpty()) {
        cfg = QDir::homePath() + "/.config";
    }
    QString dir = cfg + "/sploink";
    ensureDir(dir);
    return dir + "/history";
}

bool AppPaths::ensureDir(const QString& path) {
    QDir d(path);
    if (!d.exists()) return d.mkpath(".");
    return true;
}

} // namespace sploink
