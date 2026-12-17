#pragma once

#include <QDBusConnection>
#include <QDBusPendingCall>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <deque>
#include <functional>

// Shows a page's web notifications on the desktop's org.freedesktop.Notifications service.
//
// Every bus call is asynchronous, so a missing or hung service never blocks the window. The
// page's words are never trusted as anything but text: the summary and body are plain text
// (the body is escaped when the service renders markup), the page's host is the first body
// line and is put there by the browser, and the app name, icon name and action key are
// constants. A page cannot make the service show a file path or run an action of its choice.
class Notifier : public QObject {
    Q_OBJECT
public:
    struct Content {
        QUrl origin;
        QString title;
        QString message;
        QString tag;
        QImage icon;
    };

    // What the page's notification object is told. Each one may be empty. `released` runs when
    // the notifier has finished with the object, whatever the reason, so its owner can free it.
    struct Hooks {
        std::function<void()> shown;
        std::function<void()> clicked;
        std::function<void()> closed;
        std::function<void()> released;
    };

    static constexpr const char *service = "org.freedesktop.Notifications";
    static constexpr const char *path = "/org/freedesktop/Notifications";
    static constexpr const char *appName = "nodaysidle";
    static constexpr const char *appIcon = "nodaysidle-browser";
    static constexpr const char *desktopEntry = "com.nodaysidle.Browser";

    // `bus` is the connection to use: the session bus in the browser, a private one in tests.
    Notifier(const QDBusConnection &bus, bool privateSession, QObject *parent = nullptr);

    void setTimeout(int milliseconds) { m_timeoutMs = milliseconds; }

    // Returns a token for pageClosed(). Never blocks.
    quint64 present(const Content &content, Hooks hooks);
    // The page closed or dropped its notification.
    void pageClosed(quint64 token);
    // Best effort at quit: the desktop's copies would otherwise outlive the window that answers them.
    void closeAll();

    // Text rules, public so they can be checked on their own.
    static QString plainText(const QString &text, int maxChars, bool keepNewlines);
    static QString hostLine(const QUrl &origin);
    static QImage boundedIcon(const QImage &icon);

signals:
    // The default action was used: the origin whose tab should be shown.
    void activated(const QString &origin);
    // No usable service: the caller shows the notification itself (a toast).
    void fallback(const QString &title, const QString &host);

private:
    struct Capabilities {
        bool body = false;
        bool bodyMarkup = false;
        bool actions = false;
    };
    enum class CapsState { Unknown, Fetching, Ready };
    enum class State { Queued, Sending, Live };

    struct Entry {
        Content content;
        Hooks hooks;
        QString key;
        State state = State::Queued;
        uint id = 0;
        uint replacesId = 0;
        // Replaced by a newer notification of the same origin and tag: it no longer reports
        // to the page, and the desktop's notification now belongs to the newer one.
        bool superseded = false;
        bool pageClosed = false;
    };

    void pump();
    void fetchCapabilities();
    void send(quint64 token);
    void onNotifyReply(quint64 token, const QDBusPendingCall &call);
    void failAll();
    void fail(quint64 token);
    Hooks detach(quint64 token);
    void end(quint64 token);
    void closeOnDesktop(uint id);
    void closeReplaced(const QString &key);
    void onServiceOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

    Q_SLOT void onActionInvoked(uint id, const QString &actionKey);
    Q_SLOT void onNotificationClosed(uint id, uint reason);

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    const bool m_private;
    int m_timeoutMs = 5000;
    Capabilities m_caps;
    CapsState m_capsState = CapsState::Unknown;
    // An answer to a capabilities question asked of a service that has since gone is ignored.
    int m_capsGeneration = 0;
    quint64 m_next = 0;
    quint64 m_inFlight = 0;
    QHash<quint64, Entry> m_entries;
    std::deque<quint64> m_queue;
    QHash<uint, quint64> m_byId;
    QHash<QString, quint64> m_latestByKey;
    QHash<QString, uint> m_idByKey;
};
