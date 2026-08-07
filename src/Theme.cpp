#include "Theme.h"

namespace sploink {

const QColor Theme::background      = QColor("#ffffff");
const QColor Theme::surface         = QColor("#ffffff");
const QColor Theme::border          = QColor("#ececec");
const QColor Theme::borderStrong    = QColor("#111111");
const QColor Theme::text            = QColor("#111111");
const QColor Theme::textMuted       = QColor("#666666");
const QColor Theme::accent          = QColor("#111111");
const QColor Theme::accentHover     = QColor("#333333");
const QColor Theme::waveformIdle    = QColor("#cfcfcf");
const QColor Theme::waveformActive  = QColor("#111111");
const QColor Theme::playhead        = QColor("#111111");
const QColor Theme::selectionFill   = QColor("#f4f4f4");

QFont Theme::baseFont() {
    QFont f(QStringLiteral("Inter"), 10);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

QFont Theme::resultTitleFont() {
    QFont f = baseFont();
    f.setPointSize(11);
    f.setWeight(QFont::DemiBold);
    return f;
}

QFont Theme::resultMetaFont() {
    QFont f = baseFont();
    f.setPointSize(9);
    f.setWeight(QFont::Normal);
    return f;
}

QFont Theme::quoteFont() {
    QFont f = baseFont();
    f.setPointSize(11);
    f.setWeight(QFont::Normal);
    return f;
}

} // namespace sploink
