#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWebEngineProfile>
#include <QWebEngineExtensionManager>
#include <QWebEngineExtensionInfo>
#include <QTimer>
#include <QtWebEngineQuick>
#include <cstdio>
int main(int argc, char **argv) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    const QString mode = argv[1], ext = argv[2];
    auto *profile = new QQuickWebEngineProfile(&app);
    QWebEngineExtensionManager *em = nullptr;
    if (mode == "early") em = profile->extensionManager();
    if (mode == "persist" || mode == "early") { profile->setStorageName("mini"); profile->setOffTheRecord(false); }
    if (!em) em = profile->extensionManager();
    std::fprintf(stderr, "MINI otr=%d installPath=%s\n", profile->isOffTheRecord(), qPrintable(em->installPath()));
    QObject::connect(em, &QWebEngineExtensionManager::installFinished, em, [em](const QWebEngineExtensionInfo &i) {
        std::fprintf(stderr, "MINI installed %s enabled=%d err=%s\n", qPrintable(i.name()), i.isEnabled(), qPrintable(i.error()));
        em->setExtensionEnabled(i, true);
        std::fprintf(stderr, "MINI setExtensionEnabled returned\n");
        QTimer::singleShot(2000, em, [em] { for (auto &x : em->extensions()) std::fprintf(stderr, "MINI after %s enabled=%d\n", qPrintable(x.name()), x.isEnabled()); });
    });
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("appProfile", profile);
    engine.loadData("import QtQuick\nimport QtWebEngine\nWindow { visible: true; width: 400; height: 300; WebEngineView { anchors.fill: parent; profile: appProfile; url: 'about:blank' } }", QUrl("qrc:/x.qml"));
    QTimer::singleShot(3000, em, [em, ext] { em->installExtension(ext); });
    return app.exec();
}
