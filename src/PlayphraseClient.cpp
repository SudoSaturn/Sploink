#include "PlayphraseClient.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace sploink {

namespace {

constexpr int kRequestTimeoutMs = 12000;
constexpr char kUserAgent[] =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

QByteArray get(QNetworkAccessManager& manager, const QUrl& url,
               const std::atomic_bool* cancelled, int timeoutMs, QString* error,
               const QList<QPair<QByteArray, QByteArray>>& headers = {}) {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", kUserAgent);
    request.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    for (const auto& header : headers) request.setRawHeader(header.first, header.second);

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
    timeout.start(timeoutMs);
    cancelPoll.start();
    loop.exec();
    cancelPoll.stop();

    const QNetworkReply::NetworkError networkError = reply->error();
    const QString errorText = reply->errorString();
    const QByteArray body = reply->readAll();
    reply->deleteLater();
    if (cancelled && cancelled->load()) return {};
    if (networkError != QNetworkReply::NoError) {
        if (error) *error = errorText;
        return {};
    }
    return body;
}

bool isUsableVideoUrl(const QString& value) {
    const QUrl url(value);
    return url.isValid() && url.scheme() == QStringLiteral("https") && !url.host().isEmpty();
}

} // namespace

QVector<PlayphrasePhrase> PlayphraseClient::search(const QString& query, int maxResults,
                                                    const std::atomic_bool* cancelled,
                                                    QString* error) const {
    QVector<PlayphrasePhrase> results;
    if (query.trimmed().isEmpty() || maxResults < 1 || (cancelled && cancelled->load())) return results;

    QNetworkAccessManager manager;
    QString requestError;
    const QByteArray home = get(manager, QUrl(QStringLiteral("https://www.playphrase.me/")),
                                cancelled, kRequestTimeoutMs, &requestError,
                                {{"Accept", "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8"}});
    if (home.isEmpty()) {
        if (error) *error = requestError.isEmpty()
            ? QStringLiteral("Playphrase did not return a session page.") : requestError;
        return results;
    }

    const QString homeText = QString::fromUtf8(home);
    const QRegularExpression scriptPattern(
        QStringLiteral("var\\s+appScriptUrl\\s*=\\s*\\\"([^\\\"]+)\\\""));
    const QRegularExpressionMatch scriptMatch = scriptPattern.match(homeText);
    if (!scriptMatch.hasMatch()) {
        if (error) *error = QStringLiteral("Playphrase did not provide its application script.");
        return results;
    }

    const QUrl scriptUrl = QUrl(QStringLiteral("https://www.playphrase.me/")).resolved(
        QUrl(scriptMatch.captured(1)));
    const QByteArray script = get(manager, scriptUrl, cancelled, kRequestTimeoutMs, &requestError,
                                  {{"Accept", "text/javascript,*/*;q=0.8"}});
    if (script.isEmpty()) {
        if (error) *error = requestError.isEmpty()
            ? QStringLiteral("Playphrase did not return its application script.") : requestError;
        return results;
    }

    const QRegularExpression csrfPattern(
        QStringLiteral("function\\s+Hub\\(\\)\\{return\\\"([^\\\"]+)\\\""));
    const QRegularExpressionMatch csrfMatch = csrfPattern.match(QString::fromUtf8(script));
    if (!csrfMatch.hasMatch()) {
        if (error) *error = QStringLiteral("Playphrase did not provide an API token.");
        return results;
    }

    QUrl endpoint(QStringLiteral("https://www.playphrase.me/api/v1/phrases/search"));
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("q"), query.trimmed());
    parameters.addQueryItem(QStringLiteral("limit"), QString::number(maxResults));
    parameters.addQueryItem(QStringLiteral("language"), QStringLiteral("en"));
    parameters.addQueryItem(QStringLiteral("platform"), QStringLiteral("desktop sploink"));
    parameters.addQueryItem(QStringLiteral("skip"), QStringLiteral("0"));
    parameters.addQueryItem(QStringLiteral("request-id"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    parameters.addQueryItem(QStringLiteral("hideHardOffensiveIn17Plus"), QStringLiteral("false"));
    parameters.addQueryItem(QStringLiteral("hideExplicitNudityIn17Plus"), QStringLiteral("false"));
    endpoint.setQuery(parameters);

    const QByteArray body = get(manager, endpoint, cancelled, kRequestTimeoutMs, &requestError, {
        {"Accept", "application/json"},
        {"Authorization", "Token"},
        {"X-Csrf-Token", csrfMatch.captured(1).toUtf8()},
        {"Content-Type", "application/json"},
        {"Referer", "https://www.playphrase.me/"},
    });
    if (body.isEmpty()) {
        if (error) *error = requestError.isEmpty()
            ? QStringLiteral("Playphrase returned an empty search response.") : requestError;
        return results;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) *error = QStringLiteral("Playphrase returned an unreadable search response.");
        return results;
    }

    const QJsonArray phrases = document.object().value(QStringLiteral("phrases")).toArray();
    results.reserve(qMin(maxResults, phrases.size()));
    for (const QJsonValue& value : phrases) {
        if (cancelled && cancelled->load()) return {};
        if (results.size() == maxResults || !value.isObject()) break;
        const QJsonObject phrase = value.toObject();
        const QString videoUrl = phrase.value(QStringLiteral("video-url")).toString();
        if (!isUsableVideoUrl(videoUrl)) continue;

        const double phraseStartMs = phrase.value(QStringLiteral("start")).toDouble();
        const double phraseEndMs = phrase.value(QStringLiteral("end")).toDouble();
        const double nextPhraseStartMs = phrase.value(QStringLiteral("next-phrase-start")).toDouble();
        double durationMs = qMax(0.0, phraseEndMs - phraseStartMs);
        // The media segment can continue through the next phrase boundary.
        // Keep that tail rather than cutting the final spoken word at `end`.
        durationMs = qMax(durationMs, nextPhraseStartMs - phraseStartMs);
        for (const QJsonValue& wordValue : phrase.value(QStringLiteral("words")).toArray()) {
            durationMs = qMax(durationMs, wordValue.toObject().value(QStringLiteral("end")).toDouble());
        }

        const QJsonObject videoInfo = phrase.value(QStringLiteral("video-info")).toObject();
        PlayphrasePhrase result;
        result.id = phrase.value(QStringLiteral("id")).toString();
        result.text = phrase.value(QStringLiteral("text")).toString();
        result.title = videoInfo.value(QStringLiteral("info")).toString();
        result.sourceUrl = videoInfo.value(QStringLiteral("source-url")).toString();
        result.videoUrl = videoUrl;
        result.durationSec = durationMs / 1000.0;
        if (result.id.isEmpty() || result.text.isEmpty() || result.durationSec <= 0.0) continue;
        results.push_back(result);
    }
    return results;
}

} // namespace sploink
