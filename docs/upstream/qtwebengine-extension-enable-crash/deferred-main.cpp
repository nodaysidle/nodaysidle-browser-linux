#include <QApplication>
#include <QWebEngineProfile>
#include <QWebEngineView>
#include <QWebEngineExtensionManager>
#include <QWebEngineExtensionInfo>
#include <QTimer>
#include <cstdio>
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    auto *profile = new QWebEngineProfile(QStringLiteral("miniw"), &app);
    auto *em = profile->extensionManager();
    QObject::connect(em, &QWebEngineExtensionManager::installFinished, em, [em](const QWebEngineExtensionInfo &i) {
        std::fprintf(stderr, "MINIW installed %s enabled=%d err=%s\n", qPrintable(i.name()), i.isEnabled(), qPrintable(i.error()));
        QTimer::singleShot(500, em, [em, i] { em->setExtensionEnabled(i, true); std::fprintf(stderr, "MINIW enable returned\n"); });
    });
    QWebEngineView view; view.setPage(new QWebEnginePage(profile, &view)); view.load(QUrl("about:blank")); view.show();
    QTimer::singleShot(3000, em, [em, p = QString(argv[1])] { em->installExtension(p); });
    return app.exec();
}
