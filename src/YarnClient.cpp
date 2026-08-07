#include "YarnClient.h"

#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <QMutex>
#include <QMutexLocker>

namespace sploink {

namespace {

constexpr int kSearchTimeoutMs = 15000;
constexpr char kUserAgent[] =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

struct BrowserSession {
    QString cookieHeader;
    QString userAgent;
};

BrowserSession& browserSession() {
    static BrowserSession session;
    return session;
}

QMutex& browserSessionMutex() {
    static QMutex mutex;
    return mutex;
}

QByteArray get(const QUrl& url, const std::atomic_bool* cancelled, QString* error) {
    QNetworkAccessManager manager;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", kUserAgent);
    request.setRawHeader("Accept", "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8");
    request.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    {
        QMutexLocker locker(&browserSessionMutex());
        const BrowserSession& session = browserSession();
        if (!session.userAgent.isEmpty()) request.setRawHeader("User-Agent", session.userAgent.toUtf8());
        if (!session.cookieHeader.isEmpty()) request.setRawHeader("Cookie", session.cookieHeader.toUtf8());
    }

    QNetworkReply* reply = manager.get(request);
    QEventLoop loop;
    QTimer timeout;
    QTimer cancelPoll;
    timeout.setSingleShot(true);
    cancelPoll.setInterval(50);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, reply, &QNetworkReply::abort);
    QObject::connect(&cancelPoll, &QTimer::timeout, reply, [reply, cancelled] {
        if (cancelled && cancelled->load()) reply->abort();
    });
    timeout.start(kSearchTimeoutMs);
    cancelPoll.start();
    loop.exec();
    cancelPoll.stop();

    const QNetworkReply::NetworkError networkError = reply->error();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString errorText = reply->errorString();
    const QByteArray body = reply->readAll();
    reply->deleteLater();
    if (cancelled && cancelled->load()) return {};
    if (networkError != QNetworkReply::NoError) {
        if (error) {
            *error = statusCode == 403
                ? QStringLiteral("GetYarn requires Cloudflare browser verification.")
                : errorText;
        }
        return {};
    }
    return body;
}

QString decodeHtml(QString text) {
    text.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    return text.simplified();
}

} // namespace

void YarnClient::setBrowserSession(QString cookieHeader, QString userAgent) {
    QMutexLocker locker(&browserSessionMutex());
    browserSession().cookieHeader = std::move(cookieHeader);
    browserSession().userAgent = std::move(userAgent);
}

QString YarnClient::browserCookieHeader() {
    QMutexLocker locker(&browserSessionMutex());
    return browserSession().cookieHeader;
}

QString YarnClient::browserUserAgent() {
    QMutexLocker locker(&browserSessionMutex());
    return browserSession().userAgent;
}

QVector<YarnPhrase> YarnClient::search(const QString& query, int maxResults,
                                        const std::atomic_bool* cancelled, QString* error) const {
    QVector<YarnPhrase> results;
    if (query.trimmed().isEmpty() || maxResults < 1 || (cancelled && cancelled->load())) return results;

    QUrl url(QStringLiteral("https://getyarn.io/yarn-find"));
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("text"), query.trimmed());
    parameters.addQueryItem(QStringLiteral("limit"), QString::number(maxResults));
    url.setQuery(parameters);
    const QByteArray page = get(url, cancelled, error);
    if (page.isEmpty()) return results;

    const QRegularExpression resultPattern(QStringLiteral(
        "<a href=\"/yarn-clip/([0-9a-f-]{36})\" class=\"p\"[^>]*>.*?"
        "<div class=\"title[^\"]*\"[^>]*>(.*?)</div>.*?"
        "<div class=\"play-time[^\"]*\"[^>]*>.*?([0-9.]+)s\\s*</div>.*?</a>"
        "<a href=\"/yarn-clip/\\1\"[^>]*><div class=\"transcript[^\"]*\"[^>]*>(.*?)</div>"),
        QRegularExpression::DotMatchesEverythingOption);
    QRegularExpressionMatchIterator matches = resultPattern.globalMatch(QString::fromUtf8(page));
    while (matches.hasNext() && results.size() < maxResults) {
        if (cancelled && cancelled->load()) return {};
        const QRegularExpressionMatch match = matches.next();
        bool durationOk = false;
        const double durationSec = match.captured(3).toDouble(&durationOk);
        const QString id = match.captured(1);
        const QString text = decodeHtml(match.captured(4));
        if (id.isEmpty() || text.isEmpty() || !durationOk || durationSec <= 0.0) continue;

        YarnPhrase result;
        result.id = id;
        result.text = text;
        result.title = decodeHtml(match.captured(2));
        result.sourceUrl = QStringLiteral("https://getyarn.io/yarn-clip/") + id;
        result.videoUrl = QStringLiteral("https://y.getyarn.io/") + id + QStringLiteral(".mp4");
        result.thumbnailUrl = QStringLiteral("https://y.getyarn.io/") + id + QStringLiteral("_thumb.jpg");
        result.durationSec = durationSec;
        results.push_back(result);
    }
    return results;
}

} // namespace sploink
