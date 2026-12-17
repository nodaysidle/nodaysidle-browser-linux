#include "windows.h"
#include "backend.h"
#include "session.h"

#include <QCoreApplication>
#include <QFile>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariantMap>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

Windows::Windows(QQmlEngine *engine, Backend *backend, const QString &sessionPath, bool privateSession, QObject *parent)
    : QObject(parent), m_engine(engine), m_backend(backend), m_sessionPath(sessionPath), m_privateSession(privateSession) {
    // A closed window frees tens of MB (its scene graph, views and QML objects), but glibc keeps
    // freed heap pages resident while a live block sits above them, so without a trim the browser
    // process grew by about 30 MB per window opened and closed (plans/delusional/proof/06).
    m_trimTimer.setSingleShot(true);
    m_trimTimer.setInterval(1000);
    connect(&m_trimTimer, &QTimer::timeout, this, [] {
#if defined(__GLIBC__)
        malloc_trim(0);
#endif
    });
}

Windows::~Windows() {
    const auto windows = m_mru;
    m_mru.clear();
    for (const auto &window : windows)
        delete window.data();
}

bool Windows::startFromSession(const QStringList &launchUrls, bool openInNewWindow) {
    m_component = new QQmlComponent(m_engine, QUrl(QStringLiteral("qrc:/Main.qml")), QQmlComponent::PreferSynchronous, this);
    if (m_component->isError()) {
        qWarning("nodaysidle: %s", qPrintable(m_component->errorString()));
        return false;
    }

    Session::State state;
    if (!m_privateSession && !m_sessionPath.isEmpty()) {
        QFile f(m_sessionPath);
        if (f.open(QIODevice::ReadOnly))
            state = Session::decode(f.readAll());
    }

    if (state.windows.isEmpty()) {
        return create({{"initialTabs", QVariantList{}}, {"initialIndex", 0}, {"launchUrls", launchUrls}}) != nullptr;
    }

    // Create non-active windows first, then active window last so it starts at m_mru.first().
    QList<int> order;
    for (int i = 0; i < state.windows.size(); ++i)
        if (i != state.active)
            order.append(i);
    order.append(state.active);

    bool ok = false;
    for (int idx : order) {
        const Session::Window &w = state.windows.at(idx);
        QVariantList tabs;
        for (const QString &u : w.urls)
            tabs.append(u);
        QVariantMap props{
            {"initialTabs", tabs},
            {"initialIndex", w.index},
            {"launchUrls", (idx == state.active && !openInNewWindow) ? launchUrls : QStringList{}},
        };
        if (w.width >= 400)
            props["width"] = w.width;
        if (w.height >= 300)
            props["height"] = w.height;
        if (create(props))
            ok = true;
    }
    if (openInNewWindow)
        open(launchUrls);
    return ok;
}

QObject *Windows::open(const QStringList &urls) {
    return create({{"initialTabs", QVariantList{}}, {"initialIndex", 0}, {"launchUrls", urls}});
}

void Windows::openUrls(const QStringList &urls, bool newWindow) {
    if (newWindow || urls.isEmpty() || m_mru.isEmpty()) {
        open(urls);
        return;
    }
    QQuickWindow *target = m_mru.first().data();
    if (!target) {
        open(urls);
        return;
    }
    for (const QString &u : urls)
        QMetaObject::invokeMethod(target, "newTab", Q_ARG(QVariant, u));
    target->raise();
    target->requestActivate();
}

bool Windows::isBrowserWindow(QQuickWindow *w) const {
    if (!w)
        return false;
    for (const auto &entry : m_mru)
        if (entry.data() == w)
            return true;
    return false;
}

QObject *Windows::windowOf(QObject *item) const {
    if (!item)
        return nullptr;
    QQuickWindow *win = qobject_cast<QQuickWindow *>(item);
    if (!win) {
        if (auto *qi = qobject_cast<QQuickItem *>(item))
            win = qi->window();
    }
    while (win && !isBrowserWindow(win)) {
        win = qobject_cast<QQuickWindow *>(win->transientParent());
    }
    return win;
}

void Windows::focusTab(const QString &origin) {
    if (origin.isEmpty())
        return;
    for (const auto &entry : std::as_const(m_mru)) {
        QQuickWindow *win = entry.data();
        if (!win)
            continue;
        QVariant found;
        if (QMetaObject::invokeMethod(win, "selectTabByOrigin", Q_RETURN_ARG(QVariant, found), Q_ARG(QVariant, origin))
            && found.toBool()) {
            win->raise();
            win->requestActivate();
            return;
        }
    }
    if (auto *win = m_mru.isEmpty() ? nullptr : m_mru.first().data()) {
        QMetaObject::invokeMethod(win, "newTab", Q_ARG(QVariant, origin));
        win->raise();
        win->requestActivate();
    }
}

QObject *Windows::create(const QVariantMap &properties) {
    QObject *root = m_component->createWithInitialProperties(properties, m_engine->rootContext());
    auto *window = qobject_cast<QQuickWindow *>(root);
    if (!window) {
        qWarning("nodaysidle: a window could not be made: %s", qPrintable(m_component->errorString()));
        delete root;
        return nullptr;
    }
    QQmlEngine::setObjectOwnership(window, QQmlEngine::CppOwnership);
    adopt(window);
    return window;
}

void Windows::adopt(QQuickWindow *window) {
    m_mru.prepend(window);
    emit countChanged();
    emit lastUsedChanged();
    connect(window, &QWindow::activeChanged, this, [this, window] {
        if (!window->isActive() || (!m_mru.isEmpty() && m_mru.first() == window))
            return;
        m_mru.removeAll(window);
        m_mru.prepend(window);
        emit lastUsedChanged();
    });
    connect(window, &QQuickWindow::closing, this, [this, window] { onClosing(window); });
    connect(window, &QObject::destroyed, this, [this, window] {
        forget(window);
        m_trimTimer.start();
    });
}

void Windows::onClosing(QQuickWindow *window) {
    if (m_quitting)
        return;
    QQuickWindow *other = nullptr;
    for (const auto &w : std::as_const(m_mru)) {
        if (w && w != window) {
            other = w.data();
            break;
        }
    }
    if (!other) {
        save();
        return;
    }
    // Hand off any active downloads to the remaining window before tearing down.
    QVariant pendingDownloads;
    if (QMetaObject::invokeMethod(window, "takeActiveDownloads", Q_RETURN_ARG(QVariant, pendingDownloads))
        && pendingDownloads.toList().size() > 0) {
        QMetaObject::invokeMethod(other, "adoptDownloads", Q_ARG(QVariant, pendingDownloads));
    }
    QMetaObject::invokeMethod(window, "releaseWindow");
    if (m_siteClearOwner == window)
        setSiteClearOwner(nullptr);
    forget(window);
    save();
    window->deleteLater();
}

void Windows::forget(QQuickWindow *window) {
    const bool wasFirst = !m_mru.isEmpty() && m_mru.first() == window;
    if (m_mru.removeAll(window) == 0)
        return;
    emit countChanged();
    if (wasFirst)
        emit lastUsedChanged();
}

QObject *Windows::lastUsed() const {
    return m_mru.isEmpty() ? nullptr : m_mru.first().data();
}

QVariantList Windows::roots() const {
    QVariantList out;
    for (const auto &w : m_mru)
        if (w)
            out.append(QVariant::fromValue(static_cast<QObject *>(w.data())));
    return out;
}

void Windows::setSiteClearOwner(QObject *owner) {
    if (m_siteClearOwner == owner)
        return;
    m_siteClearOwner = owner;
    emit siteClearOwnerChanged();
}

void Windows::save() {
    if (m_privateSession || m_sessionPath.isEmpty())
        return;
    Session::State state;
    // Save in oldest-to-newest or MRU order, recording active=0 (m_mru.first()).
    for (const auto &entry : std::as_const(m_mru)) {
        QQuickWindow *window = entry.data();
        if (!window)
            continue;
        QVariant raw;
        if (!QMetaObject::invokeMethod(window, "sessionState", Q_RETURN_ARG(QVariant, raw)))
            continue;
        const QVariantMap map = raw.toMap();
        if (map.isEmpty())
            continue;
        Session::Window sw;
        for (const QVariant &v : map.value("urls").toList()) {
            const QString u = v.toString();
            if (!u.isEmpty())
                sw.urls.append(u);
        }
        if (sw.urls.isEmpty())
            continue;
        sw.index = map.value("index").toInt();
        sw.width = map.value("width").toInt();
        sw.height = map.value("height").toInt();
        state.windows.append(sw);
    }
    if (state.windows.isEmpty())
        return;
    state.active = 0;
    Session::save(m_sessionPath, state);
}

void Windows::quit() {
    save();
    m_quitting = true;
    QCoreApplication::quit();
}

int Windows::tabCount() const {
    int tabs = 0;
    for (const auto &window : m_mru) {
        QVariant count;
        if (window && QMetaObject::invokeMethod(window.data(), "tabCount", Q_RETURN_ARG(QVariant, count)))
            tabs += count.toInt();
    }
    return tabs;
}
