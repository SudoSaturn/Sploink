#pragma once

#include <QString>
#include <QVector>

#include <atomic>

namespace sploink {

struct PlayphrasePhrase {
    QString id;
    QString text;
    QString title;
    QString sourceUrl;
    QString videoUrl;
    double durationSec = 0.0;
};

// Fetches Playphrase search results using a new anonymous web session.
class PlayphraseClient {
public:
    QVector<PlayphrasePhrase> search(const QString& query, int maxResults,
                                     const std::atomic_bool* cancelled, QString* error) const;
};

} // namespace sploink
