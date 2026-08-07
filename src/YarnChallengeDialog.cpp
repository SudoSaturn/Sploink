#include "YarnChallengeDialog.h"

#include "YarnClient.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QNetworkCookie>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>

namespace sploink {

namespace {

constexpr int kAutomaticVerificationGraceMs = 6000;

} // namespace

YarnChallengeDialog::YarnChallengeDialog(const QString& query, QWidget* parent)
    : QDialog(parent)
    , m_query(query)
{
    setWindowTitle(QStringLiteral("Verify GetYarn"));
    resize(680, 520);
    setWindowModality(Qt::NonModal);

    m_layout = new QVBoxLayout(this);
    m_hint = new QLabel(
        QStringLiteral("Complete any Cloudflare check in this window. The search continues automatically "
                       "once GetYarn confirms the browser session."),
        this);
    m_hint->setWordWrap(true);
    m_layout->addWidget(m_hint);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_layout->addWidget(buttons);

    m_page = new QWebEnginePage(QWebEngineProfile::defaultProfile(), this);
    QWebEngineCookieStore* cookies = m_page->profile()->cookieStore();
    connect(cookies, &QWebEngineCookieStore::cookieAdded, this, [this](const QNetworkCookie& cookie) {
        if (!cookie.domain().contains(QStringLiteral("getyarn.io"))) return;
        const QString value = QString::fromLatin1(cookie.name() + '=' + cookie.value());
        if (!m_cookieParts.contains(value)) m_cookieParts.push_back(value);
        completeVerification();
    });
    cookies->loadAllCookies();
    connect(m_page, &QWebEnginePage::loadFinished, this, &YarnChallengeDialog::checkForVerifiedSearch);

    QUrl url(QStringLiteral("https://getyarn.io/yarn-find"));
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("text"), m_query);
    parameters.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
    url.setQuery(parameters);
    m_page->load(url);
}

void YarnChallengeDialog::showForInteraction() {
    if (!m_browser) {
        m_browser = new QWebEngineView(this);
        m_browser->setPage(m_page);
        m_layout->insertWidget(1, m_browser, 1);
    }
    show();
    raise();
    activateWindow();
}

void YarnChallengeDialog::checkForVerifiedSearch(bool ok) {
    if (!m_page) {
        reject();
        return;
    }
    if (!ok) {
        deferInteraction();
        return;
    }
    m_page->runJavaScript(
        QStringLiteral("document.querySelectorAll('a[href^=\"/yarn-clip/\"]').length"),
        [this](const QVariant& value) {
            if (value.toInt() < 1) {
                m_page->runJavaScript(
                    QStringLiteral("/just a moment|verifying you are human|attention required/i.test("
                                   "document.title + ' ' + document.body.innerText)"),
                    [this](const QVariant& challenge) {
                        if (challenge.toBool()) {
                            deferInteraction();
                        } else if (!challenge.toBool()) {
                            reject();
                        }
                    });
                return;
            }
            m_page->runJavaScript(QStringLiteral("navigator.userAgent"),
                                              [this](const QVariant& userAgent) {
                m_userAgent = userAgent.toString();
                m_verifiedSearchLoaded = true;
                completeVerification();
            });
        });
}

void YarnChallengeDialog::deferInteraction() {
    if (m_interactionRequired || m_interactionCheckScheduled || m_verificationComplete) return;
    m_interactionCheckScheduled = true;
    QTimer::singleShot(kAutomaticVerificationGraceMs, this, [this] {
        m_interactionCheckScheduled = false;
        if (m_interactionRequired || m_verificationComplete || !m_page) return;
        m_page->runJavaScript(
            QStringLiteral("/just a moment|verifying you are human|attention required/i.test("
                           "document.title + ' ' + document.body.innerText)"),
            [this](const QVariant& challenge) {
                if (m_verificationComplete) return;
                if (challenge.toBool()) {
                    m_interactionRequired = true;
                    emit interactionRequired();
                } else {
                    reject();
                }
            });
    });
}

void YarnChallengeDialog::completeVerification() {
    if (m_verificationComplete || !m_verifiedSearchLoaded || m_userAgent.isEmpty()) return;
    m_verificationComplete = true;
    YarnClient::setBrowserSession(m_cookieParts.join(QStringLiteral("; ")), m_userAgent);
    m_hint->setText(QStringLiteral("GetYarn verified. Continuing the search..."));
    QTimer::singleShot(0, this, &QDialog::accept);
}

} // namespace sploink
