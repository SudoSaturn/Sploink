#pragma once

#include "Clip.h"

#include <QObject>
#include <QVector>
#include <QString>
#include <QElapsedTimer>
#include <QPointer>
#include <QUrl>

class QProcess;
class QTimer;
class QWebEngineDownloadRequest;
class QWebEnginePage;

namespace sploink {

class AudioEngine : public QObject {
    Q_OBJECT
public:
    explicit AudioEngine(QObject* parent = nullptr);
    ~AudioEngine() override;

    void setFfmpegPath(const QString& p);
    void setFfplayPath(const QString& p);

    void extractClip(const Clip& clip);
    void cancelExtraction();
    void play();
    void pause();
    void resume();
    void stop();
    void seek(double localSec);

    bool isPlaying() const;
    bool isPaused() const;
    bool isLoaded() const;
    double clipDurationSec() const;
    double currentPositionSec() const;
    QString wavPath() const;

    const QVector<float>& waveform() const { return m_peaks; }

public slots:
    void handleClipExtracted(const QString& wavPath, bool ok, const QString& error);

signals:
    void extracted(bool ok, QString error);
    void playbackPositionChanged(double localSec);
    void playbackEnded();
    void playbackStarted();
    void playbackPaused();
    void playbackResumed();
    void playbackStopped();
    void waveformReady();

private slots:
    void tick();

private:
    void extractFromStreamUrl(const QString& streamUrl, const QString& wavPath,
                              double startSec, double durationSec,
                              QString cookieHeader, QString userAgent,
                              quint64 generation);
    void downloadYarnMedia(const QString& mediaUrl, const QString& wavPath,
                           double startSec, double durationSec, quint64 generation);
    void handleYarnDownload(QWebEngineDownloadRequest* download);
    void cancelExtractionProcess();
    void disposeFfplay();
    void cleanupPlayback();
    bool loadWav(const QString& path);
    void extractWaveform(const QString& wavPath);
    bool spawnFfplay(const QString& path, double startSec);

    QString m_ffmpegPath;
    QString m_ffplayPath;

    QString m_wavPath;
    double m_clipDurationSec = 0.0;
    double m_sampleRate = 0.0;
    int    m_channels = 0;
    QVector<float> m_peaks;

    QProcess* m_extractor = nullptr;
    QProcess* m_ffplay = nullptr;
    QWebEnginePage* m_yarnDownloadPage = nullptr;
    QPointer<QWebEngineDownloadRequest> m_yarnDownload;
    QUrl m_yarnDownloadUrl;
    QString m_yarnDownloadPath;
    QString m_yarnWavPath;
    double m_yarnStartSec = 0.0;
    double m_yarnDurationSec = 0.0;
    quint64 m_yarnDownloadGeneration = 0;
    bool      m_playing = false;
    bool      m_paused = false;
    bool      m_loaded = false;

    QTimer*   m_tick = nullptr;
    QElapsedTimer m_playClock;
    double    m_playStartOffsetSec = 0.0;
    qint64    m_playedMsAccum = 0;
    qint64    m_lastTickMs = 0;
    quint64   m_extractionGeneration = 0;
};

} // namespace sploink
