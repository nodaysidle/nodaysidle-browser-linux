#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

class Backend;
class QQmlComponent;
class QQmlEngine;
class QQuickWindow;

// Every browser window of this process: Main.qml made once per window from one component.
// Owns process-level state: MRU last-used window, closing/destroying non-last windows,
// multi-window session.json persistence, URL handoff routing, and window lookup.
class Windows : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject *lastUsed READ lastUsed NOTIFY lastUsedChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QVariantList roots READ roots NOTIFY countChanged)
    Q_PROPERTY(QObject *siteClearOwner READ siteClearOwner WRITE setSiteClearOwner NOTIFY siteClearOwnerChanged)

public:
    Windows(QQmlEngine *engine, Backend *backend, const QString &sessionPath, bool privateSession,
            QObject *parent = nullptr);
    ~Windows() override;

    // Restores every window from session.json (or one start-page window) and opens launchUrls
    // in the active window (or in a new window when openInNewWindow is true).
    bool startFromSession(const QStringList &launchUrls, bool openInNewWindow = false, bool webApp = false);
    Q_INVOKABLE QObject *openApp(const QString &url);

    // A new window with these addresses as tabs, or the start page.
    Q_INVOKABLE QObject *open(const QStringList &urls = {});
    // Routes a launch handoff: newWindow or empty urls -> new window; else tabs in lastUsed.
    Q_INVOKABLE void openUrls(const QStringList &urls, bool newWindow);
    // Maps a QQuickItem (WebEngineView) or popup Window back to its owning browser root.
    Q_INVOKABLE QObject *windowOf(QObject *item) const;
    // Raises the most-recently-used window with a tab on origin (or opens it in lastUsed).
    Q_INVOKABLE void focusTab(const QString &origin);
    // Writes all open windows into session.json atomically (no-op in private mode).
    Q_INVOKABLE void save();
    // Saves every window, then quits. Windows closed after this do not change the session.
    Q_INVOKABLE void quit();
    // Tabs open in all windows together.
    Q_INVOKABLE int tabCount() const;

    QObject *lastUsed() const;
    int count() const { return int(m_mru.size()); }
    QVariantList roots() const;
    QObject *siteClearOwner() const { return m_siteClearOwner.data(); }
    void setSiteClearOwner(QObject *owner);

signals:
    void lastUsedChanged();
    void countChanged();
    void siteClearOwnerChanged();

private:
    QObject *create(const QVariantMap &properties);
    void adopt(QQuickWindow *window);
    void onClosing(QQuickWindow *window);
    void forget(QQuickWindow *window);
    bool isBrowserWindow(QQuickWindow *w) const;

    QQmlEngine *m_engine;
    Backend *m_backend;
    QString m_sessionPath;
    bool m_privateSession = false;
    QQmlComponent *m_component = nullptr;
    // Most recently active first.
    QList<QPointer<QQuickWindow>> m_mru;
    QPointer<QObject> m_siteClearOwner;
    bool m_restorePending = false;
    bool m_quitting = false;
    // Fires once after a burst of closed windows to hand their freed heap back to the system.
    QTimer m_trimTimer;
};
