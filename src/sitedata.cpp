#include "sitedata.h"

#include <QHostAddress>
#include <QNetworkCookieJar>
#include <QQuickWebEngineProfile>
#include <QSet>
#include <QUrl>
#include <QWebEngineCookieStore>
#include <QWebEnginePermission>

// Qt's cookie jar refuses a cookie set for a public suffix ("co.uk", "github.io") using its
// built-in copy of the Public Suffix List. Asking it is how a suffix is recognised here
// without a library of its own.
class SuffixProbe : public QNetworkCookieJar {
public:
    bool isPublicSuffix(const QString &domain) const {
        QNetworkCookie cookie("probe", "1");
        cookie.setDomain("." + domain);
        return !validateCookie(cookie, QUrl("https://probe." + domain + "/"));
    }
};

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
    // Reports every stored cookie through cookieAdded, so counts are right from the start.
    m_store->loadAllCookies();
}

SiteData::~SiteData() = default;

QString SiteData::key(const QNetworkCookie &cookie) {
    return cookie.domain() + QChar(0) + cookie.path() + QChar(0) + QString::fromUtf8(cookie.name());
}

QString SiteData::cookieHost(const QNetworkCookie &cookie) {
    QString host = cookie.domain().toLower();
    while (host.startsWith('.'))
        host.remove(0, 1);
    return host;
}

QString SiteData::hostOf(const QString &urlOrHost) {
    // An address has a scheme and only http(s) ones belong to a site; anything else is a host.
    const QUrl url(urlOrHost);
    QString host = urlOrHost;
    if (!url.scheme().isEmpty()) {
        if (url.scheme() != "http" && url.scheme() != "https")
            return {};
        host = url.host();
    }
    host = host.toLower();
    while (host.endsWith('.'))
        host.chop(1);
    return host;
}

QString SiteData::registrableDomain(const QString &host) const {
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
        if (!m_suffixes->isPublicSuffix(candidate))
            return candidate;
    }
    // The host is itself a public suffix ("github.io" opened directly): only that host.
    return host;
}

QString SiteData::siteFor(const QString &url) const {
    return registrableDomain(hostOf(url));
}

bool SiteData::hasSubdomains(const QString &site) const {
    // A public suffix opened directly, or an IP address, is one host and nothing under it.
    return site.contains('.') && QHostAddress(site).isNull() && !m_suffixes->isPublicSuffix(site);
}

bool SiteData::hostInSite(const QString &host, const QString &site, bool subdomains) {
    return !host.isEmpty() && !site.isEmpty() && (host == site || (subdomains && host.endsWith("." + site)));
}

bool SiteData::inSite(const QString &urlOrHost, const QString &site) const {
    return hostInSite(hostOf(urlOrHost), site, hasSubdomains(site));
}

int SiteData::cookieCount(const QString &site) const {
    const bool subdomains = hasSubdomains(site);
    int count = 0;
    for (const QNetworkCookie &cookie : m_cookies)
        if (hostInSite(cookieHost(cookie), site, subdomains))
            ++count;
    return count;
}

QStringList SiteData::storageOrigins(const QString &site, const QStringList &openUrls) const {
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
                    .toString());
    }
    const bool subdomains = hasSubdomains(site);
    add("https://" + site);
    if (subdomains)
        add("https://www." + site);
    for (const QNetworkCookie &cookie : m_cookies) {
        const QString host = cookieHost(cookie);
        if (hostInSite(host, site, subdomains))
            add("https://" + host);
    }
    return origins;
}

int SiteData::clearSite(const QString &site) {
    if (site.isEmpty() || !m_store)
        return 0;
    const bool subdomains = hasSubdomains(site);
    QList<QNetworkCookie> doomed;
    for (const QNetworkCookie &cookie : std::as_const(m_cookies))
        if (hostInSite(cookieHost(cookie), site, subdomains))
            doomed.append(cookie);
    for (const QNetworkCookie &cookie : std::as_const(doomed))
        m_store->deleteCookie(cookie);
    if (m_profile) {
        for (const QWebEnginePermission &permission : m_profile->listAllPermissions())
            if (inSite(permission.origin().toString(), site))
                permission.reset();
    }
    // The store confirms each deletion through cookieRemoved, which updates the count.
    return int(doomed.size());
}
