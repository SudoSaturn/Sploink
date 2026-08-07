#pragma once

#include <QString>
#include <QVector>

namespace sploink {

struct CaptionCue {
    double startSec = 0.0;
    double endSec   = 0.0;
    QString text;
};

class CaptionParser {
public:
    static QVector<CaptionCue> parseJson3(const QByteArray& data);
    static QVector<CaptionCue> parseVtt(const QString& text);
    static QVector<CaptionCue> parseSrt(const QString& text);

    static QVector<CaptionCue> parseAny(const QByteArray& data, const QString& hint = QString());
};

} // namespace sploink
