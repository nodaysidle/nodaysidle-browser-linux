#include "notifier.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <algorithm>

namespace {

constexpr int maxTitleChars = 100;
constexpr int maxBodyChars = 500;
constexpr int maxHostChars = 80;
constexpr int maxIconSide = 128;
constexpr const char *iface = "org.freedesktop.Notifications";

bool isBidiControl(ushort u) {
    return u == 0x061C || u == 0x200E || u == 0x200F || (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069);
}

// The service is not there, or did not answer in time: nothing more will come of waiting.
bool isUnreachable(QDBusError::ErrorType type) {
    switch (type) {
    case QDBusError::ServiceUnknown:
    case QDBusError::NoReply:
    case QDBusError::NoServer:
    case QDBusError::Disconnected:
    case QDBusError::Timeout:
    case QDBusError::TimedOut:
        return true;
    default:
        return false;
    }
}

QDBusMessage call(const char *member) {
    return QDBusMessage::createMethodCall(QString::fromLatin1(Notifier::service), QString::fromLatin1(Notifier::path),
                                          QString::fromLatin1(iface), QString::fromLatin1(member));
}

}  // namespace

Notifier::Notifier(const QDBusConnection &bus, bool privateSession, QObject *parent)
    : QObject(parent), m_bus(bus),
      m_watcher(QString::fromLatin1(service), bus, QDBusServiceWatcher::WatchForOwnerChange, this),
      m_private(privateSession) {
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Notifier::onServiceOwnerChanged);
    m_bus.connect(QString::fromLatin1(service), QString::fromLatin1(path), QString::fromLatin1(iface),
                  QStringLiteral("ActionInvoked"), this, SLOT(onActionInvoked(uint,QString)));
    m_bus.connect(QString::fromLatin1(service), QString::fromLatin1(path), QString::fromLatin1(iface),
                  QStringLiteral("NotificationClosed"), this, SLOT(onNotificationClosed(uint,uint)));
}

QString Notifier::plainText(const QString &text, int maxChars, bool keepNewlines) {
    QString out;
    out.reserve(qMin<qsizetype>(text.size(), qsizetype(maxChars) * 2));
    // Reading stops once a character that is not a space lands past maxChars: the kept part can no
    // longer change, so a page's title of any length costs no more than a short one. Spaces at the
    // start, or past maxChars, are never kept, so they are not added.
    const auto add = [&](QChar c) {
        if (c.isSpace() && (out.isEmpty() || out.size() > maxChars))
            return false;
        out += c;
        return !c.isSpace() && out.size() > maxChars;
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        QChar ch = text.at(i);
        const ushort u = ch.unicode();
        if (isBidiControl(u))
            continue;
        if (u == '\r') {
            if (i + 1 < text.size() && text.at(i + 1) == '\n')
                continue;
            ch = QLatin1Char('\n');
        } else if (u == 0x2028 || u == 0x2029) {
            ch = QLatin1Char('\n');
        }
        bool known = false;
        if (ch == QLatin1Char('\n')) {
            if (!keepNewlines)
                known = add(QLatin1Char(' '));
            else if (!out.endsWith(QStringLiteral("\n\n")))
                known = add(ch);
        } else if (ch.category() == QChar::Other_Control) {
            known = add(QLatin1Char(' '));
        } else {
            known = add(ch);
        }
        if (known)
            break;
    }
    out = out.trimmed();
    if (out.size() > maxChars) {
        qsizetype cut = maxChars;
        if (out.at(cut - 1).isHighSurrogate())
            --cut;
        out = out.left(cut);
        while (!out.isEmpty() && out.at(out.size() - 1).isSpace())
            out.chop(1);
        out += QChar(0x2026);
    }
    return out;
}

QString Notifier::hostLine(const QUrl &origin) {
    QString host = origin.host();
    if (host.contains(QLatin1Char(':'))) {
        host = QLatin1Char('[') + host + QLatin1Char(']');
    } else {
        // Punycode, so a look-alike in another script never reads as the site it imitates.
        const QString ace = QString::fromLatin1(QUrl::toAce(host));
        host = ace.isEmpty() ? origin.host(QUrl::FullyEncoded) : ace;
    }
    if (host.isEmpty())
        return plainText(origin.toString(QUrl::RemoveUserInfo | QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment), maxHostChars, false);
    const int port = origin.port();
    const int standard = origin.scheme() == QLatin1String("https") ? 443 : origin.scheme() == QLatin1String("http") ? 80 : -1;
    if (port != -1 && port != standard)
        host += QLatin1Char(':') + QString::number(port);
    // The end of a host names the site, so a long one loses its start.
    if (host.size() > maxHostChars)
        host = QChar(0x2026) + host.right(maxHostChars - 1);
    return host;
}

QImage Notifier::boundedIcon(const QImage &icon) {
    if (icon.isNull() || icon.width() <= 0 || icon.height() <= 0)
        return {};
    QImage out = icon;
    if (out.width() > maxIconSide || out.height() > maxIconSide)
        out = out.scaled(maxIconSide, maxIconSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return out.convertToFormat(QImage::Format_RGBA8888);
}

quint64 Notifier::present(const Content &content, Hooks hooks) {
    const quint64 token = ++m_next;
    Entry entry;
    entry.content = content;
    entry.content.title = plainText(content.title, maxTitleChars, false);
    entry.content.message = plainText(content.message, maxBodyChars, true);
    entry.hooks = std::move(hooks);
    if (!content.tag.isEmpty()) {
        entry.key = content.origin.toString(QUrl::FullyEncoded | QUrl::RemoveUserInfo | QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment)
                    + QLatin1Char('\n') + content.tag;
    }

    bool queued = false;
    if (!entry.key.isEmpty()) {
        const quint64 previous = m_latestByKey.value(entry.key, 0);
        if (previous != 0) {
            Entry &old = m_entries[previous];
            if (old.state == State::Queued) {
                // Never sent: the newer one simply takes its place.
                std::replace(m_queue.begin(), m_queue.end(), previous, token);
                queued = true;
                end(previous);
            } else {
                // On the desktop or on its way: the new one replaces it there, and the page's
                // old object hears nothing more.
                old.superseded = true;
                old.hooks = Hooks{{}, {}, {}, old.hooks.released};
            }
        }
        m_latestByKey[entry.key] = token;
    }
    m_entries.insert(token, entry);
    if (!queued)
        m_queue.push_back(token);
    pump();
    return token;
}

void Notifier::pump() {
    if (m_inFlight != 0 || m_queue.empty())
        return;
    if (m_capsState == CapsState::Unknown) {
        fetchCapabilities();
        return;
    }
    if (m_capsState == CapsState::Fetching)
        return;
    const quint64 token = m_queue.front();
    m_queue.pop_front();
    send(token);
}

void Notifier::fetchCapabilities() {
    m_capsState = CapsState::Fetching;
    const int generation = m_capsGeneration;
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call("GetCapabilities"), m_timeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_capsGeneration)
            return;
        const QDBusPendingReply<QStringList> reply = *watcher;
        if (reply.isError()) {
            failAll();
            return;
        }
        const QStringList caps = reply.value();
        m_caps.body = caps.contains(QLatin1String("body"));
        m_caps.bodyMarkup = caps.contains(QLatin1String("body-markup"));
        m_caps.actions = caps.contains(QLatin1String("actions"));
        m_capsState = CapsState::Ready;
        pump();
    });
}

void Notifier::send(quint64 token) {
    Entry &entry = m_entries[token];
    entry.state = State::Sending;
    m_inFlight = token;
    entry.replacesId = entry.key.isEmpty() ? 0 : m_idByKey.value(entry.key, 0);

    const QString host = hostLine(entry.content.origin);
    const QString title = entry.content.title;
    QString summary = title.isEmpty() ? host : title;
    QString body;
    if (!m_caps.body) {
        // No body to put the host in, so it leads the summary instead: still the browser's words first.
        summary = title.isEmpty() ? host : host + QStringLiteral(": ") + title;
    } else if (m_caps.bodyMarkup) {
        body = host.toHtmlEscaped();
        if (!entry.content.message.isEmpty())
            body += QLatin1Char('\n') + entry.content.message.toHtmlEscaped();
    } else {
        body = host;
        if (!entry.content.message.isEmpty())
            body += QLatin1Char('\n') + entry.content.message;
    }

    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), QString::fromLatin1(desktopEntry));
    if (m_private)
        hints.insert(QStringLiteral("transient"), true);
    const QImage icon = boundedIcon(entry.content.icon);
    if (!icon.isNull()) {
        QDBusArgument image;
        image.beginStructure();
        image << icon.width() << icon.height() << static_cast<int>(icon.bytesPerLine()) << true << 8 << 4
              << QByteArray(reinterpret_cast<const char *>(icon.constBits()), icon.sizeInBytes());
        image.endStructure();
        hints.insert(QStringLiteral("image-data"), QVariant::fromValue(image));
    }
    const QStringList actions = m_caps.actions ? QStringList{QStringLiteral("default"), QStringLiteral("Open")} : QStringList();

    QDBusMessage message = call("Notify");
    message << QString::fromLatin1(appName) << entry.replacesId << QString::fromLatin1(appIcon) << summary << body << actions
            << hints << -1;
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, m_timeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, token] {
        watcher->deleteLater();
        onNotifyReply(token, *watcher);
    });
}

void Notifier::onNotifyReply(quint64 token, const QDBusPendingCall &pending) {
    m_inFlight = 0;
    const auto it = m_entries.find(token);
    if (it == m_entries.end()) {
        pump();
        return;
    }
    const QDBusPendingReply<uint> reply = pending;
    if (reply.isError()) {
        const bool unreachable = isUnreachable(reply.error().type());
        const bool wasClosed = it->pageClosed && !it->superseded;
        const QString key = it->key;
        fail(token);
        if (wasClosed && !unreachable && !key.isEmpty())
            closeReplaced(key);
        if (unreachable)
            failAll();
        pump();
        return;
    }
    const uint id = reply.value();
    const uint replaced = it->replacesId;
    if (replaced != 0) {
        const quint64 old = m_byId.value(replaced, 0);
        if (old != 0 && old != token)
            end(old);
    }
    if (it->pageClosed) {
        closeOnDesktop(id);
        end(token);
        pump();
        return;
    }
    it->state = State::Live;
    it->id = id;
    m_byId.insert(id, token);
    if (!it->key.isEmpty())
        m_idByKey.insert(it->key, id);
    const auto shown = it->superseded ? std::function<void()>() : it->hooks.shown;
    if (shown)
        shown();
    pump();
}

Notifier::Hooks Notifier::detach(quint64 token) {
    const auto it = m_entries.find(token);
    if (it == m_entries.end())
        return {};
    const Entry entry = *it;
    m_entries.erase(it);
    if (entry.id != 0 && m_byId.value(entry.id, 0) == token)
        m_byId.remove(entry.id);
    if (!entry.key.isEmpty()) {
        if (m_latestByKey.value(entry.key, 0) == token)
            m_latestByKey.remove(entry.key);
        if (entry.id != 0 && m_idByKey.value(entry.key, 0) == entry.id)
            m_idByKey.remove(entry.key);
    }
    return entry.hooks;
}

void Notifier::end(quint64 token) {
    const Hooks hooks = detach(token);
    if (hooks.released)
        hooks.released();
}

void Notifier::fail(quint64 token) {
    const auto it = m_entries.find(token);
    if (it == m_entries.end())
        return;
    const bool visible = !it->superseded && !it->pageClosed;
    const QString title = it->content.title;
    const QString host = hostLine(it->content.origin);
    const Hooks hooks = detach(token);
    if (visible) {
        emit fallback(title, host);
        // The window's toast is what the person sees, so the page's notification did show.
        if (hooks.shown)
            hooks.shown();
    }
    if (hooks.released)
        hooks.released();
}

void Notifier::failAll() {
    m_capsState = CapsState::Unknown;
    ++m_capsGeneration;
    std::deque<quint64> waiting;
    waiting.swap(m_queue);
    for (const quint64 token : waiting)
        fail(token);
}

void Notifier::pageClosed(quint64 token) {
    const auto it = m_entries.find(token);
    // A replaced notification's id now belongs to its replacement: closing it would close that.
    if (it == m_entries.end() || it->superseded)
        return;
    switch (it->state) {
    case State::Queued: {
        m_queue.erase(std::remove(m_queue.begin(), m_queue.end(), token), m_queue.end());
        const QString key = it->key;
        end(token);
        // Never sent, so what it was to replace is still on the desktop (or on its way there),
        // showing what the page has now closed.
        if (!key.isEmpty())
            closeReplaced(key);
        break;
    }
    case State::Sending:
        it->pageClosed = true;
        break;
    case State::Live:
        closeOnDesktop(it->id);
        end(token);
        break;
    }
}

void Notifier::closeReplaced(const QString &key) {
    QList<quint64> replaced;
    for (auto e = m_entries.cbegin(); e != m_entries.cend(); ++e) {
        if (e->superseded && e->key == key)
            replaced.append(e.key());
    }
    for (const quint64 old : replaced) {
        const auto it = m_entries.find(old);
        if (it == m_entries.end())
            continue;
        if (it->state == State::Live) {
            closeOnDesktop(it->id);
            end(old);
        } else {
            it->pageClosed = true;
        }
    }
}

void Notifier::closeAll() {
    for (auto it = m_byId.cbegin(); it != m_byId.cend(); ++it)
        closeOnDesktop(it.key());
}

void Notifier::closeOnDesktop(uint id) {
    QDBusMessage message = call("CloseNotification");
    message << id;
    m_bus.asyncCall(message, m_timeoutMs);
}

void Notifier::onActionInvoked(uint id, const QString &actionKey) {
    if (actionKey != QLatin1String("default"))
        return;
    const quint64 token = m_byId.value(id, 0);
    const auto it = m_entries.find(token);
    if (token == 0 || it == m_entries.end() || it->superseded)
        return;
    const auto clicked = it->hooks.clicked;
    const QString origin = it->content.origin.toString(QUrl::FullyEncoded | QUrl::RemoveUserInfo | QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
    if (clicked)
        clicked();
    emit activated(origin);
}

void Notifier::onNotificationClosed(uint id, uint) {
    const quint64 token = m_byId.value(id, 0);
    if (token == 0)
        return;
    // Detached first: the page's close handler may come straight back into pageClosed().
    const Hooks hooks = detach(token);
    if (hooks.closed)
        hooks.closed();
    if (hooks.released)
        hooks.released();
}

void Notifier::onServiceOwnerChanged(const QString &, const QString &oldOwner, const QString &) {
    // A service that appears needs nothing undone: whatever was asked of it already went to it.
    // One that left (or was replaced) took its notifications and its answers with it.
    if (!oldOwner.isEmpty()) {
        m_capsState = CapsState::Unknown;
        ++m_capsGeneration;
        const QList<quint64> live = m_byId.values();
        for (const quint64 token : live) {
            const Hooks hooks = detach(token);
            if (hooks.closed)
                hooks.closed();
            if (hooks.released)
                hooks.released();
        }
    }
    pump();
}
