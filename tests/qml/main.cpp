// Runs the tst_*.qml files in this folder with the same `theme` the app gives its QML, so the
// components under test load from src/ unchanged. Uses a fixture theme, not the desktop's.
#include "theme.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QtQuickTest>

class Setup : public QObject {
    Q_OBJECT

public slots:
    void qmlEngineAvailable(QQmlEngine *engine) {
        m_theme = new Theme(QString::fromUtf8(NDS_TESTS_DIR) + "/themes/alias-dark", engine);
        engine->rootContext()->setContextProperty("theme", m_theme);
    }

private:
    Theme *m_theme = nullptr;
};

QUICK_TEST_MAIN_WITH_SETUP(nds_qml, Setup)

#include "main.moc"
