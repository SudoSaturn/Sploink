#pragma once

#include "Clip.h"

#include <QWidget>
#include <QVector>
#include <QColor>

namespace sploink {

class WaveformWidget : public QWidget {
    Q_OBJECT
public:
    explicit WaveformWidget(QWidget* parent = nullptr);
    ~WaveformWidget() override = default;

    void setPeaks(const QVector<float>& peaks);
    void setDurationSec(double sec);
    void setPlayheadSec(double sec);
    void setClip(const Clip& clip);
    void setError(const QString& msg);
    void setIdleMessageVisible(bool visible);
    void clearSelection();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void seekRequested(double localSec);
    void selectionChanged(double startSec, double endSec);
    void contextMenuRequested(QPoint globalPos, double localSec);

protected:
    void paintEvent(QPaintEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;

private:
    QRect plotRect() const;
    double xToSec(int x) const;
    int secToX(double sec) const;

    QVector<float> m_peaks;
    double m_durationSec = 0.0;
    double m_playheadSec = 0.0;
    QColor m_playheadColor;
    QColor m_idleColor;
    QColor m_activeColor;
    QColor m_backColor;
    QColor m_textColor;

    bool m_dragging = false;
    int  m_dragStartX = -1;
    int  m_dragCurrentX = -1;
    bool m_hasSelection = false;

    QString m_errorMsg;
    Clip m_clip;
    bool m_idleMessageVisible = true;
};

} // namespace sploink
