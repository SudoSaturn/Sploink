#pragma once

#include <QColor>
#include <QFont>
#include <QString>

namespace sploink {

class Theme {
public:
    static constexpr int kWindowMinWidth = 720;
    static constexpr int kWindowMinHeight = 480;

    static constexpr int kSearchBarHeight = 44;
    static constexpr int kResultRowHeight = 110;
    static constexpr int kWaveformHeight = 110;
    static constexpr int kBottomBarHeight = 56;

    static constexpr int kCornerRadius = 10;
    static constexpr int kBorderWidth = 1;

    static const QColor background;
    static const QColor surface;
    static const QColor border;
    static const QColor borderStrong;
    static const QColor text;
    static const QColor textMuted;
    static const QColor accent;
    static const QColor accentHover;
    static const QColor waveformIdle;
    static const QColor waveformActive;
    static const QColor playhead;
    static const QColor selectionFill;

    static QFont baseFont();
    static QFont resultTitleFont();
    static QFont resultMetaFont();
    static QFont quoteFont();
};

} // namespace sploink
