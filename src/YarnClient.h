#pragma once

#include <QString>
#include <QVector>

#include <atomic>

namespace sploink {

struct YarnPhrase {
    QString id;
    QString text;
    QString title;
    QString sourceUrl;
    QString videoUrl;
    QString thumbnailUrl;
    double durationSec = 0.0;
};

// Uses GetYarn's server-rendered search page as its public search API.
class YarnClient {
public:
    QVector<YarnPhrase> search(const QString& query, int maxResults,
                               const std::atomic_bool* cancelled, QString* error) const;
    static void setBrowserSession(QString cookieHeader, QString userAgent);
    static QString browserCookieHeader();
    static QString browserUserAgent();
};

} // namespace sploink
