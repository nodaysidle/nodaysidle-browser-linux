#include "sitedata.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkCookieJar>
#include <QQuickWebEngineProfile>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QUrl>
#include <QWebEngineCookieStore>
#include <QWebEnginePermission>
#include <algorithm>

namespace {

// The ASCII (punycode) spelling of a host, which is how Chromium stores cookie hosts:
// "münchen.de" and "xn--mnchen-3ya.de" are one name. IP literals and plain ASCII names are
// only lower-cased; a name QUrl cannot convert is left as it is.
QString asciiHost(const QString &host) {
    const QString lower = host.toLower();
    const bool ascii = std::all_of(lower.cbegin(), lower.cend(), [](QChar c) { return c.unicode() < 0x80; });
    if (ascii || lower.isEmpty() || !QHostAddress(lower).isNull())
        return lower;
    const QByteArray ace = QUrl::toAce(lower);
    return ace.isEmpty() ? lower : QString::fromLatin1(ace);
}

}  // namespace

bool SuffixProbe::isPublicSuffix(const QString &domain) const {
    const QUrl url(QStringLiteral("https://probe.") + domain + QLatin1Char('/'));
    // The cookie's domain must be spelled as the URL's host is, and QUrl shows an IDN in
    // Unicode: probing with ".xn--..." against "probe.münchen.de" failed the domain match, so
    // every punycode name looked like a suffix.
    const QString host = url.host();
    if (!url.isValid() || !host.startsWith(QLatin1String("probe.")))
        return false;
    QNetworkCookie cookie("probe", "1");
    cookie.setDomain(host.mid(5));
    return !validateCookie(cookie, url);
}

SiteData::SiteData(QQuickWebEngineProfile *profile, QObject *parent)
    : QObject(parent),
      m_profile(profile),
      m_store(profile ? profile->cookieStore() : nullptr),
      m_suffixes(std::make_unique<SuffixProbe>()) {
    if (!m_store)
        return;
    // Cookies arrive one signal each (thousands at start): tell the window once per burst.
    m_notify.setSingleShot(true);
    m_notify.setInterval(50);
    connect(&m_notify, &QTimer::timeout, this, &SiteData::changed);
    connect(m_store, &QWebEngineCookieStore::cookieAdded, this, [this](const QNetworkCookie &cookie) {
        m_cookies.insert(key(cookie), cookie);
        m_notify.start();
    });
    connect(m_store, &QWebEngineCookieStore::cookieRemoved, this, [this](const QNetworkCookie &cookie) {
        if (m_cookies.remove(key(cookie)))
            m_notify.start();
    });
    // QtWebEngine 6.140's CookieMonsterDelegateQt::getAllCookies() passes a null callback to
    // Chromium's GetAllCookies and Chromium does not emit OnCookieChanged when loading from
    // SQLite, so loadAllCookies() never reports cookies persisted by an earlier session. Seed
    // the map from a private copy of the SQLite store before the network context opens it, and
    // still call loadAllCookies() so a fixed QtWebEngine keeps working too.
    if (m_profile && !m_profile->isOffTheRecord()
        && m_profile->persistentCookiesPolicy() != QQuickWebEngineProfile::NoPersistentCookies) {
        const QString base = m_profile->persistentStoragePath();
        if (!base.isEmpty()) {
            const QString primary = base + QStringLiteral("/Cookies");
            const QString dbPath =
                QFileInfo::exists(primary) ? primary : base + QStringLiteral("/Network/Cookies");
            const bool restoreSession =
                m_profile->persistentCookiesPolicy() == QQuickWebEngineProfile::ForcePersistentCookies;
            loadPersistedCookies(dbPath, restoreSession);
        }
    }
    m_store->loadAllCookies();
}

SiteData::~SiteData() = default;

int SiteData::loadPersistedCookies(const QString &dbPath, bool restoreSessionCookies) {
    if (dbPath.isEmpty() || !QFileInfo::exists(dbPath))
        return 0;
    // Copy the SQLite store into a private temporary directory so Chromium's own file
    // is never locked, modified or blocked, even if a journal or WAL needs recovery.
    QTemporaryDir temp;
    if (!temp.isValid())
        return 0;
    const QString copy = temp.filePath(QStringLiteral("Cookies"));
    if (!QFile::copy(dbPath, copy))
        return 0;
    bool needsWritableCopy = false;
    for (const char *suffix : {"-journal", "-wal", "-shm"}) {
        const QFileInfo sidecar(dbPath + QLatin1String(suffix));
        if (!sidecar.exists())
            continue;
        // Skip an empty rollback journal left after a clean shutdown.
        if (QLatin1String(suffix) == QLatin1String("-journal") && sidecar.size() == 0)
            continue;
        const QString dest = copy + QLatin1String(suffix);
        if (QFile::copy(sidecar.filePath(), dest)) {
            if (sidecar.size() > 0 && QLatin1String(suffix) != QLatin1String("-shm"))
                needsWritableCopy = true;
        }
    }
    if (needsWritableCopy) {
        const auto rw = QFile::ReadOwner | QFile::WriteOwner;
        QFile::setPermissions(copy, rw);
        for (const char *suffix : {"-journal", "-wal", "-shm"}) {
            const QString dest = copy + QLatin1String(suffix);
            if (QFileInfo::exists(dest))
                QFile::setPermissions(dest, rw);
        }
    }

    // Chromium stores expires_utc as microseconds since 1601-01-01 00:00:00 UTC.
    constexpr qint64 chromiumEpochOffsetUs = 11644473600000000LL;
    const qint64 nowChromiumUs = QDateTime::currentMSecsSinceEpoch() * 1000LL + chromiumEpochOffsetUs;

    int loaded = 0;
    const QString connection = QStringLiteral("nodaysidle-sitedata-%1").arg(reinterpret_cast<quintptr>(this));
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        db.setDatabaseName(copy);
        if (!needsWritableCopy)
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (db.open()) {
            QSqlQuery query(db);
            // Partitioned (third-party) cookies are left out: deleteCookie cannot reach them.
            // Order is_secure ASC so if two rows share (host_key, path, name), the Secure
            // entry wins and deleteCookie() builds an https:// URL that deletes both.
            if (query.exec(QStringLiteral(
                    "SELECT host_key, name, path, is_secure, is_httponly, expires_utc, has_expires, is_persistent "
                    "FROM cookies WHERE top_frame_site_key = '' ORDER BY is_secure ASC"))) {
                while (query.next()) {
                    const QString domain = query.value(0).toString();
                    const QByteArray name = query.value(1).toString().toUtf8();
                    QString path = query.value(2).toString();
                    const bool secure = query.value(3).toInt() != 0;
                    const bool httpOnly = query.value(4).toInt() != 0;
                    const qint64 expiresUtc = query.value(5).toLongLong();
                    const bool hasExpires = query.value(6).toInt() != 0;
                    const bool isPersistent = query.value(7).toInt() != 0;
                    if (domain.isEmpty())
                        continue;
                    if (hasExpires && expiresUtc <= nowChromiumUs)
                        continue;
                    if (!restoreSessionCookies && (!hasExpires || !isPersistent))
                        continue;
                    if (path.isEmpty())
                        path = QStringLiteral("/");
                    else if (!path.startsWith('/'))
                        path.prepend('/');

                    QNetworkCookie cookie(name, QByteArray());
                    cookie.setDomain(domain);
                    cookie.setPath(path);
                    cookie.setSecure(secure);
                    cookie.setHttpOnly(httpOnly);
                    if (hasExpires && expiresUtc > chromiumEpochOffsetUs) {
                        cookie.setExpirationDate(QDateTime::fromMSecsSinceEpoch(
                            (expiresUtc - chromiumEpochOffsetUs) / 1000LL, QTimeZone::UTC));
                    }
                    const QString k = key(cookie);
                    const bool fresh = !m_cookies.contains(k);
                    m_cookies.insert(k, cookie);
                    if (fresh)
                        ++loaded;
                }
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connection);
    if (loaded > 0 && m_store)
        m_notify.start();
    return loaded;
}

QString SiteData::key(const QNetworkCookie &cookie) {
    return cookie.domain() + QChar(0) + cookie.path() + QChar(0) + QString::fromUtf8(cookie.name());
}

QString SiteData::cookieHost(const QNetworkCookie &cookie) {
    QString host = cookie.domain().toLower();
    while (host.startsWith('.'))
        host.remove(0, 1);
    if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']')))
        host = host.mid(1, host.size() - 2);
    return asciiHost(host);
}

QString SiteData::hostOf(const QString &urlOrHost) {
    const QString input = urlOrHost.trimmed();
    if (input.isEmpty())
        return {};
    QString host;
    if (input.contains(QLatin1String("://"))) {
        // Full URL: only http(s) addresses belong to a site.
        const QUrl url(input);
        const QString scheme = url.scheme().toLower();
        if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
            return {};
        // host() would give an IDN in Unicode; cookies name it in punycode.
        host = url.host(QUrl::FullyEncoded);
    } else if (input.startsWith(QLatin1Char('['))) {
        // Bracketed IPv6 literal with optional :port ("[::1]", "[::1]:8080").
        const qsizetype close = input.indexOf(QLatin1Char(']'));
        if (close <= 1)
            return {};
        const QString tail = input.mid(close + 1);
        if (!tail.isEmpty()) {
            if (!tail.startsWith(QLatin1Char(':')))
                return {};
            const QString portStr = tail.mid(1);
            bool ok = false;
            const int port = portStr.toInt(&ok);
            if (!ok || port < 1 || port > 65535
                || !std::all_of(portStr.cbegin(), portStr.cend(), [](QChar c) { return c.isDigit(); }))
                return {};
        }
        const QString inner = input.mid(1, close - 1);
        if (QHostAddress(inner).isNull())
            return {};
        host = inner;
    } else if (!QHostAddress(input).isNull()) {
        // Bare IPv4 or IPv6 literal ("192.168.1.1", "fe80::1", "::1").
        host = input;
    } else {
        // Bare "host:port" vs non-http scheme without "://" ("about:blank", "qrc:/home.html").
        const qsizetype colon = input.indexOf(QLatin1Char(':'));
        if (colon >= 0) {
            const QString portStr = input.mid(colon + 1);
            bool ok = false;
            const int port = portStr.toInt(&ok);
            if (colon > 0 && ok && port >= 1 && port <= 65535
                && std::all_of(portStr.cbegin(), portStr.cend(), [](QChar c) { return c.isDigit(); })) {
                host = input.left(colon);
            } else {
                return {};
            }
        } else {
            host = input;
        }
    }
    while (host.endsWith(QLatin1Char('.')))
        host.chop(1);
    return asciiHost(host);
}

QString SiteData::registrableDomain(const QString &host) const {
    return registrableDomainWith(host, *m_suffixes);
}

QString SiteData::registrableDomainWith(const QString &host, const SuffixProbe &suffixes) {
    if (host.isEmpty() || !QHostAddress(host).isNull())
        return host;
    const QStringList labels = host.split('.');
    if (labels.size() < 2)
        return host;
    // The shortest ending that is not a public suffix: "example" + the suffix "co.uk". The last
    // label is always a suffix, listed or not (the list's implicit "*" rule): otherwise every
    // name under an unlisted ending such as .lan or .internal would be one site.
    for (qsizetype start = labels.size() - 2; start >= 0; --start) {
        const QString candidate = labels.mid(start).join('.');
        if (!suffixes.isPublicSuffix(candidate))
            return candidate;
    }
    // The host is itself a public suffix ("github.io" opened directly): only that host.
    return host;
}

QString SiteData::siteFor(const QString &url) const {
    // Worked out in punycode and handed back as people read it ("münchen.de"); every method
    // that takes a site accepts either spelling.
    const QString site = registrableDomain(hostOf(url));
    return QHostAddress(site).isNull() ? QUrl::fromAce(site.toLatin1()) : site;
}

QString SiteData::siteKey(const QString &site) {
    return hostOf(site);
}

QList<QNetworkCookie> SiteData::cookiesInSite(const QString &key) const {
    const bool subdomains = hasSubdomains(key);
    QList<QNetworkCookie> found;
    for (const QNetworkCookie &cookie : m_cookies)
        if (hostInSite(cookieHost(cookie), key, subdomains))
            found.append(cookie);
    return found;
}

bool SiteData::hasSubdomains(const QString &site) const {
    // A public suffix opened directly, or an IP address, is one host and nothing under it.
    return site.contains('.') && QHostAddress(site).isNull() && !m_suffixes->isPublicSuffix(site);
}

bool SiteData::hostInSite(const QString &host, const QString &site, bool subdomains) {
    return !host.isEmpty() && !site.isEmpty() && (host == site || (subdomains && host.endsWith("." + site)));
}

bool SiteData::inSite(const QString &urlOrHost, const QString &site) const {
    const QString key = siteKey(site);
    return hostInSite(hostOf(urlOrHost), key, hasSubdomains(key));
}

QList<QNetworkCookie> SiteData::siteCookies(const QString &site) const {
    const QString key = siteKey(site);
    return key.isEmpty() ? QList<QNetworkCookie>() : cookiesInSite(key);
}

int SiteData::cookieCount(const QString &site) const {
    const QString key = siteKey(site);
    return key.isEmpty() ? 0 : int(cookiesInSite(key).size());
}

QStringList SiteData::storageOrigins(const QString &siteName, const QStringList &openUrls) const {
    // In punycode, so each origin is ASCII and listed once whichever spelling came in.
    const QString site = siteKey(siteName);
    if (site.isEmpty())
        return {};
    QStringList origins;
    QSet<QString> seen;
    auto add = [&](const QString &origin) {
        if (!seen.contains(origin)) {
            seen.insert(origin);
            origins.append(origin);
        }
    };
    for (const QString &open : openUrls) {
        const QUrl url(open);
        if ((url.scheme() == "http" || url.scheme() == "https") && inSite(open, site))
            add(url.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo)
                    .toString(QUrl::FullyEncoded));
    }
    // Storage is per origin, and http and https are two origins of one host: an http page
    // (HTTPS-only off, "Continue over HTTP", a local name) keeps its own storage.
    const bool subdomains = hasSubdomains(site);
    auto addHost = [&](const QString &host) {
        const QString hostPart = host.contains(QLatin1Char(':'))
            ? (QLatin1Char('[') + host + QLatin1Char(']'))
            : host;
        add(QStringLiteral("https://") + hostPart);
        add(QStringLiteral("http://") + hostPart);
    };
    addHost(site);
    if (subdomains)
        addHost("www." + site);
    for (const QNetworkCookie &cookie : m_cookies) {
        const QString host = cookieHost(cookie);
        if (hostInSite(host, site, subdomains))
            addHost(host);
    }
    return origins;
}

int SiteData::clearSite(const QString &siteName) {
    const QString site = siteKey(siteName);
    if (site.isEmpty() || !m_store)
        return 0;
    // The same cookies cookieCount() counts.
    const QList<QNetworkCookie> doomed = cookiesInSite(site);
    for (const QNetworkCookie &cookie : std::as_const(doomed)) {
        m_cookies.remove(key(cookie));
        m_store->deleteCookie(cookie);
    }
    if (!doomed.isEmpty())
        m_notify.start();
    if (m_profile) {
        for (const QWebEnginePermission &permission : m_profile->listAllPermissions())
            if (inSite(permission.origin().toString(), site))
                permission.reset();
    }
    // The store also confirms each deletion through cookieRemoved.
    return int(doomed.size());
}
