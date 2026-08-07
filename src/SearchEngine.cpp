#include "SearchEngine.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace sploink {

namespace {

QString normalizeForMatch(QString text) {
    text = text.toCaseFolded();
    text.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral(" "));
    return text.simplified();
}

int matchScore(const QString& query, const Clip& clip) {
    const QString needle = normalizeForMatch(query);
    const QString caption = normalizeForMatch(clip.matchedText);
    if (needle.isEmpty() || caption.isEmpty()) return 0;
    if (caption == needle) return 1000000;
    if (caption.contains(needle)) return 900000 - qAbs(caption.size() - needle.size());

    const QStringList queryWords = needle.split(QChar(' '), Qt::SkipEmptyParts);
    const QStringList captionWords = caption.split(QChar(' '), Qt::SkipEmptyParts);
    if (queryWords.isEmpty() || captionWords.isEmpty()) return 0;

    int orderedMatches = 0;
    int firstMatch = -1;
    int lastMatch = -1;
    int captionIndex = 0;
    for (const QString& word : queryWords) {
        while (captionIndex < captionWords.size() && captionWords[captionIndex] != word) ++captionIndex;
        if (captionIndex >= captionWords.size()) break;
        if (firstMatch < 0) firstMatch = captionIndex;
        lastMatch = captionIndex++;
        ++orderedMatches;
    }

    QSet<QString> captionWordSet;
    for (const QString& word : captionWords) captionWordSet.insert(word);
    int unorderedMatches = 0;
    for (const QString& word : queryWords) {
        if (captionWordSet.contains(word)) ++unorderedMatches;
    }

    const int span = firstMatch < 0 ? captionWords.size() : lastMatch - firstMatch + 1;
    const int gaps = qMax(0, span - orderedMatches);
    return orderedMatches * 10000 + unorderedMatches * 1000 - gaps * 20
        - qAbs(captionWords.size() - queryWords.size());
}

bool isDuplicateClip(const Clip& first, const Clip& second) {
    if (!first.mediaUrl.isEmpty() && first.mediaUrl == second.mediaUrl) return true;
    if (!first.sourceUrl.isEmpty() && first.sourceUrl == second.sourceUrl) return true;
    if (first.videoId == second.videoId && qAbs(first.startSec - second.startSec) < 0.25) return true;
    return false;
}

QVector<Clip> rankAndDeduplicate(const QString& query, QVector<Clip> clips) {
    std::stable_sort(clips.begin(), clips.end(), [&query](const Clip& first, const Clip& second) {
        const int firstScore = matchScore(query, first);
        const int secondScore = matchScore(query, second);
        if (firstScore != secondScore) return firstScore > secondScore;
        if (first.clipDuration() != second.clipDuration()) return first.clipDuration() < second.clipDuration();
        return first.title.compare(second.title, Qt::CaseInsensitive) < 0;
    });

    QVector<Clip> unique;
    unique.reserve(clips.size());
    for (const Clip& candidate : clips) {
        const bool duplicate = std::any_of(unique.cbegin(), unique.cend(),
                                           [&candidate](const Clip& existing) {
            return isDuplicateClip(existing, candidate);
        });
        if (!duplicate) unique.push_back(candidate);
    }
    return unique;
}

} // namespace

SearchEngine::SearchEngine(QObject* parent) : QObject(parent) {
}

SearchEngine::~SearchEngine() = default;

void SearchEngine::setMaxResults(int n) {
    m_maxResults = qMax(1, n);
}

void SearchEngine::start(const QString& query) {
    m_cancelled.store(false);
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        emit error(QStringLiteral("Empty search query"));
        emit finished(0);
        return;
    }

    // Search only the dedicated phrase sources. Neither source requires a
    // transcript resolver, so every result is immediately playable.
    const QVector<Clip> yarnClips = findYarnClips(q);
    if (m_cancelled.load()) {
        emit finished(0);
        return;
    }

    const QVector<Clip> playphraseClips = findPlayphraseClips(q);
    if (m_cancelled.load()) {
        emit finished(0);
        return;
    }

    QVector<Clip> clips = yarnClips;
    clips += playphraseClips;
    clips = rankAndDeduplicate(q, std::move(clips));
    const int total = clips.size();
    if (total == 0) {
        emit error(QStringLiteral("No GetYarn or Playphrase clips found for: ") + q);
    } else {
        int emitted = 0;
        for (const Clip& clip : std::as_const(clips)) {
            if (m_cancelled.load()) break;
            emit clipFound(clip);
            emit progress(++emitted, total);
        }
        if (m_cancelled.load()) {
            emit finished(0);
            return;
        }
    }
    emit finished(total);
}

void SearchEngine::cancel() {
    m_cancelled.store(true);
}

QVector<Clip> SearchEngine::findPlayphraseClips(const QString& query) {
    PlayphraseClient client;
    QString error;
    QVector<PlayphrasePhrase> phrases = client.search(query, m_maxResults, &m_cancelled, &error);
    const QStringList words = query.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (phrases.isEmpty() && words.size() > 4 && !m_cancelled.load()) {
        phrases = client.search(words.mid(0, 4).join(QChar(' ')), m_maxResults, &m_cancelled, &error);
    }
    if (m_cancelled.load()) return {};

    QVector<Clip> clips;
    clips.reserve(phrases.size());
    for (const PlayphrasePhrase& phrase : phrases) {
        Clip clip;
        clip.videoId = QStringLiteral("playphrase-") + phrase.id;
        clip.title = phrase.title.isEmpty() ? QStringLiteral("Playphrase clip") : phrase.title;
        clip.channel = QStringLiteral("Playphrase");
        clip.durationSec = phrase.durationSec;
        clip.startSec = 0.0;
        clip.endSec = phrase.durationSec;
        clip.matchedText = phrase.text;
        clip.contextText = phrase.text;
        clip.mediaUrl = phrase.videoUrl;
        clip.sourceUrl = phrase.sourceUrl;
        clips.push_back(clip);
    }
    return clips;
}

QVector<Clip> SearchEngine::findYarnClips(const QString& query) {
    YarnClient client;
    QString error;
    const QVector<YarnPhrase> phrases = client.search(query, m_maxResults, &m_cancelled, &error);
    if (m_cancelled.load()) return {};
    if (phrases.isEmpty() && error.contains(QStringLiteral("Cloudflare"), Qt::CaseInsensitive)) {
        emit sourceBlocked(QStringLiteral("GetYarn"), error);
    }

    const QString cookieHeader = YarnClient::browserCookieHeader();
    const QString userAgent = YarnClient::browserUserAgent();
    QVector<Clip> clips;
    clips.reserve(phrases.size());
    for (const YarnPhrase& phrase : phrases) {
        Clip clip;
        clip.videoId = QStringLiteral("yarn-") + phrase.id;
        clip.title = phrase.title.isEmpty() ? QStringLiteral("YARN clip") : phrase.title;
        clip.channel = QStringLiteral("YARN");
        clip.durationSec = phrase.durationSec;
        clip.startSec = 0.0;
        clip.endSec = phrase.durationSec;
        clip.matchedText = phrase.text;
        clip.contextText = phrase.text;
        clip.thumbnailUrl = phrase.thumbnailUrl;
        clip.mediaUrl = phrase.videoUrl;
        clip.sourceUrl = phrase.sourceUrl;
        clip.mediaCookie = cookieHeader;
        clip.mediaUserAgent = userAgent;
        clips.push_back(clip);
    }
    return clips;
}

} // namespace sploink
