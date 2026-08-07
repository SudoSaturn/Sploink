#pragma once

#include "AudioEngine.h"
#include "Clip.h"
#include "SearchEngine.h"

#include <QMainWindow>
#include <QString>
#include <QVector>

class QLineEdit;
class QPushButton;
class QListWidget;
class QLabel;
class QStatusBar;
class QProgressBar;

namespace sploink {

class ResultListWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

signals:
    void startupReady();

protected:
    void keyPressEvent(QKeyEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

private slots:
    void onSearch();
    void onCancel();
    void onClipActivated(sploink::Clip clip);
    void onClipFound(sploink::Clip clip);
    void onSearchFinished(int total);
    void onSearchError(QString msg);
    void onSearchProgress(int current, int total);
    void onSourceBlocked(QString source, QString message);
    void onPlayPause();
    void onSeek(double localSec);
    void onPosition(double localSec);
    void onPlaybackEnded();
    void onPlaybackStarted();
    void onClipExtracted(bool ok, QString error);
    void onWaveformReady();
    void onWaveformPreloadExtracted(bool ok, QString error);

    void onContextMenu(QPoint globalPos, double localSec);

private:
    void setupUi();
    void buildThemeStyle();
    void persistHistory();
    void startYarnVerificationProbe();
    void startNextWaveformPreload();
    void requestDownload(sploink::Clip clip, const QString& sourcePath);
    void showDownloadResult(const QString& sourcePath);

private:
    QLineEdit*       m_searchField = nullptr;
    QPushButton*     m_searchButton = nullptr;
    QPushButton*     m_cancelButton = nullptr;
    ResultListWidget* m_results = nullptr;
    QLabel*          m_sectionTitle = nullptr;
    QLabel*          m_emptyHint = nullptr;
    QProgressBar*    m_progressBar = nullptr;

    SearchEngine*    m_engine = nullptr;
    QThread*         m_engineThread = nullptr;
    AudioEngine*     m_audio = nullptr;
    AudioEngine*     m_waveformPreloader = nullptr;
    QString          m_activeQuery;
    bool             m_autoPlayAfterExtract = false;
    bool             m_retrySearchAfterChallenge = false;
    bool             m_searchInProgress = false;
    bool             m_challengeVisible = false;
    bool             m_yarnSearchWaitingForVerification = false;
    bool             m_startupReady = false;
    QVector<Clip>    m_pendingClips;
    QVector<Clip>    m_waveformPreloadQueue;
    int              m_nextWaveformPreload = 0;
    bool             m_saveAfterExtract = false;
    sploink::Clip     m_preloadingClip;
    sploink::Clip     m_downloadClip;
    sploink::Clip     m_currentClip;
};

} // namespace sploink
