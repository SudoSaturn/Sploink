#pragma once

#include <QDialog>
#include <QStringList>

class QWebEngineView;
class QWebEnginePage;
class QLabel;
class QVBoxLayout;

namespace sploink {

class YarnChallengeDialog : public QDialog {
    Q_OBJECT
public:
    explicit YarnChallengeDialog(const QString& query, QWidget* parent = nullptr);
    void showForInteraction();

signals:
    void interactionRequired();

private:
    void checkForVerifiedSearch(bool ok);
    void completeVerification();
    void deferInteraction();

    QString m_query;
    QWebEnginePage* m_page = nullptr;
    QWebEngineView* m_browser = nullptr;
    QVBoxLayout* m_layout = nullptr;
    QLabel* m_hint = nullptr;
    QStringList m_cookieParts;
    QString m_userAgent;
    bool m_verifiedSearchLoaded = false;
    bool m_verificationComplete = false;
    bool m_interactionRequired = false;
    bool m_interactionCheckScheduled = false;
};

} // namespace sploink
