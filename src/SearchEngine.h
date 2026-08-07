#pragma once

#include "Clip.h"
#include "PlayphraseClient.h"
#include "YarnClient.h"

#include <QObject>
#include <QString>
#include <QVector>

#include <atomic>

namespace sploink {

class SearchEngine : public QObject {
    Q_OBJECT
public:
    explicit SearchEngine(QObject* parent = nullptr);
    ~SearchEngine() override;

    void setMaxResults(int n);

public slots:
    void start(const QString& query);
    void cancel();

signals:
    void clipFound(sploink::Clip clip);
    void progress(int current, int total);
    void sourceBlocked(QString source, QString message);
    void finished(int totalClips);
    void error(QString message);

private:
    int     m_maxResults = 12;
    std::atomic_bool m_cancelled{false};

    QVector<Clip> findPlayphraseClips(const QString& query);
    QVector<Clip> findYarnClips(const QString& query);
};

} // namespace sploink
