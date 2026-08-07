#pragma once

#include <QString>

namespace sploink {

struct Clip {
    QString videoId;
    QString title;
    QString channel;
    double  durationSec = 0.0;
    double  startSec    = 0.0;
    double  endSec      = 0.0;
    QString matchedText;
    QString contextText;
    QString thumbnailUrl;
    QString mediaUrl;
    QString sourceUrl;
    QString mediaCookie;
    QString mediaUserAgent;
    bool    isTitlePreview = false;
    bool    isApproximateMatch = false;

    double matchStartSec() const { return startSec; }
    double matchEndSec() const { return endSec; }
    double clipDuration() const { return endSec - startSec; }

    QString watchUrl() const {
        if (!sourceUrl.isEmpty()) return sourceUrl;
        if (!mediaUrl.isEmpty()) return mediaUrl;
        return QString();
    }
};

} // namespace sploink
