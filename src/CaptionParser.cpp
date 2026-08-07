#include "CaptionParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QTextStream>

namespace sploink {

namespace {

double parseTimestamp(const QString& s) {
    static const QRegularExpression re(
        R"(^(?:(\d+):)?(\d{1,2}):(\d{1,2})(?:[.,](\d{1,3}))?$)");
    auto m = re.match(s);
    if (!m.hasMatch()) return 0.0;
    int hours = m.captured(1).isEmpty() ? 0 : m.captured(1).toInt();
    int minutes = m.captured(2).toInt();
    int seconds = m.captured(3).toInt();
    int ms = m.captured(4).isEmpty() ? 0 : m.captured(4).toInt();
    if (m.captured(4).length() == 2) ms *= 10;
    else if (m.captured(4).length() == 1) ms *= 100;
    return hours * 3600.0 + minutes * 60.0 + seconds + ms / 1000.0;
}

QString stripTags(const QString& s) {
    static const QRegularExpression re(R"(<[^>]*>)");
    QString out = s;
    out.replace(re, QString());
    // HTML entity unescape (already given input likely escaped)
    out.replace(QStringLiteral("\x26amp;"), QStringLiteral("\x26"));
    out.replace(QStringLiteral("\x26lt;"), QStringLiteral("\x3c"));
    out.replace(QStringLiteral("\x26gt;"), QStringLiteral("\x3e"));
    out.replace(QStringLiteral("\x26quot;"), QStringLiteral("\""));
    out.replace(QStringLiteral("\x26#39;"), QStringLiteral("'"));
    out.replace(QStringLiteral("\x26apos;"), QStringLiteral("'"));
    out.replace(QStringLiteral("\x26nbsp;"), QStringLiteral(" "));
    return out.trimmed();
}

} // namespace

QVector<CaptionCue> CaptionParser::parseJson3(const QByteArray& data) {
    QVector<CaptionCue> cues;
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return cues;
    }
    QJsonArray events = doc.object().value(QStringLiteral("events")).toArray();
    cues.reserve(events.size());
    for (const auto& v : events) {
        QJsonObject e = v.toObject();
        CaptionCue c;
        c.startSec = e.value(QStringLiteral("tStartMs")).toDouble() / 1000.0;
        c.endSec = c.startSec + e.value(QStringLiteral("dDurationMs")).toDouble() / 1000.0;
        QStringList parts;
        for (const auto& s : e.value(QStringLiteral("segs")).toArray()) {
            parts << s.toObject().value(QStringLiteral("utf8")).toString();
        }
        c.text = stripTags(parts.join(QStringLiteral(" ")));
        if (!c.text.isEmpty()) cues.push_back(c);
    }
    return cues;
}

QVector<CaptionCue> CaptionParser::parseVtt(const QString& text) {
    QVector<CaptionCue> cues;
    static const QRegularExpression tsRe(
        R"((\d{1,2}:)?\d{1,2}:\d{1,2}[.,]\d{1,3}\s*-->\s*(\d{1,2}:)?\d{1,2}:\d{1,2}[.,]\d{1,3})");
    const QStringList lines = text.split(QChar('\n'));
    int i = 0;
    while (i < lines.size()) {
        QString line = lines[i].trimmed();
        if (line.isEmpty() || line.startsWith(QStringLiteral("WEBVTT")) ||
            line.startsWith(QStringLiteral("NOTE")) || line.startsWith(QStringLiteral("STYLE"))) {
            ++i;
            continue;
        }
        auto m = tsRe.match(line);
        if (!m.hasMatch()) {
            ++i;
            continue;
        }
        QString full = m.captured(0);
        QStringList parts = full.split(QStringLiteral("-->"));
        if (parts.size() != 2) { ++i; continue; }
        CaptionCue c;
        c.startSec = parseTimestamp(parts[0].trimmed());
        c.endSec   = parseTimestamp(parts[1].trimmed());
        ++i;
        QStringList body;
        while (i < lines.size() && !lines[i].trimmed().isEmpty()) {
            body << lines[i];
            ++i;
        }
        c.text = stripTags(body.join(QStringLiteral(" ")));
        if (!c.text.isEmpty()) cues.push_back(c);
    }
    return cues;
}

QVector<CaptionCue> CaptionParser::parseSrt(const QString& text) {
    QVector<CaptionCue> cues;
    static const QRegularExpression tsRe(
        R"((\d{1,2}:)?\d{1,2}:\d{1,2}[.,]\d{1,3}\s*-->\s*(\d{1,2}:)?\d{1,2}:\d{1,2}[.,]\d{1,3})");
    const QStringList lines = text.split(QChar('\n'));
    int i = 0;
    while (i < lines.size()) {
        QString line = lines[i].trimmed();
        if (line.isEmpty()) { ++i; continue; }
        bool ok = false;
        line.toInt(&ok);
        if (ok) {
            ++i;
            if (i < lines.size()) line = lines[i].trimmed();
        }
        auto m = tsRe.match(line);
        if (!m.hasMatch()) { ++i; continue; }
        QStringList parts = m.captured(0).split(QStringLiteral("-->"));
        if (parts.size() != 2) { ++i; continue; }
        CaptionCue c;
        c.startSec = parseTimestamp(parts[0].trimmed());
        c.endSec   = parseTimestamp(parts[1].trimmed());
        ++i;
        QStringList body;
        while (i < lines.size() && !lines[i].trimmed().isEmpty()) {
            body << lines[i];
            ++i;
        }
        c.text = stripTags(body.join(QStringLiteral(" ")));
        if (!c.text.isEmpty()) cues.push_back(c);
    }
    return cues;
}

QVector<CaptionCue> CaptionParser::parseAny(const QByteArray& data, const QString& hint) {
    QString text = QString::fromUtf8(data);
    QString h = hint.toLower();
    if (h.endsWith(QStringLiteral("json3")) || text.trimmed().startsWith(QChar('{'))) {
        return parseJson3(data);
    }
    if (h.endsWith(QStringLiteral("vtt")) || text.startsWith(QStringLiteral("WEBVTT"))) {
        return parseVtt(text);
    }
    if (h.endsWith(QStringLiteral("srt"))) {
        return parseSrt(text);
    }
    QString trimmed = text.trimmed();
    if (trimmed.startsWith(QChar('{'))) return parseJson3(data);
    if (trimmed.startsWith(QStringLiteral("WEBVTT"))) return parseVtt(text);
    return parseSrt(text);
}

} // namespace sploink
