#include "WaveformWidget.h"

#include "Theme.h"

#include <QPainter>
#include <QPaintEvent>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QAction>
#include <QKeySequence>
#include <QKeyEvent>
#include <QGuiApplication>
#include <QClipboard>

namespace sploink {

WaveformWidget::WaveformWidget(QWidget* parent)
    : QWidget(parent)
    , m_playheadColor(Theme::playhead)
    , m_idleColor(Theme::waveformIdle)
    , m_activeColor(Theme::waveformActive)
    , m_backColor(Theme::background)
    , m_textColor(Theme::textMuted)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMinimumHeight(Theme::kWaveformHeight);
    setMaximumHeight(Theme::kWaveformHeight);
    setMinimumWidth(220);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setFocusPolicy(Qt::StrongFocus);
    setContextMenuPolicy(Qt::DefaultContextMenu);
}

void WaveformWidget::setPeaks(const QVector<float>& peaks) {
    m_peaks = peaks;
    update();
}
void WaveformWidget::setDurationSec(double sec) { m_durationSec = sec; update(); }
void WaveformWidget::setPlayheadSec(double sec) { m_playheadSec = sec; update(); }
void WaveformWidget::setClip(const Clip& clip) {
    m_clip = clip;
    m_dragging = false;
    m_hasSelection = false;
    m_dragStartX = -1;
    m_dragCurrentX = -1;
    update();
}
void WaveformWidget::setError(const QString& msg) { m_errorMsg = msg; update(); }
void WaveformWidget::setIdleMessageVisible(bool visible) { m_idleMessageVisible = visible; update(); }
void WaveformWidget::clearSelection() {
    m_dragging = false;
    m_hasSelection = false;
    m_dragStartX = -1;
    m_dragCurrentX = -1;
    update();
}

QSize WaveformWidget::sizeHint() const {
    return QSize(720, Theme::kWaveformHeight);
}

QSize WaveformWidget::minimumSizeHint() const {
    return QSize(220, Theme::kWaveformHeight);
}

QRect WaveformWidget::plotRect() const {
    return rect().adjusted(12, 12, -12, -24);
}

double WaveformWidget::xToSec(int x) const {
    const QRect r = plotRect();
    if (r.width() <= 1 || m_durationSec <= 0.0) return 0.0;
    const int clampedX = qBound(r.left(), x, r.right());
    return double(clampedX - r.left()) / double(r.width() - 1) * m_durationSec;
}

int WaveformWidget::secToX(double sec) const {
    const QRect r = plotRect();
    if (m_durationSec <= 0.0 || r.width() <= 1) return r.left();
    const double clampedSec = qBound(0.0, sec, m_durationSec);
    return r.left() + int(double(r.width() - 1) * clampedSec / m_durationSec);
}

void WaveformWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), m_backColor);

    const QRect r = plotRect();
    int centerY = r.center().y();

    if (!m_errorMsg.isEmpty()) {
        p.setPen(m_textColor);
        QFont f = Theme::baseFont();
        f.setPointSize(11);
        p.setFont(f);
        p.drawText(r, Qt::AlignCenter, m_errorMsg);
        return;
    }

    if (m_peaks.size() <= 1 || m_durationSec <= 0.0) {
        p.setPen(QPen(m_idleColor, 1));
        p.drawLine(r.left(), centerY, r.right(), centerY);
        if (m_idleMessageVisible) {
            QFont f = Theme::baseFont();
            f.setPointSize(10);
            p.setPen(m_textColor);
            p.setFont(f);
            p.drawText(r, Qt::AlignCenter | Qt::AlignTop,
                       QStringLiteral("Select a clip to preview."));
        }
        return;
    }

    int n = m_peaks.size();
    double xScale = double(r.width()) / double(n > 0 ? n - 1 : 1);
    int playX = secToX(m_playheadSec);
    QPen idlePen(m_idleColor, 1);
    QPen activePen(m_activeColor, 2);

    for (int i = 0; i < n; ++i) {
        double x = r.left() + i * xScale;
        float level = m_peaks[i];
        int h = int(level * r.height() * 0.5);
        int xi = int(x);

        if (xi <= playX) {
            p.setPen(activePen);
            p.drawLine(xi, centerY - h, xi, centerY + h);
        } else {
            p.setPen(idlePen);
            p.drawLine(xi, centerY - h, xi, centerY + h);
        }
    }

    if (m_hasSelection && m_dragStartX >= 0 && m_dragCurrentX >= 0) {
        int sx0 = qMin(m_dragStartX, m_dragCurrentX);
        int sx1 = qMax(m_dragStartX, m_dragCurrentX);
        QRect sel(QRect(sx0, r.top(), sx1 - sx0, r.height()));
        sel.setLeft(qMax(r.left(), sel.left()));
        sel.setRight(qMin(r.right(), sel.right()));
        p.fillRect(sel, QColor(0, 0, 0, 18));
        p.setPen(QPen(Theme::accent, 1));
        p.drawLine(sel.left(), r.top(), sel.left(), r.bottom());
        p.drawLine(sel.right(), r.top(), sel.right(), r.bottom());
    }

    if (m_playheadSec > 0 && m_playheadSec <= m_durationSec) {
        int px = secToX(m_playheadSec);
        px = qBound(r.left(), px, r.right());
        p.setPen(QPen(m_playheadColor, 1.5));
        p.drawLine(px, r.top() - 4, px, r.bottom() + 4);
    }

    QFont f = Theme::resultMetaFont();
    p.setFont(f);
    p.setPen(m_textColor);
    p.drawText(QRect(r.left() - 4, r.bottom() + 6, 80, 18), Qt::AlignLeft,
               QString::fromLatin1("0:00"));
    p.drawText(QRect(r.right() - 80, r.bottom() + 6, 80, 18), Qt::AlignRight,
               QString::fromLatin1("%1:%2")
                   .arg(int(m_durationSec) / 60)
                   .arg(int(m_durationSec) % 60, 2, 10, QChar('0')));
}

void WaveformWidget::mousePressEvent(QMouseEvent* e) {
    if (m_durationSec <= 0.0) return;
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragStartX = e->pos().x();
        m_dragCurrentX = e->pos().x();
        m_hasSelection = false;
        setFocus();
    } else if (e->button() == Qt::RightButton) {
        double pos = xToSec(e->pos().x());
        emit contextMenuRequested(e->globalPosition().toPoint(), pos);
    }
}

void WaveformWidget::mouseMoveEvent(QMouseEvent* e) {
    if (!m_dragging) return;
    int x = e->pos().x();
    int dx = std::abs(x - m_dragStartX);
    if (dx > 4) {
        m_hasSelection = true;
    }
    m_dragCurrentX = x;
    update();
}

void WaveformWidget::mouseReleaseEvent(QMouseEvent* e) {
    Q_UNUSED(e);
    if (!m_dragging) return;
    m_dragging = false;
    if (m_hasSelection) {
        double s = xToSec(qMin(m_dragStartX, m_dragCurrentX));
        double t = xToSec(qMax(m_dragStartX, m_dragCurrentX));
        emit selectionChanged(s, t);
        emit seekRequested(s);
        setPlayheadSec(s);
    } else {
        const double pos = xToSec(m_dragCurrentX);
        emit seekRequested(pos);
        setPlayheadSec(pos);
    }
    update();
}

void WaveformWidget::contextMenuEvent(QContextMenuEvent* e) {
    emit contextMenuRequested(e->globalPos(), xToSec(e->pos().x()));
}

void WaveformWidget::keyPressEvent(QKeyEvent* e) {
    if (m_durationSec <= 0.0) { QWidget::keyPressEvent(e); return; }
    if (e->key() == Qt::Key_Left) {
        double target = qMax(0.0, m_playheadSec - 1.0);
        emit seekRequested(target);
        setPlayheadSec(target);
    } else if (e->key() == Qt::Key_Right) {
        double target = qMin(m_durationSec, m_playheadSec + 1.0);
        emit seekRequested(target);
        setPlayheadSec(target);
    } else if (e->matches(QKeySequence::Copy)) {
        if (!m_clip.matchedText.isEmpty()) {
            QGuiApplication::clipboard()->setText(m_clip.matchedText);
        }
    } else {
        QWidget::keyPressEvent(e);
    }
}

} // namespace sploink
