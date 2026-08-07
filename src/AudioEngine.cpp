#include "AudioEngine.h"

#include "AppPaths.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QWebEngineDownloadRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QtConcurrent>

#include <cmath>
#include <cstring>

namespace sploink {

namespace {

constexpr double kClipTailPadSec = 1.5;

struct WavBuffer {
    quint32 sampleRate;
    quint16 channels;
    quint16 bitsPerSample;
    quint64 dataOffset;
    quint64 dataSize;
};

bool parseWav(QIODevice& dev, WavBuffer& out) {
    QByteArray head = dev.read(12);
    if (head.size() < 12) return false;
    if (std::memcmp(head.constData(), "RIFF", 4) != 0) return false;
    if (std::memcmp(head.constData() + 8, "WAVE", 4) != 0) return false;

    quint64 pos = 12;
    out.sampleRate = 0;
    out.channels = 0;
    out.bitsPerSample = 0;
    out.dataOffset = 0;
    out.dataSize = 0;
    bool hasFormat = false, hasData = false;

    while (true) {
        dev.seek(pos);
        QByteArray chunkH = dev.read(8);
        if (chunkH.size() < 8) break;
        char id[4];
        std::memcpy(id, chunkH.constData(), 4);
        quint32 csize = quint32(quint8(chunkH[4]))
                      | (quint32(quint8(chunkH[5])) << 8)
                      | (quint32(quint8(chunkH[6])) << 16)
                      | (quint32(quint8(chunkH[7])) << 24);
        pos += 8;
        if (std::memcmp(id, "fmt ", 4) == 0) {
            QByteArray fmt = dev.read(csize);
            if (fmt.size() < 16) return false;
            quint16 audioFmt = quint16(quint8(fmt[1]) << 8) | quint8(fmt[0]);
            if (audioFmt != 1 && audioFmt != 0xFFFE) return false;
            out.channels  = quint16(quint8(fmt[3]) << 8) | quint8(fmt[2]);
            out.sampleRate = quint32(quint32(quint8(fmt[7])) << 24)
                           | (quint32(quint8(fmt[6])) << 16)
                           | (quint32(quint8(fmt[5])) << 8)
                           | quint32(quint8(fmt[4]));
            out.bitsPerSample = quint16(quint8(fmt[15]) << 8) | quint8(fmt[14]);
            hasFormat = true;
            pos += csize + (csize & 1);
        } else if (std::memcmp(id, "data", 4) == 0) {
            out.dataOffset = pos;
            out.dataSize = csize;
            hasData = true;
            pos += csize + (csize & 1);
        } else {
            pos += csize + (csize & 1);
        }
        if (hasFormat && hasData) break;
    }
    return hasFormat && hasData && out.bitsPerSample == 16 && out.channels > 0 && out.sampleRate > 0;
}

} // namespace

AudioEngine::AudioEngine(QObject* parent)
    : QObject(parent)
    , m_ffmpegPath(AppPaths::ffmpegPath())
    , m_ffplayPath(AppPaths::ffplayPath())
{
    m_tick = new QTimer(this);
    m_tick->setInterval(40);
    m_tick->setTimerType(Qt::PreciseTimer);
    connect(m_tick, &QTimer::timeout, this, &AudioEngine::tick);

    QWebEngineProfile* profile = QWebEngineProfile::defaultProfile();
    m_yarnDownloadPage = new QWebEnginePage(profile, this);
    connect(profile, &QWebEngineProfile::downloadRequested,
            this, &AudioEngine::handleYarnDownload);
}

AudioEngine::~AudioEngine() {
    ++m_extractionGeneration;
    cancelExtractionProcess();
    stop();
}

void AudioEngine::setFfmpegPath(const QString& p) { m_ffmpegPath = p; }
void AudioEngine::setFfplayPath(const QString& p) { m_ffplayPath = p; }

bool AudioEngine::isPlaying()  const { return m_playing; }
bool AudioEngine::isPaused()   const { return m_paused; }
bool AudioEngine::isLoaded()   const { return m_loaded; }
double AudioEngine::clipDurationSec() const { return m_clipDurationSec; }
QString AudioEngine::wavPath() const { return m_wavPath; }

void AudioEngine::extractClip(const Clip& clip) {
    const quint64 generation = ++m_extractionGeneration;
    cancelExtractionProcess();
    stop();
    m_loaded = false;
    m_peaks.clear();
    m_clipDurationSec = qMax(0.0, clip.clipDuration()) + kClipTailPadSec;
    m_playStartOffsetSec = 0.0;
    m_playedMsAccum = 0;
    m_lastTickMs = 0;
    m_playClock.invalidate();

    QString wavPath = AppPaths::tempClipPath(clip.videoId, clip.startSec, clip.endSec);

    if (QFileInfo::exists(wavPath) && loadWav(wavPath)) {
        m_wavPath = wavPath;
        m_loaded = true;
        extractWaveform(wavPath);
        emit extracted(true, QString());
        emit waveformReady();
        return;
    }

    if (m_ffmpegPath.isEmpty() || !QFileInfo(m_ffmpegPath).exists()) {
        emit extracted(false, QStringLiteral("ffmpeg was not found on PATH."));
        return;
    }

    auto* resolver = new QFutureWatcher<QPair<QString, QString>>(this);
    connect(resolver, &QFutureWatcher<QPair<QString, QString>>::finished, this,
            [this, resolver, wavPath, clip, generation] {
        const QPair<QString, QString> result = resolver->result();
        resolver->deleteLater();
        if (generation != m_extractionGeneration) return;
        if (result.first.isEmpty()) {
            emit extracted(false, result.second.isEmpty()
                ? QStringLiteral("Could not resolve a playable audio stream.")
                : result.second);
            return;
        }
        const double extractionDuration = qMax(0.0, clip.clipDuration()) + kClipTailPadSec;
        if (clip.channel == QStringLiteral("YARN")) {
            downloadYarnMedia(result.first, wavPath, clip.startSec, extractionDuration, generation);
        } else {
            extractFromStreamUrl(result.first, wavPath, clip.startSec, extractionDuration,
                                 clip.mediaCookie, clip.mediaUserAgent, generation);
        }
    });
    resolver->setFuture(QtConcurrent::run([mediaUrl = clip.mediaUrl] {
        if (mediaUrl.isEmpty()) {
            return qMakePair(QString(), QStringLiteral("This clip has no playable source URL."));
        }
        return qMakePair(mediaUrl, QString());
    }));
}

void AudioEngine::cancelExtraction() {
    ++m_extractionGeneration;
    cancelExtractionProcess();
    if (m_yarnDownload) m_yarnDownload->cancel();
    m_loaded = false;
    m_peaks.clear();
}

void AudioEngine::downloadYarnMedia(const QString& mediaUrl, const QString& wavPath,
                                    double startSec, double durationSec, quint64 generation) {
    if (generation != m_extractionGeneration || !m_yarnDownloadPage) return;
    if (m_yarnDownload) m_yarnDownload->cancel();

    const QFileInfo wavInfo(wavPath);
    m_yarnDownloadUrl = QUrl(mediaUrl);
    m_yarnDownloadPath = wavInfo.dir().filePath(
        QStringLiteral("source_%1.mp4").arg(generation));
    m_yarnWavPath = wavPath;
    m_yarnStartSec = startSec;
    m_yarnDurationSec = durationSec;
    m_yarnDownloadGeneration = generation;
    QFile::remove(m_yarnDownloadPath);
    m_yarnDownloadPage->download(m_yarnDownloadUrl, QFileInfo(m_yarnDownloadPath).fileName());
}

void AudioEngine::handleYarnDownload(QWebEngineDownloadRequest* download) {
    if (!download || download->page() != m_yarnDownloadPage
        || download->url() != m_yarnDownloadUrl) {
        return;
    }

    download->setDownloadDirectory(QFileInfo(m_yarnDownloadPath).absolutePath());
    download->setDownloadFileName(QFileInfo(m_yarnDownloadPath).fileName());
    m_yarnDownload = download;
    connect(download, &QWebEngineDownloadRequest::stateChanged, this,
            [this, download](QWebEngineDownloadRequest::DownloadState state) {
        if (download != m_yarnDownload) return;
        if (state == QWebEngineDownloadRequest::DownloadCompleted) {
            const QString mediaPath = m_yarnDownloadPath;
            const QString wavPath = m_yarnWavPath;
            const double startSec = m_yarnStartSec;
            const double durationSec = m_yarnDurationSec;
            const quint64 generation = m_yarnDownloadGeneration;
            m_yarnDownload = nullptr;
            if (generation == m_extractionGeneration && QFileInfo::exists(mediaPath)) {
                extractFromStreamUrl(mediaPath, wavPath, startSec, durationSec, {}, {}, generation);
            } else if (generation == m_extractionGeneration) {
                emit extracted(false, QStringLiteral("GetYarn media download did not produce a file."));
            }
        } else if (state == QWebEngineDownloadRequest::DownloadCancelled
                   || state == QWebEngineDownloadRequest::DownloadInterrupted) {
            const QString reason = download->interruptReasonString();
            const quint64 generation = m_yarnDownloadGeneration;
            m_yarnDownload = nullptr;
            if (generation == m_extractionGeneration) {
                emit extracted(false, reason.isEmpty()
                    ? QStringLiteral("GetYarn media download failed.")
                    : QStringLiteral("GetYarn media download failed: %1").arg(reason));
            }
        }
    });
    download->accept();
}

void AudioEngine::extractFromStreamUrl(const QString& streamUrl, const QString& wavPath,
                                       double startSec, double durationSec,
                                       QString cookieHeader, QString userAgent,
                                       quint64 generation) {
    if (generation != m_extractionGeneration) return;
    cancelExtractionProcess();

    QStringList args;
    args << QStringLiteral("-y");
    args << QStringLiteral("-ss") << QString::number(startSec, 'f', 3);
    if (!userAgent.isEmpty()) args << QStringLiteral("-user_agent") << userAgent;
    if (!cookieHeader.isEmpty()) {
        args << QStringLiteral("-headers")
             << QStringLiteral("Cookie: %1\r\nReferer: https://getyarn.io/\r\n").arg(cookieHeader);
    }
    args << QStringLiteral("-i") << streamUrl;
    args << QStringLiteral("-t") << QString::number(durationSec, 'f', 3);
    args << QStringLiteral("-ac") << QStringLiteral("1");
    args << QStringLiteral("-ar") << QStringLiteral("22050");
    args << QStringLiteral("-c:a") << QStringLiteral("pcm_s16le");
    args << QStringLiteral("-f") << QStringLiteral("wav");
    args << wavPath;

    QProcess* process = new QProcess(this);
    m_extractor = process;
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setProgram(m_ffmpegPath);
    process->setArguments(args);
    QString capturedWavPath = wavPath;
    connect(process, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, [this, process, capturedWavPath, generation](int, QProcess::ExitStatus) {
        const QByteArray log = process->readAllStandardOutput();
        const bool isCurrent = m_extractor == process;
        if (isCurrent) m_extractor = nullptr;
        process->deleteLater();
        if (!isCurrent || generation != m_extractionGeneration) return;
        if (!QFileInfo::exists(capturedWavPath) || !loadWav(capturedWavPath)) {
            qWarning().noquote() << "ffmpeg audio extraction failed:" << QString::fromUtf8(log).trimmed();
            emit extracted(false, QStringLiteral("Could not convert this clip to audio."));
            return;
        }
        m_wavPath = capturedWavPath;
        m_loaded = true;
        extractWaveform(capturedWavPath);
        emit extracted(true, QString());
        emit waveformReady();
    });
    connect(process, &QProcess::errorOccurred, this,
            [this, process, generation](QProcess::ProcessError processError) {
        if (processError != QProcess::FailedToStart || m_extractor != process) return;
        const QString error = process->errorString();
        m_extractor = nullptr;
        disconnect(process, nullptr, this, nullptr);
        process->deleteLater();
        if (generation == m_extractionGeneration)
            emit extracted(false, QStringLiteral("ffmpeg could not start: %1").arg(error));
    });
    process->start();
    const QPointer<QProcess> guardedProcess(process);
    QTimer::singleShot(45000, this, [this, guardedProcess, generation] {
        QProcess* current = guardedProcess.data();
        if (!current || m_extractor != current) return;
        m_extractor = nullptr;
        disconnect(current, nullptr, this, nullptr);
        if (current->state() != QProcess::NotRunning) {
            current->kill();
            current->waitForFinished(800);
        }
        current->deleteLater();
        if (generation == m_extractionGeneration)
            emit extracted(false, QStringLiteral("Audio extraction timed out."));
    });
}

void AudioEngine::handleClipExtracted(const QString&, bool, const QString&) {}

bool AudioEngine::loadWav(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    WavBuffer wb;
    if (!parseWav(f, wb)) return false;
    f.close();
    m_sampleRate = wb.sampleRate;
    m_channels   = wb.channels;
    int bytesPerSample = wb.bitsPerSample / 8;
    int bytesPerFrame = bytesPerSample * wb.channels;
    m_clipDurationSec = (bytesPerFrame > 0 && wb.dataSize > 0)
        ? double(wb.dataSize) / double(wb.sampleRate * bytesPerFrame)
        : 0.0;
    return true;
}

void AudioEngine::extractWaveform(const QString& path) {
    m_peaks.clear();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    WavBuffer wb;
    if (!parseWav(f, wb)) { f.close(); return; }
    if (!f.seek(wb.dataOffset)) { f.close(); return; }

    const int channels = qMax<quint16>(1, wb.channels);
    const int bytesPerSample = 2;
    const int framesInFile = int(wb.dataSize / (quint64(bytesPerSample) * channels));
    if (framesInFile <= 0) { f.close(); return; }

    const int targetPeaks = 280;
    const int framesPerPeak = qMax(1, framesInFile / targetPeaks);
    const int bytesPerPeak = framesPerPeak * bytesPerSample * channels;

    QByteArray raw = f.readAll();
    f.close();
    const qint8* bytes = reinterpret_cast<const qint8*>(raw.constData());
    const int totalBytes = raw.size();
    const int nPeaks = totalBytes / bytesPerPeak;
    m_peaks.reserve(nPeaks + 1);

    for (int w = 0; w < nPeaks; ++w) {
        int base = w * bytesPerPeak;
        qint16 maxAbs = 0;
        const int end = base + bytesPerPeak;
        for (int i = base; i + 1 < end && i + 1 < totalBytes; i += bytesPerSample * channels) {
            const quint8 lo = quint8(bytes[i]);
            const quint8 hi = quint8(bytes[i + 1]);
            qint16 s = qint16(short(quint16(quint16(hi) << 8) | lo));
            qint16 absS = (s < 0) ? qint16(-s) : s;
            if (absS > maxAbs) maxAbs = absS;
        }
        m_peaks.push_back(float(maxAbs) / 32768.0f);
    }
    if (m_peaks.isEmpty()) m_peaks.push_back(0.0f);
}

bool AudioEngine::spawnFfplay(const QString& path, double startSec) {
    if (m_ffplayPath.isEmpty()) {
        m_ffplayPath = AppPaths::ffplayPath();
        if (m_ffplayPath.isEmpty()) return false;
    }
    cleanupPlayback();
    QProcess* player = new QProcess(this);
    m_ffplay = player;
    player->setProcessChannelMode(QProcess::MergedChannels);
    player->setProgram(m_ffplayPath);
    QStringList args;
    args << QStringLiteral("-nodisp");
    args << QStringLiteral("-autoexit");
    args << QStringLiteral("-loglevel") << QStringLiteral("error");
    args << QStringLiteral("-nostats");
    if (startSec > 0.0) {
        args << QStringLiteral("-ss") << QString::number(startSec, 'f', 3);
    }
    args << QStringLiteral("-i") << path;
    player->setArguments(args);
    connect(player, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, [this, player](int, QProcess::ExitStatus) {
        const bool isCurrent = m_ffplay == player;
        if (isCurrent) m_ffplay = nullptr;
        player->deleteLater();
        if (isCurrent && m_playing) {
            m_playing = false;
            m_paused = false;
            if (m_tick) m_tick->stop();
            emit playbackEnded();
        }
    });
    player->start();
    if (!player->waitForStarted(2000)) {
        cleanupPlayback();
        return false;
    }
    m_playStartOffsetSec = startSec;
    m_playedMsAccum = 0;
    m_playClock.start();
    m_lastTickMs = m_playClock.elapsed();
    return true;
}

void AudioEngine::play() {
    if (!m_loaded) return;
    if (m_playing) return;
    if (m_paused) {
        resume();
        return;
    }
    double from = m_playStartOffsetSec + m_playedMsAccum / 1000.0;
    if (from >= m_clipDurationSec - 0.05) from = 0.0;
    if (spawnFfplay(m_wavPath, from)) {
        m_playing = true;
        m_paused = false;
        m_tick->start();
        emit playbackStarted();
    }
}

void AudioEngine::pause() {
    if (!m_playing) return;
    qint64 cur = m_playClock.elapsed();
    m_playedMsAccum += qMax<qint64>(0, cur - m_lastTickMs);
    m_lastTickMs = cur;
    disposeFfplay();
    m_playing = false;
    m_paused = true;
    m_tick->stop();
    emit playbackPaused();
}

void AudioEngine::resume() {
    if (!m_loaded) return;
    if (m_playing) return;
    double from = m_playStartOffsetSec + m_playedMsAccum / 1000.0;
    if (from >= m_clipDurationSec - 0.05) from = 0.0;
    if (spawnFfplay(m_wavPath, from)) {
        m_playing = true;
        m_paused = false;
        m_tick->start();
        m_paused = false;
        emit playbackResumed();
    }
}

void AudioEngine::stop() {
    cleanupPlayback();
}

void AudioEngine::seek(double localSec) {
    if (!m_loaded) return;
    localSec = qBound(0.0, localSec, qMax(0.0, m_clipDurationSec));
    bool wasPlaying = m_playing || m_paused;
    cleanupPlayback();
    if (wasPlaying) {
        if (spawnFfplay(m_wavPath, localSec)) {
            m_playing = true;
            m_paused = false;
            m_tick->start();
            emit playbackResumed();
        }
    } else {
        m_playStartOffsetSec = localSec;
        m_playedMsAccum = 0;
        if (!m_playClock.isValid()) m_playClock.start();
        m_lastTickMs = m_playClock.elapsed();
        emit playbackPositionChanged(localSec);
    }
}

void AudioEngine::cleanupPlayback() {
    disposeFfplay();
    if (m_tick) m_tick->stop();
    bool wasActive = m_playing || m_paused;
    m_playing = false;
    m_paused = false;
    if (wasActive) emit playbackStopped();
}

void AudioEngine::cancelExtractionProcess() {
    QProcess* process = m_extractor;
    m_extractor = nullptr;
    if (!process) return;
    disconnect(process, nullptr, this, nullptr);
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(800);
    }
    process->deleteLater();
}

void AudioEngine::disposeFfplay() {
    QProcess* player = m_ffplay;
    m_ffplay = nullptr;
    if (!player) return;
    disconnect(player, nullptr, this, nullptr);
    if (player->state() != QProcess::NotRunning) {
        player->kill();
        player->waitForFinished(800);
    }
    player->deleteLater();
}

double AudioEngine::currentPositionSec() const {
    if (!m_playClock.isValid()) return m_playStartOffsetSec;
    qint64 now = m_playClock.elapsed();
    return m_playStartOffsetSec + (m_playedMsAccum + qMax<qint64>(0, now - m_lastTickMs)) / 1000.0;
}

void AudioEngine::tick() {
    qint64 now = m_playClock.elapsed();
    qint64 delta = now - m_lastTickMs;
    m_lastTickMs = now;
    m_playedMsAccum += qMax<qint64>(0, delta);
    double pos = m_playStartOffsetSec + m_playedMsAccum / 1000.0;
    if (pos >= m_clipDurationSec) {
        pos = m_clipDurationSec;
        emit playbackPositionChanged(pos);
        m_playing = false;
        m_paused = false;
        m_tick->stop();
        disposeFfplay();
        emit playbackEnded();
        return;
    }
    emit playbackPositionChanged(pos);
}

} // namespace sploink
