#pragma once

#include "adfilter.h"

#include <QByteArray>
#include <QFileSystemWatcher>
#include <QHash>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlSchemeHandler>
#include <atomic>
#include <memory>

// The page domains of one "@@||host^$domain=a.com|~x.a.com" rule. A page is covered when the
// most specific of these domains it is on (itself or a subdomain) is a positive one.
struct ScopedException {
    QList<QByteArray> sites;
    QList<QByteArray> exceptSites;  // the "~" ones
    bool covers(const QByteArray &pageHost) const;
};

// The domains the blocker drops requests to: a built-in core plus any filter lists the person
// put in the blocklists folder. Immutable once built, so the IO thread reads it without locking.
struct BlockRules {
    QSet<QByteArray> blocked;
    // "@@||host^" rules from a list: never blocked, also not their subdomains.
    QSet<QByteArray> exceptions;
    // "@@||host^$domain=site.com|other.org": not blocked on pages of those sites. Lists use
    // these to keep a site working that needs one of its trackers (a sign-in check, say).
    // One entry per rule, so one rule's "~" never cancels another rule's site.
    QHash<QByteArray, QList<ScopedException>> scopedExceptions;
    // Every other network rule: paths, wildcards, request types, party, domain=, important.
    adfilter::NetworkFilters network;
    // Cosmetic element hiding ("##selector", "a.com##selector", "#@#selector").
    adfilter::CosmeticFilters cosmetic;
    int listDomains = 0;  // domains that came from list files, not the built-in core
    int listFiles = 0;
    int networkRules = 0;  // rules in `network`
    int cosmeticRules = 0;  // rules in `cosmetic`
    int skippedRules = 0;  // rules not applied: see skippedBy for why
    int skippedBy[int(adfilter::Skip::Count)] = {};

    // The rule that covers this host ("static.hotjar.com" gives "hotjar.com") when loaded by a
    // page on pageHost, or nothing. Host rules only; decide() is what a request goes through.
    QByteArray match(const QByteArray &host, const QByteArray &pageHost = {}) const;
    // Whether "@@||host^" rules let this host through on that page.
    bool hostExcepted(const QByteArray &host, const QByteArray &pageHost) const;
    // The host rule that lists this host, ignoring exceptions.
    QByteArray listedDomain(const QByteArray &host) const;
    // Block or allow one request, with every rule: "@@...$document" for the page first, then
    // $important block rules (which only important exceptions undo), then exceptions, then
    // host and network block rules. Host rules leave a listed company's own site alone.
    bool decide(const adfilter::Request &request) const;

    // Tells one set from the next, even one allocated where a freed one was.
    std::uint64_t serial = newSerial();
    static std::uint64_t newSerial();

    static const QSet<QByteArray> &builtIn();
    // Reads hosts files ("0.0.0.0 host"), plain domain lists and the "||host^" network rules
    // of Adblock Plus lists (EasyList, EasyPrivacy, HaGeZi, OISD). Everything the domain matcher
    // cannot express, a path or an option such as $script or domain=, is skipped, never widened.
    void parseList(const QByteArray &file);
    static std::shared_ptr<const BlockRules> load(const QString &directory);
};

// The profile's one request interceptor (QtWebEngine takes only one):
// - Blocks sub-resource requests to ad and tracking hosts. Page navigations are never blocked,
//   and a listed company's own site may load from itself.
// - HTTPS-only: a page asked for over http is asked for over https instead. Local and private
//   addresses are left alone, and a host whose https fails can be allowed http for the session.
class AdBlocker : public QWebEngineUrlRequestInterceptor {
    Q_OBJECT
    Q_PROPERTY(bool httpsOnly READ httpsOnly WRITE setHttpsOnly NOTIFY httpsOnlyChanged)
    Q_PROPERTY(bool stripTrackingParams READ stripTrackingParams WRITE setStripTrackingParams NOTIFY stripTrackingParamsChanged)
    Q_PROPERTY(bool sendGpc READ sendGpc WRITE setSendGpc NOTIFY sendGpcChanged)
    Q_PROPERTY(int listDomains READ listDomains NOTIFY rulesChanged)
    Q_PROPERTY(int listFiles READ listFiles NOTIFY rulesChanged)
    // For Settings: network rules applied beyond plain domains, and list rules not applied.
    Q_PROPERTY(int networkRules READ networkRules NOTIFY rulesChanged)
    Q_PROPERTY(int cosmeticRules READ cosmeticRules NOTIFY rulesChanged)
    Q_PROPERTY(int skippedRules READ skippedRules NOTIFY rulesChanged)
    Q_PROPERTY(QString listsDirectory READ listsDirectory CONSTANT)
public:
    // listsDirectory: where filter lists are read from; empty for the built-in core only.
    // createDirectory: false in a private window, which creates nothing in the data folder.
    explicit AdBlocker(const QString &listsDirectory = {}, QObject *parent = nullptr, bool createDirectory = true);

    static QString normalizeHost(const QString &urlOrHost);
    // The built-in core's entry for this host; kept for callers that need no list state.
    static QString blockedDomain(const QString &host);
    // The entry, built-in or from a list, that blocks this host; empty when it is allowed.
    QString matchedDomain(const QString &host, const QString &pageHost = {}) const;

    int listDomains() const;
    int listFiles() const;
    int networkRules() const;
    int cosmeticRules() const;
    int skippedRules() const;
    // Builds the CSS hiding sheet for a frame (empty when paused or $document/$elemhide).
    QByteArray cosmeticStylesheet(const QUrl &frameUrl, const QUrl &topUrl = {}) const;
    // The Adblock option a QtWebEngine resource type answers to (see interceptRequest).
    static std::uint32_t requestType(QWebEngineUrlRequestInfo::ResourceType type);
    // Whether a request of this type from this page would be blocked now, pause included.
    bool wouldBlock(const QUrl &url, const QUrl &page, QWebEngineUrlRequestInfo::ResourceType type) const;
    QString listsDirectory() const { return m_listsDirectory; }
    // Reads the lists again, off the GUI thread. The folder is also watched.
    Q_INVOKABLE void reloadLists();
    // Waits for a running reload; for tests and startup ordering only.
    void waitForLists();
    // Puts a new rule set in place. Requests already matching finish on the old set, which is
    // freed on a pool thread once the last of them lets go.
    void swapRules(std::shared_ptr<const BlockRules> next);

    Q_INVOKABLE bool isHostAllowed(const QString &urlOrHost) const;
    Q_INVOKABLE void toggleHostAllowed(const QString &urlOrHost);
    Q_INVOKABLE int blockedCount(const QString &urlOrHost) const;
    Q_INVOKABLE void resetBlockedCount(const QString &urlOrHost);

    bool httpsOnly() const { return m_httpsOnly.load(std::memory_order_relaxed); }
    void setHttpsOnly(bool on);
    bool stripTrackingParams() const { return m_stripTrackingParams.load(std::memory_order_relaxed); }
    void setStripTrackingParams(bool on);
    bool sendGpc() const { return m_sendGpc.load(std::memory_order_relaxed); }
    void setSendGpc(bool on);

    // Strips known tracking parameters from an http(s) URL while preserving the order and
    // encoding of all other parameters and fragments. Returns url unchanged if nothing matched.
    static QUrl cleanTrackingUrl(const QUrl &url, bool *changed = nullptr);
    static QString cleanUrl(const QString &url);

    // Hosts that are never upgraded: IP addresses, single-label and local names (localhost,
    // .local, .lan, .home.arpa, .internal), and any address with a port other than 80.
    static bool upgradeExempt(const QUrl &url);
    // The http address a failed load was upgraded from, when the https try is recent (30 s)
    // and the host is not allowed http yet; empty otherwise. Lets the page offer http.
    Q_INVOKABLE QString httpFallback(const QString &url) const;
    // Lets the host load over http until the browser quits.
    Q_INVOKABLE void allowHttp(const QString &urlOrHost);
    Q_INVOKABLE bool isHttpAllowed(const QString &urlOrHost) const;
    // Hosts given "Continue over HTTP" this session, and the way to take one back.
    Q_INVOKABLE QStringList httpAllowedHosts() const;
    Q_INVOKABLE void forgetHttp(const QString &host);
    // Decides what happens to a page request over http, without a request object, so it can be
    // tested: Upgrade (to the returned https address), Allow, or Block (the https address sent
    // the browser back to http: a loop).
    enum class HttpDecision { Allow, Upgrade, Block };
    HttpDecision decideHttp(const QUrl &url, bool isRedirect, QUrl *upgraded);
    // Composes HTTPS-only upgrade and tracking-parameter stripping into at most one redirect
    // for main-frame GET/HEAD navigations.
    enum class MainFrameAction { Allow, Redirect, Block };
    MainFrameAction decideMainFrame(const QUrl &url, bool isRedirect, QUrl *target);
    // True when Sec-GPC: 1 should be added to an outgoing http(s) request.
    bool shouldSendGpc(const QUrl &requestUrl, const QUrl &firstPartyUrl, bool isMainFrame) const;

    void interceptRequest(QWebEngineUrlRequestInfo &info) override;

signals:
    void changed();
    void rulesChanged();
    void httpsOnlyChanged();
    void stripTrackingParamsChanged();
    void sendGpcChanged();

private:
    std::shared_ptr<const BlockRules> rules() const;
    static void releaseOffThread(std::shared_ptr<const BlockRules> rules);

    QString m_listsDirectory;
    mutable QMutex m_rulesMutex;
    std::shared_ptr<const BlockRules> m_rules;
    std::atomic<int> m_loadGeneration{0};
    QFileSystemWatcher m_watcher;
    QTimer m_reloadDebounce;

    std::atomic<bool> m_httpsOnly{true};
    std::atomic<bool> m_stripTrackingParams{true};
    std::atomic<bool> m_sendGpc{true};
    struct Upgrade {
        QString from;
        qint64 at = 0;
    };
    // Under m_mutex. The last upgrade per host, hosts allowed http this session, and recent
    // stripped targets (prevents redirect loops if a server re-adds stripped tracking params).
    QHash<QString, Upgrade> m_upgrades;
    QSet<QString> m_httpAllowed;
    QHash<QString, qint64> m_recentStrips;

    mutable QMutex m_mutex;
    QSet<QString> m_allowedHosts;
    QHash<QString, int> m_blockedByHost;
    std::atomic<bool> m_notifyPending{false};
};

// Serves per-host cosmetic hiding stylesheets over "ndhide://" to the isolated-world script.
// Requests must carry the per-run secret token so main-world page scripts cannot fetch the list.
class CosmeticSchemeHandler : public QWebEngineUrlSchemeHandler {
    Q_OBJECT
public:
    CosmeticSchemeHandler(AdBlocker *blocker, QString token, QObject *parent = nullptr)
        : QWebEngineUrlSchemeHandler(parent), m_blocker(blocker), m_token(std::move(token)) {}

    void requestStarted(QWebEngineUrlRequestJob *job) override;

private:
    AdBlocker *m_blocker;
    QString m_token;
};
