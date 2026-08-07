#pragma once

#include "Clip.h"

#include <QHash>
#include <QListWidget>
#include <QVector>

class QWidget;

namespace sploink {

class ResultListWidget : public QListWidget {
    Q_OBJECT
public:
    explicit ResultListWidget(QWidget* parent = nullptr);

    void appendClip(const Clip& clip);
    void clearClips();
    void setClipDownloadPath(const Clip& clip, const QString& path);
    void setClipWaveform(const Clip& clip, const QVector<float>& peaks, double durationSec);
    void setClipWaveformError(const Clip& clip, const QString& error);
    void setClipPlayhead(const Clip& clip, double localSec);

    Clip clipForRow(int row) const;
    int rowForClip(const QString& videoId, double startSec) const;
    void setSelectedByClip(const QString& videoId, double startSec);

    QSize sizeHint() const override;

signals:
    void clipActivated(sploink::Clip clip);
    void waveformSeekRequested(sploink::Clip clip, double localSec);
    void waveformContextMenuRequested(sploink::Clip clip, QPoint globalPos, double localSec);
    void downloadRequested(sploink::Clip clip, QString sourcePath);

private:
    QString clipKey(const Clip& clip) const;
    QWidget* rowWidget(const Clip& clip) const;

    QList<Clip> m_clips;
    QHash<QString, int> m_idIndex;
    QHash<QString, QWidget*> m_rowWidgets;
};

} // namespace sploink
