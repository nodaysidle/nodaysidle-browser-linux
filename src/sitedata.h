#pragma once

#include <QHash>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <memory>

class QQuickWebEngineProfile;
class QWebEngineCookieStore;

// Qt's cookie jar refuses a cookie set for a public suffix ("co.uk", "github.io") using its
// built-in copy of the Public Suffix List. Asking it is how a suffix is recognised here
// without a library of its own. It holds no state, so one probe can answer on any thread.
class SuffixProbe : public QNetworkCookieJar {
public:
    // Either spelling of a name works ("xn--mnchen-3ya.de" or "münchen.de").
    bool isPublicSuffix(const QString &domain) const;
};

// What a site has stored in the profile, and the way to remove it. A site is the registrable
// domain of an address (mail.example.co.uk -> example.co.uk), as in Chrome's and Firefox's
// "site data": it covers the domain and all of its subdomains, and never a public suffix
// (github.io, co.uk), so one site's clear cannot reach another's data.
//
// Cookies and permissions are removed here. Page storage (localStorage, IndexedDB, Cache
// Storage, service workers, OPFS) has no per-site API in QtWebEngine: the window clears it per
// origin from a page that runs none of the site's scripts, for the origins storageOrigins()
// lists.
class SiteData : public QObject {
    Q_OBJECT

public:
    explicit SiteData(QQuickWebEngineProfile *profile, QObject *parent = nullptr);
    ~SiteData() override;

    // The site an http(s) address belongs to; empty for any other address. An IDN site comes
    // back as people read it ("münchen.de"). Every method that takes a site accepts it in
    // either spelling and compares in punycode, the form Chromium stores cookie hosts in.
    Q_INVOKABLE QString siteFor(const QString &url) const;
    // Whether an address (or a bare host) is the site or one of its subdomains.
    Q_INVOKABLE bool inSite(const QString &urlOrHost, const QString &site) const;
    // Cookies stored for the site, counting every subdomain.
    Q_INVOKABLE int cookieCount(const QString &site) const;
    // Those cookies themselves: the ones clearSite() deletes.
    QList<QNetworkCookie> siteCookies(const QString &site) const;
    // Origins whose page storage a clear should reach: the site and www, the hosts its cookies
    // name, and the origins of the given open addresses that are in the site. Always ASCII.
    Q_INVOKABLE QStringList storageOrigins(const QString &site, const QStringList &openUrls) const;
    // Deletes the site's cookies and resets the permissions given to it; returns the cookies
    // deleted.
    Q_INVOKABLE int clearSite(const QString &site);
    // Seeds the map from Chromium's Cookies SQLite file (returns distinct cookies added).
    int loadPersistedCookies(const QString &dbPath, bool restoreSessionCookies = true);

    QString registrableDomain(const QString &host) const;
    // The same, for callers without a SiteData (the ad blocker, on the IO thread). The probe
    // is only read, so one probe can serve every thread.
    static QString registrableDomainWith(const QString &host, const SuffixProbe &suffixes);
    // The host of an address or of a bare host[:port], lower-cased and in punycode.
    static QString hostOf(const QString &urlOrHost);

signals:
    void changed();

private:
    static QString key(const QNetworkCookie &cookie);
    static QString cookieHost(const QNetworkCookie &cookie);
    // A site as given by a caller, in the punycode form the comparisons use.
    static QString siteKey(const QString &site);
    QList<QNetworkCookie> cookiesInSite(const QString &key) const;
    static bool hostInSite(const QString &host, const QString &site, bool subdomains);
    bool hasSubdomains(const QString &site) const;

    QQuickWebEngineProfile *m_profile;
    QWebEngineCookieStore *m_store;
    std::unique_ptr<SuffixProbe> m_suffixes;
    QHash<QString, QNetworkCookie> m_cookies;
    QTimer m_notify;
};
