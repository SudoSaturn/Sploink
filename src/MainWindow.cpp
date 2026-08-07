#include "MainWindow.h"

#include "AppPaths.h"
#include "AudioEngine.h"
#include "Clip.h"
#include "ResultListWidget.h"
#include "SearchEngine.h"
#include "Theme.h"
#include "WaveformWidget.h"
#include "YarnChallengeDialog.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QProgressBar>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QStyle>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QLabel>
#include <QStatusBar>
#include <QSaveFile>
#include <QScrollBar>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QUrl>
#include <QFontMetrics>
#include <QKeyEvent>

namespace sploink {

namespace {

QPushButton* makePlainButton(const QString& text) {
    auto* b = new QPushButton(text);
    b->setCursor(Qt::PointingHandCursor);
    b->setMinimumHeight(34);
    b->setMaximumHeight(34);
    b->setObjectName("primaryButton");
    return b;
}

QPushButton* makeSecondaryButton(const QString& text) {
    auto* b = new QPushButton(text);
    b->setCursor(Qt::PointingHandCursor);
    b->setMinimumHeight(34);
    b->setMaximumHeight(34);
    b->setObjectName("secondaryButton");
    return b;
}

QString dragDownloadPath(const Clip& clip) {
    QString baseName = clip.title.trimmed();
    baseName.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._ -]+")),
                     QStringLiteral("_"));
    baseName = baseName.simplified();
    if (baseName.isEmpty()) baseName = QStringLiteral("sploink_clip");
    if (baseName.size() > 80) baseName.truncate(80);

    const QString suffix = QStringLiteral("_%1-%2_tail2.wav")
        .arg(int(clip.startSec))
        .arg(int(clip.endSec));
    return AppPaths::clipCacheDir(clip.videoId) + QLatin1Char('/') + baseName + suffix;
}

QString copyToDownloads(const QString& sourcePath) {
    if (sourcePath.isEmpty() || !QFileInfo::exists(sourcePath)) return {};

    QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (downloadsDir.isEmpty()) downloadsDir = QDir::homePath() + QStringLiteral("/Downloads");
    if (!QDir().mkpath(downloadsDir)) return {};

    const QFileInfo sourceInfo(sourcePath);
    const QString baseName = sourceInfo.completeBaseName();
    const QString suffix = sourceInfo.suffix();
    QString destination = QDir(downloadsDir).filePath(sourceInfo.fileName());
    int copyNumber = 2;
    while (QFileInfo::exists(destination)) {
        destination = QDir(downloadsDir).filePath(
            QStringLiteral("%1 (%2).%3").arg(baseName).arg(copyNumber++).arg(suffix));
    }
    return QFile::copy(sourcePath, destination) ? destination : QString();
}

QString prepareDragDownload(const Clip& clip, const QString& wavPath) {
    if (wavPath.isEmpty() || !QFileInfo::exists(wavPath)) return {};
    const QString exportPath = dragDownloadPath(clip);
    if (QFileInfo::exists(exportPath) || QFile::copy(wavPath, exportPath)) return exportPath;
    return wavPath;
}

bool isCurrentClip(const Clip& left, const Clip& right) {
    return left.videoId == right.videoId && qAbs(left.startSec - right.startSec) < 0.01;
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Sploink"));
    setMinimumSize(Theme::kWindowMinWidth, Theme::kWindowMinHeight);
    resize(960, 720);

    setupUi();
    buildThemeStyle();

    m_audio = new AudioEngine(this);
    connect(m_audio, &AudioEngine::extracted, this, &MainWindow::onClipExtracted);
    connect(m_audio, &AudioEngine::waveformReady, this, &MainWindow::onWaveformReady);
    connect(m_audio, &AudioEngine::playbackStarted, this, &MainWindow::onPlaybackStarted);
    connect(m_audio, &AudioEngine::playbackEnded, this, &MainWindow::onPlaybackEnded);
    connect(m_audio, &AudioEngine::playbackPositionChanged, this, &MainWindow::onPosition);

    m_waveformPreloader = new AudioEngine(this);
    connect(m_waveformPreloader, &AudioEngine::extracted,
            this, &MainWindow::onWaveformPreloadExtracted);

    m_engine = new SearchEngine;
    m_engineThread = new QThread(this);
    m_engine->moveToThread(m_engineThread);
    connect(m_engineThread, &QThread::finished, m_engine, &QObject::deleteLater);
    connect(m_engine, &SearchEngine::clipFound, this, &MainWindow::onClipFound);
    connect(m_engine, &SearchEngine::progress, this, &MainWindow::onSearchProgress);
    connect(m_engine, &SearchEngine::sourceBlocked, this, &MainWindow::onSourceBlocked);
    connect(m_engine, &SearchEngine::finished, this, &MainWindow::onSearchFinished);
    connect(m_engine, &SearchEngine::error, this, &MainWindow::onSearchError);
    m_engineThread->start();
    QTimer::singleShot(0, this, &MainWindow::startYarnVerificationProbe);
}

void MainWindow::setupUi() {
    auto* central = new QWidget;
    central->setObjectName("central");
    central->setBackgroundRole(QPalette::Base);

    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(20, 20, 20, 18);
    root->setSpacing(14);

    auto* topBar = new QHBoxLayout;
    topBar->setSpacing(10);
    m_searchField = new QLineEdit;
    m_searchField->setPlaceholderText(QStringLiteral("Try: make it happen, never give up, climate change"));
    m_searchField->setMinimumHeight(36);
    m_searchField->setObjectName("searchField");
    m_searchField->setClearButtonEnabled(true);
    auto* sidePanel = new QHBoxLayout;
    sidePanel->setSpacing(8);
    m_searchButton = makePlainButton(QStringLiteral("Search"));
    sidePanel->addWidget(m_searchButton);

    connect(m_searchButton, &QPushButton::clicked, this, &MainWindow::onSearch);
    connect(m_searchField, &QLineEdit::returnPressed, this, &MainWindow::onSearch);
    connect(m_searchField, &QLineEdit::textChanged, this, [this](const QString& t) {
        if (!t.isEmpty() && m_cancelButton) m_cancelButton->setVisible(false);
    });

    m_cancelButton = makeSecondaryButton(QStringLiteral("Cancel"));
    m_cancelButton->setVisible(false);
    connect(m_cancelButton, &QPushButton::clicked, this, &MainWindow::onCancel);

    topBar->addWidget(m_searchField, 1);
    topBar->addWidget(m_searchButton);
    topBar->addWidget(m_cancelButton);
    root->addLayout(topBar);

    m_sectionTitle = new QLabel(QStringLiteral("CLIPS"));
    QFont sectionFont = Theme::resultMetaFont();
    sectionFont.setLetterSpacing(QFont::PercentageSpacing, 110);
    sectionFont.setWeight(QFont::DemiBold);
    m_sectionTitle->setFont(sectionFont);
    m_sectionTitle->setObjectName("sectionTitle");

    m_results = new ResultListWidget;
    m_results->setObjectName("results");
    m_results->setFrameShape(QFrame::NoFrame);
    m_results->setMinimumHeight(280);
    connect(m_results, &ResultListWidget::clipActivated, this, &MainWindow::onClipActivated);
    connect(m_results, &ResultListWidget::downloadRequested, this,
            [this](Clip clip, const QString& sourcePath) { requestDownload(clip, sourcePath); });
    connect(m_results, &ResultListWidget::waveformSeekRequested, this, [this](Clip clip, double localSec) {
        if (isCurrentClip(m_currentClip, clip)) {
            onSeek(localSec);
        } else {
            onClipActivated(clip);
        }
    });
    connect(m_results, &ResultListWidget::waveformContextMenuRequested, this,
            [this](Clip clip, QPoint globalPos, double localSec) {
                if (isCurrentClip(m_currentClip, clip)) {
                    onContextMenu(globalPos, localSec);
                } else {
                    onClipActivated(clip);
                }
            });

    m_emptyHint = new QLabel(QStringLiteral("Search spoken words from GetYarn and Playphrase clips."));
    m_emptyHint->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    m_emptyHint->setObjectName("emptyHint");

    auto* resultsCard = new QWidget;
    resultsCard->setObjectName("card");
    auto* resultsLayout = new QVBoxLayout(resultsCard);
    resultsLayout->setContentsMargins(0, 0, 0, 0);
    resultsLayout->setSpacing(0);
    resultsLayout->addWidget(m_sectionTitle, 0, Qt::AlignTop);
    resultsLayout->addWidget(m_results, 1);
    m_progressBar = new QProgressBar;
    m_progressBar->setObjectName("searchProgress");
    m_progressBar->setRange(0, 0);
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedHeight(3);
    m_progressBar->setVisible(false);
    resultsLayout->addWidget(m_progressBar);
    resultsLayout->addWidget(m_emptyHint, 0, Qt::AlignTop);

    root->addWidget(resultsCard, 1);

    setCentralWidget(central);

    statusBar()->setSizeGripEnabled(true);
    statusBar()->setVisible(false);
}

void MainWindow::buildThemeStyle() {
    const QString css = QString::fromLatin1(R"=(
        QWidget#central { background:qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #F8F7F3, stop:1 #EFF4F1); border:none; }
        QFrame#card { background:#FFFEFA; border:1px solid #E3E4DD; border-radius:12px; padding:0; }
        QWidget#card { background:#FFFEFA; border:1px solid #E3E4DD; border-radius:12px; }
        QLineEdit#searchField {
            background:#FFFFFF; border:1px solid #ECECEC; border-radius:8px;
            padding:0 12px; color:#111111; font-size:14px; selection-background-color:#111111; selection-color:#FFFFFF;
        }
        QLineEdit#searchField:focus { border:1px solid #111111; }
        QPushButton#primaryButton {
            background:#111111; color:#FFFFFF; border:1px solid #111111; border-radius:8px;
            padding:0 18px; font-weight:600;
        }
        QPushButton#primaryButton:hover { background:#333333; border-color:#333333; }
        QPushButton#primaryButton:disabled {
            background:#F0F0F0; color:#999999; border:1px solid #F0F0F0;
        }
        QPushButton#secondaryButton {
            background:#FFFFFF; color:#111111; border:1px solid #111111; border-radius:8px;
            padding:0 16px; font-weight:500;
        }
        QPushButton#secondaryButton:hover { background:#F4F4F4; }
        QListWidget#results {
            background:#FFFFFF; border:none; outline:none;
            font:14px;
        }
        QListWidget::item#results { border-bottom:1px solid #F3F3F3; padding:0; }
        QListWidget#results::item:selected { background:#F4F4F4; color:#111111; border:none; }
        QListWidget#results::item:hover { background:#FAFAFA; border:none; }
        QLabel#sectionTitle {
            color:#666666; font-size:10px; font-weight:600;
            padding:14px 16px 8px 16px; letter-spacing:0.12em;
        }
        QLabel#emptyHint {
            color:#AAAAAA; padding:48px 24px;
            font-size:14px; font-weight:400;
        }
        QWidget#resultRow { background:#FFFFFF; border-bottom:1px solid #F3F3F3; }
        QLabel#resultQuote {
            color:#111111; font-size:14px; font-weight:500;
            padding:0 2px;
        }
        QToolButton#inlineDownloadButton {
            background:#111111; color:#FFFFFF; border:1px solid #111111; border-radius:7px;
        }
        QToolButton#inlineDownloadButton:hover { background:#333333; border-color:#333333; }
        QToolButton#inlineDownloadButton:disabled {
            background:#F0F0F0; color:#999999; border-color:#F0F0F0;
        }
        QProgressBar#searchProgress { border:0; background:#F0F0F0; margin:0 14px; }
        QProgressBar#searchProgress::chunk { background:#111111; }
        Sploink-WaveformWidget, QAbstractScrollArea#inlineWaveform { background:#FFFFFF; }
    )=");
    setStyleSheet(css);
    m_searchField->setFocus();
}

void MainWindow::onSearch() {
    if (m_searchInProgress) return;
    QString q = m_searchField->text().trimmed();
    if (q.isEmpty()) return;
    m_activeQuery = q;
    m_pendingClips.clear();
    m_waveformPreloadQueue.clear();
    m_nextWaveformPreload = 0;
    m_preloadingClip = Clip{};
    m_waveformPreloader->cancelExtraction();
    m_results->clearClips();
    m_emptyHint->setVisible(false);
    m_progressBar->setVisible(true);
    m_cancelButton->setVisible(true);
    m_searchButton->setEnabled(false);
    m_searchField->setEnabled(true);
    m_searchInProgress = true;
    QMetaObject::invokeMethod(m_engine, "start", Qt::QueuedConnection,
                             Q_ARG(QString, q));
}

void MainWindow::onCancel() {
    m_engine->cancel();
    m_cancelButton->setVisible(false);
    m_searchField->setEnabled(true);
    m_searchField->setFocus();
}

void MainWindow::onClipFound(sploink::Clip clip) {
    m_pendingClips.push_back(clip);
}

void MainWindow::onSearchFinished(int total) {
    m_searchInProgress = false;
    m_cancelButton->setVisible(false);
    m_searchField->setEnabled(true);
    m_searchButton->setEnabled(true);
    if (m_retrySearchAfterChallenge) {
        m_retrySearchAfterChallenge = false;
        m_pendingClips.clear();
        QTimer::singleShot(0, this, &MainWindow::onSearch);
        return;
    }

    m_progressBar->setVisible(false);
    for (const Clip& clip : std::as_const(m_pendingClips)) {
        m_results->appendClip(clip);
    }
    if (total == 0 || m_results->count() == 0) {
        m_emptyHint->setText(QStringLiteral("No GetYarn or Playphrase clips matched \"%1\". Try a distinctive phrase.")
            .arg(m_activeQuery));
        m_emptyHint->setVisible(true);
    } else {
        m_emptyHint->setVisible(false);
        m_waveformPreloadQueue = m_pendingClips;
        m_nextWaveformPreload = 0;
        QTimer::singleShot(0, this, &MainWindow::startNextWaveformPreload);
    }
    m_searchField->setFocus();
}

void MainWindow::onSearchError(QString msg) {
    Q_UNUSED(msg);
}

void MainWindow::onSearchProgress(int current, int total) {
    Q_UNUSED(current);
    Q_UNUSED(total);
}

void MainWindow::onSourceBlocked(QString source, QString message) {
    Q_UNUSED(message);
    if (source != QStringLiteral("GetYarn")) return;
    if (m_challengeVisible) {
        m_yarnSearchWaitingForVerification = true;
        return;
    }

    m_challengeVisible = true;
    auto* dialog = new YarnChallengeDialog(m_activeQuery, this);
    dialog->setWindowModality(Qt::NonModal);
    connect(dialog, &YarnChallengeDialog::interactionRequired, this, [dialog] {
        dialog->setWindowModality(Qt::ApplicationModal);
        dialog->showForInteraction();
    });
    connect(dialog, &QDialog::finished, this, [this, dialog](int result) {
        m_challengeVisible = false;
        dialog->deleteLater();
        if (result != QDialog::Accepted) return;
        if (m_searchInProgress) {
            m_retrySearchAfterChallenge = true;
        } else {
            QTimer::singleShot(0, this, &MainWindow::onSearch);
        }
    });
}

void MainWindow::startYarnVerificationProbe() {
    if (m_challengeVisible) return;

    m_challengeVisible = true;
    auto* dialog = new YarnChallengeDialog(QStringLiteral("what is this"), this);
    dialog->setWindowModality(Qt::NonModal);
    connect(dialog, &YarnChallengeDialog::interactionRequired, this, [dialog] {
        dialog->setWindowModality(Qt::ApplicationModal);
        dialog->showForInteraction();
    });
    connect(dialog, &QDialog::finished, this, [this, dialog](int result) {
        m_challengeVisible = false;
        dialog->deleteLater();
        m_startupReady = true;
        emit startupReady();
        const bool retryYarnSearch = result == QDialog::Accepted
            && m_yarnSearchWaitingForVerification;
        m_yarnSearchWaitingForVerification = false;
        if (retryYarnSearch) QTimer::singleShot(0, this, &MainWindow::onSearch);
    });
}

void MainWindow::onClipActivated(sploink::Clip clip) {
    m_saveAfterExtract = false;
    if (isCurrentClip(m_preloadingClip, clip)) {
        m_waveformPreloader->cancelExtraction();
        m_preloadingClip = Clip{};
        QTimer::singleShot(0, this, &MainWindow::startNextWaveformPreload);
    }
    m_currentClip = clip;
    m_results->setClipWaveform(clip, {}, clip.clipDuration());
    m_autoPlayAfterExtract = true;
    m_audio->extractClip(clip);
}

void MainWindow::onClipExtracted(bool ok, QString error) {
    if (!ok) {
        m_autoPlayAfterExtract = false;
        m_results->setClipWaveformError(m_currentClip,
            error.isEmpty() ? QStringLiteral("Audio extraction failed.") : error);
        if (m_saveAfterExtract && isCurrentClip(m_downloadClip, m_currentClip)) {
            m_saveAfterExtract = false;
            QMessageBox::warning(this, QStringLiteral("Download failed"),
                QStringLiteral("The clip could not be saved because its audio could not be prepared."));
        }
        return;
    }
    const QString downloadPath = prepareDragDownload(m_currentClip, m_audio->wavPath());
    m_results->setClipDownloadPath(m_currentClip, downloadPath);
    if (m_saveAfterExtract && isCurrentClip(m_downloadClip, m_currentClip)) {
        m_saveAfterExtract = false;
        showDownloadResult(downloadPath);
        return;
    }
    if (m_autoPlayAfterExtract) {
        m_autoPlayAfterExtract = false;
        m_audio->play();
    }
}

void MainWindow::onWaveformReady() {
    m_results->setClipWaveform(m_currentClip, m_audio->waveform(), m_audio->clipDurationSec());
}

void MainWindow::onWaveformPreloadExtracted(bool ok, QString error) {
    Q_UNUSED(error);
    const Clip clip = m_preloadingClip;
    m_preloadingClip = Clip{};
    if (ok && !clip.videoId.isEmpty()) {
        m_results->setClipWaveform(clip, m_waveformPreloader->waveform(),
                                   m_waveformPreloader->clipDurationSec());
        m_results->setClipDownloadPath(clip,
            prepareDragDownload(clip, m_waveformPreloader->wavPath()));
    }
    QTimer::singleShot(0, this, &MainWindow::startNextWaveformPreload);
}

void MainWindow::startNextWaveformPreload() {
    if (!m_preloadingClip.videoId.isEmpty()) return;
    if (m_nextWaveformPreload >= m_waveformPreloadQueue.size()) return;

    m_preloadingClip = m_waveformPreloadQueue.at(m_nextWaveformPreload++);
    m_waveformPreloader->extractClip(m_preloadingClip);
}

void MainWindow::requestDownload(sploink::Clip clip, const QString& sourcePath) {
    if (!sourcePath.isEmpty() && QFileInfo::exists(sourcePath)) {
        showDownloadResult(sourcePath);
        return;
    }

    if (isCurrentClip(m_currentClip, clip) && m_audio->isLoaded()) {
        const QString preparedPath = prepareDragDownload(clip, m_audio->wavPath());
        m_results->setClipDownloadPath(clip, preparedPath);
        showDownloadResult(preparedPath);
        return;
    }

    if (isCurrentClip(m_preloadingClip, clip)) {
        m_waveformPreloader->cancelExtraction();
        m_preloadingClip = Clip{};
        QTimer::singleShot(0, this, &MainWindow::startNextWaveformPreload);
    }

    m_currentClip = clip;
    m_downloadClip = clip;
    m_saveAfterExtract = true;
    m_autoPlayAfterExtract = false;
    m_results->setClipWaveform(clip, {}, clip.clipDuration());
    m_audio->extractClip(clip);
}

void MainWindow::showDownloadResult(const QString& sourcePath) {
    const QString destination = copyToDownloads(sourcePath);
    if (destination.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Download failed"),
            QStringLiteral("The clip could not be copied to the Downloads folder."));
        return;
    }
    QMessageBox::information(this, QStringLiteral("Clip saved"),
        QStringLiteral("Saved to:\n%1").arg(QDir::toNativeSeparators(destination)));
}

void MainWindow::onPlayPause() {
    if (!m_audio->isLoaded()) return;
    if (m_audio->isPlaying()) {
        m_audio->pause();
    } else {
        m_audio->play();
    }
}

void MainWindow::onSeek(double localSec) {
    m_audio->seek(localSec);
    m_results->setClipPlayhead(m_currentClip, localSec);
}

void MainWindow::onPosition(double localSec) {
    m_results->setClipPlayhead(m_currentClip, localSec);
}

void MainWindow::onPlaybackStarted() {
}

void MainWindow::onPlaybackEnded() {
    m_results->setClipPlayhead(m_currentClip, 0.0);
}

void MainWindow::onContextMenu(QPoint globalPos, double localSec) {
    if (m_audio->isLoaded()) {
        m_audio->seek(localSec);
        m_results->setClipPlayhead(m_currentClip, localSec);
    }

    auto* menu = new QMenu(this);
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background:#FFFFFF; border:1px solid #ECECEC; padding:6px; }"
        "QMenu::item { color:#111111; padding:6px 18px; border-radius:6px; }"
        "QMenu::item:selected { background:#F0F0F0; }"));
    QAction* playHere = menu->addAction(QStringLiteral("Play from here"));
    QAction* copyText  = menu->addAction(QStringLiteral("Copy quote"));
    QAction* copyUrl  = menu->addAction(QStringLiteral("Copy watch URL"));
    const QString openLabel = QStringLiteral("Open source");
    QAction* openBrowser = menu->addAction(openLabel);
    QAction* acted = menu->exec(globalPos);
    if (acted == playHere) {
        m_audio->seek(localSec);
        m_audio->play();
    } else if (acted == copyText) {
        QApplication::clipboard()->setText(m_currentClip.matchedText);
    } else if (acted == copyUrl) {
        QApplication::clipboard()->setText(m_currentClip.watchUrl());
    } else if (acted == openBrowser) {
        QDesktopServices::openUrl(QUrl(m_currentClip.watchUrl()));
    }
    menu->deleteLater();
}

void MainWindow::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) {
        if (m_audio->isPlaying()) {
            m_audio->pause();
            return;
        }
    }
    QMainWindow::keyPressEvent(e);
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (m_engineThread) {
        m_engine->cancel();
    }
    if (m_audio) m_audio->stop();
    e->accept();
}

void MainWindow::persistHistory() {
}

} // namespace sploink
