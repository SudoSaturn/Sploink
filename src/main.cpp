#include "MainWindow.h"

#include <QApplication>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QLabel>
#include <QProgressBar>
#include <QStyleHints>
#include <QStyle>
#include <QVBoxLayout>
#include <QWidget>

int main(int argc, char* argv[]) {
    QApplication::setApplicationName(QStringLiteral("Sploink"));
    QApplication::setOrganizationName(QStringLiteral("Sploink"));
    QApplication::setApplicationDisplayName(QStringLiteral("Sploink"));

    QApplication app(argc, argv);
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/Icon.png")));

    QFont base(QStringLiteral("Inter"));
    if (base.exactMatch() == false) {
        base = QFont(QStringLiteral("Helvetica Neue"));
    }
    base.setPointSize(10);
    app.setFont(base);

    QWidget loading;
    loading.setWindowFlags(Qt::SplashScreen | Qt::FramelessWindowHint);
    loading.setFixedSize(360, 136);
    loading.setStyleSheet(QStringLiteral(
        "QWidget { background:#FFFFFF; border:1px solid #DDDDDD; }"
        "QLabel#title { color:#111111; font-size:22px; font-weight:600; border:0; }"
        "QLabel#detail { color:#777777; font-size:12px; border:0; }"
        "QProgressBar { border:0; background:#F1F1F1; height:4px; }"
        "QProgressBar::chunk { background:#111111; }"));
    auto* loadingLayout = new QVBoxLayout(&loading);
    loadingLayout->setContentsMargins(28, 26, 28, 24);
    loadingLayout->setSpacing(10);
    auto* loadingTitle = new QLabel(QStringLiteral("Sploink"), &loading);
    loadingTitle->setObjectName(QStringLiteral("title"));
    auto* loadingDetail = new QLabel(QStringLiteral("Preparing phrase sources"), &loading);
    loadingDetail->setObjectName(QStringLiteral("detail"));
    auto* loadingProgress = new QProgressBar(&loading);
    loadingProgress->setRange(0, 0);
    loadingProgress->setTextVisible(false);
    loadingLayout->addWidget(loadingTitle);
    loadingLayout->addWidget(loadingDetail);
    loadingLayout->addSpacing(4);
    loadingLayout->addWidget(loadingProgress);
    loading.show();

    sploink::MainWindow w;
    QObject::connect(&w, &sploink::MainWindow::startupReady, &w, [&loading, &w] {
        loading.close();
        w.show();
        w.activateWindow();
    });

    return app.exec();
}
