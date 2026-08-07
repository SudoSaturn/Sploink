#include "ResultListWidget.h"

#include "Theme.h"
#include "WaveformWidget.h"

#include <QApplication>
#include <QDrag>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QUrl>

#include <functional>

namespace sploink {

namespace {

bool isDuplicateClip(const Clip& existing, const Clip& candidate) {
    if (!existing.mediaUrl.isEmpty() && existing.mediaUrl == candidate.mediaUrl) return true;
    if (!existing.sourceUrl.isEmpty() && existing.sourceUrl == candidate.sourceUrl) return true;
    if (existing.videoId != candidate.videoId) return false;
    if (qAbs(existing.startSec - candidate.startSec) < 0.25) return true;
    const bool overlaps = existing.startSec < candidate.endSec && candidate.startSec < existing.endSec;
    return overlaps && existing.matchedText.simplified().toCaseFolded()
        == candidate.matchedText.simplified().toCaseFolded();
}

class QuoteLabel : public QLabel {
public:
    explicit QuoteLabel(QWidget* parent = nullptr) : QLabel(parent) {
        setCursor(Qt::PointingHandCursor);
    }

    std::function<void()> activated;

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            if (activated) activated();
            event->accept();
            return;
        }
        QLabel::mousePressEvent(event);
    }
};

class DownloadButton : public QToolButton {
public:
    explicit DownloadButton(QWidget* parent = nullptr) : QToolButton(parent) {
        setObjectName("inlineDownloadButton");
        setIcon(style()->standardIcon(QStyle::SP_ArrowDown));
        setIconSize(QSize(16, 16));
        setToolTip(QStringLiteral("Click to save this clip, or drag it to a folder."));
        setAccessibleName(QStringLiteral("Download clip"));
        setCursor(Qt::PointingHandCursor);
    }

    void setDownloadPath(const QString& path) {
        m_downloadPath = path;
        const bool available = !path.isEmpty() && QFileInfo::exists(path);
        setCursor(available ? Qt::DragCopyCursor : Qt::PointingHandCursor);
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && isEnabled()) {
            m_dragStart = event->pos();
            m_dragged = false;
        }
        QToolButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (!(event->buttons() & Qt::LeftButton)
            || (event->pos() - m_dragStart).manhattanLength() < QApplication::startDragDistance()
            || m_dragged || !isEnabled() || !QFileInfo::exists(m_downloadPath)) {
            QToolButton::mouseMoveEvent(event);
            return;
        }

        const QUrl fileUrl = QUrl::fromLocalFile(m_downloadPath);
        auto* mimeData = new QMimeData;
        mimeData->setUrls({fileUrl});
        mimeData->setText(m_downloadPath);
        mimeData->setData("x-special/gnome-copied-files", "copy\n" + fileUrl.toEncoded());

        auto* drag = new QDrag(this);
        drag->setMimeData(mimeData);
        m_dragged = true;
        drag->exec(Qt::CopyAction, Qt::CopyAction);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (m_dragged) {
            setDown(false);
            event->accept();
            return;
        }
        QToolButton::mouseReleaseEvent(event);
    }

public:
    QString downloadPath() const { return m_downloadPath; }

private:
    QString m_downloadPath;
    QPoint m_dragStart;
    bool m_dragged = false;
};

class ResultRowWidget : public QWidget {
public:
    explicit ResultRowWidget(const Clip& value, QWidget* parent = nullptr)
        : QWidget(parent), clip(value)
    {
        setObjectName("resultRow");
        setFixedHeight(Theme::kResultRowHeight);

        quote = new QuoteLabel(this);
        quote->setText(QStringLiteral("\"") + clip.matchedText + QStringLiteral("\""));
        quote->setWordWrap(true);
        quote->setMinimumWidth(180);
        quote->setMaximumWidth(340);
        quote->setObjectName("resultQuote");

        waveform = new WaveformWidget(this);
        waveform->setObjectName("inlineWaveform");
        waveform->setFixedHeight(86);
        waveform->setMinimumWidth(220);
        waveform->setIdleMessageVisible(false);
        waveform->setClip(clip);
        waveform->setDurationSec(clip.clipDuration());

        downloadButton = new DownloadButton(this);
        downloadButton->setFixedSize(32, 32);

        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(12, 8, 12, 8);
        layout->setSpacing(10);
        layout->addWidget(quote, 2);
        layout->addWidget(waveform, 3);
        layout->addWidget(downloadButton, 0, Qt::AlignVCenter);
    }

    void setSelected(bool selected) {
        setStyleSheet(selected ? QStringLiteral("#resultRow { background:#F4F4F4; }")
                               : QStringLiteral("#resultRow { background:#FFFFFF; }"));
    }

    Clip clip;
    QuoteLabel* quote = nullptr;
    WaveformWidget* waveform = nullptr;
    DownloadButton* downloadButton = nullptr;
};

} // namespace

ResultListWidget::ResultListWidget(QWidget* parent)
    : QListWidget(parent)
{
    setAttribute(Qt::WA_MacShowFocusRect, false);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setFrameShape(QFrame::NoFrame);
    setSpacing(0);
    setMinimumHeight(Theme::kResultRowHeight);
    setToolTip(QStringLiteral("Select a quote to play it, then drag its download button to save the WAV."));

    connect(this, &QListWidget::currentRowChanged, this, [this](int currentRow) {
        for (auto it = m_rowWidgets.cbegin(); it != m_rowWidgets.cend(); ++it) {
            auto* row = static_cast<ResultRowWidget*>(it.value());
            row->setSelected(rowForClip(row->clip.videoId, row->clip.startSec) == currentRow);
        }
    });
}

void ResultListWidget::appendClip(const Clip& clip) {
    for (int i = 0; i < m_clips.size(); ++i) {
        if (!isDuplicateClip(m_clips[i], clip)) continue;
        setCurrentRow(i);
        return;
    }

    auto* item = new QListWidgetItem;
    item->setData(Qt::UserRole, QVariant::fromValue(clip));
    item->setSizeHint(QSize(0, Theme::kResultRowHeight));
    const int row = count();
    const QString key = clipKey(clip);

    m_clips.append(clip);
    m_idIndex.insert(key, row);
    addItem(item);

    auto* rowView = new ResultRowWidget(clip, viewport());
    rowView->quote->activated = [this, row, clip] {
        setCurrentRow(row);
        emit clipActivated(clip);
    };
    connect(rowView->downloadButton, &QToolButton::clicked, this, [this, clip, rowView] {
        emit downloadRequested(clip, rowView->downloadButton->downloadPath());
    });
    connect(rowView->waveform, &WaveformWidget::seekRequested, this, [this, row, clip](double sec) {
        setCurrentRow(row);
        emit waveformSeekRequested(clip, sec);
    });
    connect(rowView->waveform, &WaveformWidget::contextMenuRequested, this,
            [this, row, clip](QPoint globalPos, double sec) {
                setCurrentRow(row);
                emit waveformContextMenuRequested(clip, globalPos, sec);
            });
    setItemWidget(item, rowView);
    m_rowWidgets.insert(key, rowView);
}

void ResultListWidget::clearClips() {
    m_clips.clear();
    m_idIndex.clear();
    m_rowWidgets.clear();
    clear();
}

void ResultListWidget::setClipDownloadPath(const Clip& clip, const QString& path) {
    if (path.isEmpty()) return;
    auto* row = static_cast<ResultRowWidget*>(rowWidget(clip));
    if (row) row->downloadButton->setDownloadPath(path);
}

void ResultListWidget::setClipWaveform(const Clip& clip, const QVector<float>& peaks, double durationSec) {
    auto* row = static_cast<ResultRowWidget*>(rowWidget(clip));
    if (!row) return;
    row->waveform->setError(QString());
    row->waveform->setPeaks(peaks);
    row->waveform->setDurationSec(durationSec);
    row->waveform->setPlayheadSec(0.0);
}

void ResultListWidget::setClipWaveformError(const Clip& clip, const QString& error) {
    auto* row = static_cast<ResultRowWidget*>(rowWidget(clip));
    if (row) row->waveform->setError(error);
}

void ResultListWidget::setClipPlayhead(const Clip& clip, double localSec) {
    auto* row = static_cast<ResultRowWidget*>(rowWidget(clip));
    if (row) row->waveform->setPlayheadSec(localSec);
}

Clip ResultListWidget::clipForRow(int row) const {
    if (row < 0 || row >= count()) return Clip{};
    return item(row)->data(Qt::UserRole).value<Clip>();
}

int ResultListWidget::rowForClip(const QString& videoId, double startSec) const {
    const QString key = videoId + QStringLiteral("|") + QString::number(startSec, 'f', 2);
    return m_idIndex.value(key, -1);
}

void ResultListWidget::setSelectedByClip(const QString& videoId, double startSec) {
    const int row = rowForClip(videoId, startSec);
    if (row >= 0) setCurrentRow(row);
}

QSize ResultListWidget::sizeHint() const {
    return QSize(720, Theme::kResultRowHeight * 4);
}

QString ResultListWidget::clipKey(const Clip& clip) const {
    return clip.videoId + QStringLiteral("|") + QString::number(clip.startSec, 'f', 2);
}

QWidget* ResultListWidget::rowWidget(const Clip& clip) const {
    return m_rowWidgets.value(clipKey(clip), nullptr);
}

} // namespace sploink
