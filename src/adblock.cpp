#include "adblock.h"
#include "sitedata.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHostAddress>
#include <QThread>
#include <QThreadPool>
#include <QUrlQuery>
#include <QWebEngineUrlRequestJob>
#include <QtConcurrent/QtConcurrentRun>
#include <atomic>
#include <utility>

namespace {

// A list file larger than this is skipped rather than read: the biggest public domain lists
// (OISD big, HaGeZi ultimate) are well under it.
constexpr qint64 maxListBytes = 64 * 1024 * 1024;

bool isHostChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_';
}

// A lower-cased host name with at least one dot. A bare "com" or "localhost" would block far
// more than any list means to, so those never count as a rule.
bool validHost(const QByteArray &host) {
    if (host.size() < 3 || host.size() > 253 || !host.contains('.'))
        return false;
    if (host.startsWith('.') || host.endsWith('.') || host.startsWith('-') || host.contains(".."))
        return false;
    for (const char c : host)
        if (!isHostChar(c))
            return false;
    return true;
}

bool isLocalName(const QByteArray &host) {
    return host == "localhost" || host == "localhost.localdomain" || host == "local" || host == "broadcasthost"
        || host == "0.0.0.0" || host.startsWith("ip6-");
}

// "||host^" with nothing after the separator but options the host set honours as written;
// everything else goes to the network rules. An exception goes to the host set only with no
// option at all.
bool parseNetworkRule(const QByteArray &rule, QByteArray *host, bool exception = false) {
    if (!rule.startsWith("||"))
        return false;
    const qsizetype caret = rule.indexOf('^', 2);
    if (caret < 0)
        return false;
    const QByteArray rest = rule.mid(caret + 1);
    if (!rest.isEmpty()) {
        if (exception || !rest.startsWith('$'))
            return false;
        for (const QByteArray &option : rest.mid(1).split(',')) {
            const QByteArray o = option.trimmed();
            // Third-party only: the host set already lets a site load from its own domain.
            if (o != "third-party" && o != "3p" && o != "all")
                return false;
        }
    }
    const QByteArray candidate = rule.mid(2, caret - 2).toLower();
    if (!validHost(candidate))
        return false;
    *host = candidate;
    return true;
}

// "@@||host^$domain=a.com|~b.a.com" with no other option: the host set's site-scoped
// exception. Anything else in the options leaves the rule to the network rules.
bool parseExceptionOptions(const QByteArray &options, ScopedException *scope) {
    if (!options.startsWith("domain=") || options.contains(','))
        return false;
    for (const QByteArray &domain : options.mid(7).split('|')) {
        const QByteArray candidate = domain.trimmed().toLower();
        const bool except = candidate.startsWith('~');
        const QByteArray site = except ? candidate.mid(1) : candidate;
        if (!validHost(site))
            return false;
        (except ? scope->exceptSites : scope->sites).append(site);
    }
    return !scope->sites.isEmpty();
}

bool onDomain(const QByteArray &host, const QByteArray &domain) {
    return host == domain
        || (host.size() > domain.size() && host.endsWith(domain) && host.at(host.size() - domain.size() - 1) == '.');
}

}  // namespace

bool ScopedException::covers(const QByteArray &pageHost) const {
    qsizetype best = -1;
    bool included = false;
    for (const QByteArray &site : sites)
        if (site.size() > best && onDomain(pageHost, site)) {
            best = site.size();
            included = true;
        }
    // On a tie the negation wins: "a.com|~a.com" excepts nothing.
    for (const QByteArray &site : exceptSites)
        if (site.size() >= best && onDomain(pageHost, site)) {
            best = site.size();
            included = false;
        }
    return included;
}

const QSet<QByteArray> &BlockRules::builtIn() {
    static const QSet<QByteArray> domains = [] {
        QSet<QByteArray> set = {
            "doubleclick.net", "googlesyndication.com", "googleadservices.com", "googletagservices.com",
            "googletagmanager.com", "google-analytics.com", "adservice.google.com", "2mdn.net",
            "adnxs.com", "adsrvr.org", "advertising.com", "criteo.com", "criteo.net", "taboola.com",
            "outbrain.com", "scorecardresearch.com", "quantserve.com", "hotjar.com", "pubmatic.com",
            "rubiconproject.com", "openx.net", "casalemedia.com", "amazon-adsystem.com", "moatads.com",
            "adsafeprotected.com", "serving-sys.com", "smartadserver.com", "yieldmo.com", "teads.tv",
            "media.net", "zedo.com", "bidswitch.net", "contextweb.com", "lijit.com", "sharethrough.com",
            "tapad.com", "bluekai.com", "demdex.net", "krxd.net", "mathtag.com", "rlcdn.com",
            "everesttech.net", "mixpanel.com", "fullstory.com", "mouseflow.com", "crazyegg.com",
            "ads-twitter.com", "ads.linkedin.com", "analytics.tiktok.com", "ads.yahoo.com",
            "adsymptotic.com", "bat.bing.com", "popads.net", "propellerads.com", "exoclick.com",
        };
        QFile bundled(QStringLiteral(":/blocklist_core.txt"));
        if (bundled.open(QIODevice::ReadOnly)) {
            const QByteArray content = bundled.readAll();
            qsizetype pos = 0;
            while (pos < content.size()) {
                qsizetype end = content.indexOf('\n', pos);
                if (end < 0)
                    end = content.size();
                QByteArray line = content.mid(pos, end - pos).trimmed();
                pos = end + 1;
                if (line.isEmpty() || line.startsWith('#') || line.startsWith('!'))
                    continue;
                const QByteArray host = line.toLower();
                if (validHost(host) && !isLocalName(host))
                    set.insert(host);
            }
        }
        return set;
    }();
    return domains;
}

bool BlockRules::hostExcepted(const QByteArray &host, const QByteArray &pageHost) const {
    for (qsizetype start = 0; start < host.size();) {
        // Views into host: no allocation per suffix on the request path.
        const QByteArray suffix = QByteArray::fromRawData(host.constData() + start, host.size() - start);
        if (!suffix.contains('.'))
            break;
        if (exceptions.contains(suffix))
            return true;
        if (!pageHost.isEmpty() && !scopedExceptions.isEmpty()) {
            const auto scoped = scopedExceptions.constFind(suffix);
            if (scoped != scopedExceptions.constEnd())
                for (const ScopedException &rule : *scoped)
                    if (rule.covers(pageHost))
                        return true;
        }
        const qsizetype dot = host.indexOf('.', start);
        if (dot < 0)
            break;
        start = dot + 1;
    }
    return false;
}

QByteArray BlockRules::listedDomain(const QByteArray &host) const {
    for (qsizetype start = 0; start < host.size();) {
        const QByteArray suffix = QByteArray::fromRawData(host.constData() + start, host.size() - start);
        if (!suffix.contains('.'))
            break;
        if (blocked.contains(suffix))
            return QByteArray(suffix.constData(), suffix.size());
        const qsizetype dot = host.indexOf('.', start);
        if (dot < 0)
            break;
        start = dot + 1;
    }
    return {};
}

QByteArray BlockRules::match(const QByteArray &host, const QByteArray &pageHost) const {
    if (host.isEmpty() || hostExcepted(host, pageHost))
        return {};
    return listedDomain(host);
}

std::uint64_t BlockRules::newSerial() {
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

bool BlockRules::decide(const adfilter::Request &request) const {
    if (request.host.isEmpty())
        return false;
    const QByteArray listed = listedDomain(request.host);
    // First party: the page is on the listed domain itself, so insights.hotjar.com can load
    // static.hotjar.com. Comparing the two hosts alone misses that.
    const bool hostBlock = !listed.isEmpty() && !onDomain(request.pageHost, listed);
    const adfilter::NetworkFilters::Verdict verdict = network.matchBlock(request);
    if (!hostBlock && !verdict.block)
        return false;
    if (!request.pageHost.isEmpty()) {
        // One answer per page and thread: every request of a page asks the same question.
        thread_local std::uint64_t cachedRules = 0;
        thread_local QUrl cachedPage;
        thread_local bool cachedOff = false;
        if (cachedRules != serial || cachedPage != request.page) {
            cachedRules = serial;
            cachedPage = request.page;
            cachedOff = network.pageException(request.page, adfilter::Document);
        }
        if (cachedOff)
            return false;
    }
    if (verdict.important)
        return !network.matchException(request, true);
    if (hostExcepted(request.host, request.pageHost) || network.matchException(request, false))
        return false;
    return true;
}

void BlockRules::parseList(const QByteArray &file) {
    // A list saved with a byte order mark would otherwise lose its first line, and with it an
    // "[Adblock Plus" header that says how the rest is read.
    const QByteArray content = file.startsWith("\xEF\xBB\xBF")
        ? QByteArray::fromRawData(file.constData() + 3, file.size() - 3)
        : file;
    // In an Adblock Plus list a bare token such as "ads.js" or "google.com" is a URL
    // substring rule, not a domain, so only hosts files and domain lists take plain lines.
    const QByteArray head = content.left(64 * 1024);
    const bool adblockSyntax = head.startsWith("[Adblock") || head.startsWith("||") || head.contains("\n||")
        || head.contains("\n! Title:") || head.startsWith("! Title:");
    const SuffixProbe suffixes;
    qsizetype pos = 0;
    while (pos < content.size()) {
        qsizetype end = content.indexOf('\n', pos);
        if (end < 0)
            end = content.size();
        QByteArray line = content.mid(pos, end - pos).trimmed();
        pos = end + 1;
        if (line.isEmpty() || line.startsWith('!') || line.startsWith('['))
            continue;
        // Cosmetic rules ("##", "#@#", "#?#", etc.) can start with '#', so check before comments.
        if (adfilter::CosmeticFilters::isCosmeticLine(line)) {
            if (cosmetic.add(line))
                ++cosmeticRules;
            else
                ++skippedRules;
            continue;
        }
        if (line.startsWith('#'))
            continue;
        const auto addNetworkRule = [this, &line] {
            adfilter::Skip reason = adfilter::Skip::Option;
            if (network.add(line, &reason)) {
                ++networkRules;
            } else {
                ++skippedRules;
                ++skippedBy[int(reason)];
            }
        };
        QByteArray host;
        if (line.startsWith("@@")) {
            if (parseNetworkRule(line.mid(2), &host, true)) {
                exceptions.insert(host);
                continue;
            }
            // "@@||host^$domain=...": the host set's site-scoped exception.
            const QByteArray rule = line.mid(2);
            const qsizetype caret = rule.indexOf('^');
            ScopedException scope;
            if (rule.startsWith("||") && caret > 2 && rule.mid(caret + 1).startsWith('$')
                && validHost(rule.mid(2, caret - 2).toLower())
                && parseExceptionOptions(rule.mid(caret + 2), &scope)) {
                scopedExceptions[rule.mid(2, caret - 2).toLower()].append(scope);
            } else {
                addNetworkRule();
            }
            continue;
        }
        if (line.startsWith("||") && parseNetworkRule(line, &host)) {
            if (!blocked.contains(host)) {
                blocked.insert(host);
                ++listDomains;
            }
            continue;
        }
        if (adblockSyntax || line.startsWith("||") || line.startsWith('|') || line.contains('$')) {
            addNetworkRule();
            continue;
        }
        // Hosts file ("0.0.0.0 ads.example.com # comment") or a plain domain per line.
        const qsizetype hash = line.indexOf('#');
        if (hash >= 0)
            line = line.left(hash).trimmed();
        const QList<QByteArray> fields = line.simplified().split(' ');
        QList<QByteArray> hosts;
        if (fields.size() >= 2 && (fields[0] == "0.0.0.0" || fields[0] == "127.0.0.1" || fields[0] == "::"
                                   || fields[0] == "::1" || fields[0] == "::0")) {
            hosts = fields.mid(1);
        } else if (fields.size() == 1) {
            hosts = fields;
        } else {
            ++skippedRules;
            continue;
        }
        for (const QByteArray &field : hosts) {
            const QByteArray candidate = field.toLower();
            if (isLocalName(candidate))
                continue;
            // A line that is only a public suffix ("co.uk") would block every site under it;
            // a hosts file meant that one name, and a domain list never means a whole suffix.
            if (!validHost(candidate) || suffixes.isPublicSuffix(QString::fromLatin1(candidate))) {
                ++skippedRules;
                continue;
            }
            if (!blocked.contains(candidate)) {
                blocked.insert(candidate);
                ++listDomains;
            }
        }
    }
    network.finish();
}

std::shared_ptr<const BlockRules> BlockRules::load(const QString &directory) {
    auto rules = std::make_shared<BlockRules>();
    rules->blocked = builtIn();
    if (directory.isEmpty())
        return rules;
    const QFileInfoList files = QDir(directory).entryInfoList(QDir::Files | QDir::Readable, QDir::Name);
    for (const QFileInfo &info : files) {
        if (info.fileName().startsWith('.') || info.fileName() == QLatin1String("sources.txt")
            || info.size() > maxListBytes) {
            if (info.size() > maxListBytes)
                qWarning("nodaysidle: filter list %s is over 64 MiB; skipped", qPrintable(info.fileName()));
            continue;
        }
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        rules->parseList(file.readAll());
        ++rules->listFiles;
    }
    return rules;
}

AdBlocker::AdBlocker(const QString &listsDirectory, QObject *parent, bool createDirectory)
    : QWebEngineUrlRequestInterceptor(parent), m_listsDirectory(listsDirectory),
      m_rules(BlockRules::load(QString())) {
    // The public suffix probe behind third-party checks is a QObject: make it here, on the
    // GUI thread, rather than on the IO thread that first asks.
    adfilter::registrableDomain("probe.example");
    m_reloadDebounce.setSingleShot(true);
    m_reloadDebounce.setInterval(500);
    connect(&m_reloadDebounce, &QTimer::timeout, this, &AdBlocker::reloadLists);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_reloadDebounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_reloadDebounce.start(); });
    if (!m_listsDirectory.isEmpty()) {
        if (createDirectory) {
            QDir().mkpath(m_listsDirectory);
            QFile::setPermissions(m_listsDirectory, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        }
        reloadLists();
    }
}

QString AdBlocker::normalizeHost(const QString &urlOrHost) {
    const QString trimmed = urlOrHost.trimmed();
    QString host = trimmed.contains("://") ? QUrl(trimmed).host().toLower() : trimmed.toLower();
    while (host.endsWith('.'))
        host.chop(1);
    return host;
}

QString AdBlocker::blockedDomain(const QString &host) {
    BlockRules core;
    // Shares the built-in set's data; nothing is copied.
    core.blocked = BlockRules::builtIn();
    return QString::fromLatin1(core.match(normalizeHost(host).toLatin1()));
}

QString AdBlocker::matchedDomain(const QString &host, const QString &pageHost) const {
    return QString::fromLatin1(rules()->match(QUrl::toAce(normalizeHost(host)),
                                              pageHost.isEmpty() ? QByteArray() : QUrl::toAce(normalizeHost(pageHost))));
}

std::shared_ptr<const BlockRules> AdBlocker::rules() const {
    QMutexLocker locker(&m_rulesMutex);
    return m_rules;
}

int AdBlocker::listDomains() const { return rules()->listDomains; }
int AdBlocker::listFiles() const { return rules()->listFiles; }
int AdBlocker::networkRules() const { return rules()->networkRules; }
int AdBlocker::cosmeticRules() const { return rules()->cosmeticRules; }
int AdBlocker::skippedRules() const { return rules()->skippedRules; }

QByteArray AdBlocker::cosmeticStylesheet(const QUrl &frameUrl, const QUrl &topUrl) const {
    const QString scheme = frameUrl.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
        return {};
    const QString frameHost = normalizeHost(frameUrl.host());
    if (frameHost.isEmpty())
        return {};
    const QString topHost = topUrl.isValid() ? normalizeHost(topUrl.host()) : QString();
    {
        QMutexLocker locker(&m_mutex);
        if (m_allowedHosts.contains(frameHost))
            return {};
        if (!topHost.isEmpty() && m_allowedHosts.contains(topHost))
            return {};
    }
    const auto active = rules();
    if (active->network.pageException(frameUrl, adfilter::Document | adfilter::ElemHide))
        return {};
    if (topUrl.isValid() && active->network.pageException(topUrl, adfilter::Document | adfilter::ElemHide))
        return {};
    const bool genericHide = active->network.pageException(frameUrl, adfilter::GenericHide)
        || (topUrl.isValid() && active->network.pageException(topUrl, adfilter::GenericHide));
    return active->cosmetic.stylesheetFor(frameHost.toLatin1(), genericHide);
}

void CosmeticSchemeHandler::requestStarted(QWebEngineUrlRequestJob *job) {
    const QUrlQuery query(job->requestUrl());
    const QString key = query.queryItemValue(QStringLiteral("k"), QUrl::FullyDecoded);
    if (m_token.isEmpty() || key != m_token) {
        job->fail(QWebEngineUrlRequestJob::RequestDenied);
        return;
    }
    const QUrl initiator = job->initiator();
    QUrl topUrl;
    const QString topParam = query.queryItemValue(QStringLiteral("top"), QUrl::FullyDecoded);
    if (!topParam.isEmpty()) {
        const QUrl parsed(topParam);
        const QString s = parsed.scheme().toLower();
        if (s == QLatin1String("http") || s == QLatin1String("https"))
            topUrl = parsed;
    }
    const QByteArray css = m_blocker ? m_blocker->cosmeticStylesheet(initiator, topUrl) : QByteArray();
    job->setAdditionalResponseHeaders({
        {QByteArrayLiteral("Cache-Control"), QByteArrayLiteral("no-store")},
        {QByteArrayLiteral("Access-Control-Allow-Origin"), QByteArrayLiteral("*")},
    });
    auto *buf = new QBuffer(job);
    buf->setData(css);
    buf->open(QIODevice::ReadOnly);
    job->reply(QByteArrayLiteral("text/css; charset=utf-8"), buf);
}

std::uint32_t AdBlocker::requestType(QWebEngineUrlRequestInfo::ResourceType type) {
    using Info = QWebEngineUrlRequestInfo;
    switch (type) {
    case Info::ResourceTypeMainFrame:
    case Info::ResourceTypeNavigationPreloadMainFrame:
        return adfilter::Document;
    case Info::ResourceTypeSubFrame:
    case Info::ResourceTypeNavigationPreloadSubFrame:
        return adfilter::Subdocument;
    case Info::ResourceTypeStylesheet:
        return adfilter::Stylesheet;
    // A worker's own script is a script, as in Chromium's extension API.
    case Info::ResourceTypeScript:
    case Info::ResourceTypeWorker:
    case Info::ResourceTypeSharedWorker:
    case Info::ResourceTypeServiceWorker:
        return adfilter::Script;
    case Info::ResourceTypeImage:
    case Info::ResourceTypeFavicon:
        return adfilter::Image;
    case Info::ResourceTypeFontResource:
        return adfilter::Font;
    case Info::ResourceTypeObject:
    case Info::ResourceTypePluginResource:
        return adfilter::Object;
    case Info::ResourceTypeMedia:
        return adfilter::Media;
    // fetch() and XMLHttpRequest share one type in Chromium.
    case Info::ResourceTypeXhr:
        return adfilter::Xhr;
    // <a ping> and navigator.sendBeacon.
    case Info::ResourceTypePing:
        return adfilter::Ping;
    case Info::ResourceTypeWebSocket:
        return adfilter::Websocket;
    case Info::ResourceTypeSubResource:
    case Info::ResourceTypePrefetch:
    case Info::ResourceTypeCspReport:
    case Info::ResourceTypeJson:
    case Info::ResourceTypeUnknown:
        break;
    }
    return adfilter::Other;
}

bool AdBlocker::wouldBlock(const QUrl &url, const QUrl &page, QWebEngineUrlRequestInfo::ResourceType type) const {
    if (type == QWebEngineUrlRequestInfo::ResourceTypeMainFrame)
        return false;
    const QString pageHost = normalizeHost(page.host());
    {
        QMutexLocker locker(&m_mutex);
        if (!pageHost.isEmpty() && m_allowedHosts.contains(pageHost))
            return false;
    }
    return rules()->decide(adfilter::Request::make(url, page, requestType(type)));
}

void AdBlocker::reloadLists() {
    if (m_listsDirectory.isEmpty())
        return;
    // Watch the folder and each file in it, so an edited list is noticed too.
    const QStringList watched = m_watcher.files() + m_watcher.directories();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);
    m_watcher.addPath(m_listsDirectory);
    const QFileInfoList files = QDir(m_listsDirectory).entryInfoList(QDir::Files, QDir::Name);
    for (const QFileInfo &info : files)
        m_watcher.addPath(info.absoluteFilePath());

    const int generation = ++m_loadGeneration;
    auto *watcher = new QFutureWatcher<std::shared_ptr<const BlockRules>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        std::shared_ptr<const BlockRules> loaded = watcher->result();
        // The future keeps its own reference; drop it so the set's last owner is the one
        // that frees it, never the watcher's deleteLater on this thread.
        watcher->setFuture(QFuture<std::shared_ptr<const BlockRules>>());
        if (generation != m_loadGeneration.load()) {
            releaseOffThread(std::move(loaded));  // a newer reload is on its way
            return;
        }
        swapRules(std::move(loaded));
    });
    watcher->setFuture(QtConcurrent::run(&BlockRules::load, m_listsDirectory));
}

void AdBlocker::releaseOffThread(std::shared_ptr<const BlockRules> rules) {
    if (!rules)
        return;
    // Freeing 300,000 domains takes tens of milliseconds. A request still matching against
    // the old set holds a reference for microseconds; waiting it out here keeps the free off
    // the IO thread as well as off this one.
    // The wait is bounded so a reference kept by mistake can never hold a pool thread (and
    // with it, quitting) forever; the set is then freed by whoever lets go last.
    QThreadPool::globalInstance()->start([rules = std::move(rules)]() mutable {
        for (int waited = 0; rules.use_count() > 1 && waited < 5000; ++waited)
            QThread::usleep(200);
        rules.reset();
    });
}

void AdBlocker::swapRules(std::shared_ptr<const BlockRules> next) {
    std::shared_ptr<const BlockRules> previous;
    {
        QMutexLocker locker(&m_rulesMutex);
        previous = std::exchange(m_rules, std::move(next));
    }
    releaseOffThread(std::move(previous));
    emit rulesChanged();
}

void AdBlocker::waitForLists() {
    // The watcher reports through a posted event: deliver it, so the new rules are in place
    // when this returns.
    const auto watchers = findChildren<QFutureWatcherBase *>();
    for (auto *watcher : watchers) {
        watcher->waitForFinished();
        QCoreApplication::sendPostedEvents(watcher);
    }
}

bool AdBlocker::isHostAllowed(const QString &urlOrHost) const {
    const QString host = normalizeHost(urlOrHost);
    if (host.isEmpty())
        return false;
    QMutexLocker locker(&m_mutex);
    return m_allowedHosts.contains(host);
}

void AdBlocker::toggleHostAllowed(const QString &urlOrHost) {
    const QString host = normalizeHost(urlOrHost);
    if (host.isEmpty())
        return;
    {
        QMutexLocker locker(&m_mutex);
        if (m_allowedHosts.contains(host))
            m_allowedHosts.remove(host);
        else
            m_allowedHosts.insert(host);
        m_blockedByHost.remove(host);
    }
    emit changed();
}

int AdBlocker::blockedCount(const QString &urlOrHost) const {
    const QString host = normalizeHost(urlOrHost);
    if (host.isEmpty())
        return 0;
    QMutexLocker locker(&m_mutex);
    return m_blockedByHost.value(host, 0);
}

void AdBlocker::resetBlockedCount(const QString &urlOrHost) {
    const QString host = normalizeHost(urlOrHost);
    if (host.isEmpty())
        return;
    bool hadCount = false;
    {
        QMutexLocker locker(&m_mutex);
        hadCount = m_blockedByHost.take(host) > 0;
    }
    if (hadCount)
        emit changed();
}

void AdBlocker::setHttpsOnly(bool on) {
    if (m_httpsOnly.exchange(on) != on)
        emit httpsOnlyChanged();
}

void AdBlocker::setStripTrackingParams(bool on) {
    if (m_stripTrackingParams.exchange(on) != on)
        emit stripTrackingParamsChanged();
}

void AdBlocker::setSendGpc(bool on) {
    if (m_sendGpc.exchange(on) != on)
        emit sendGpcChanged();
}

QUrl AdBlocker::cleanTrackingUrl(const QUrl &url, bool *changed) {
    if (changed)
        *changed = false;
    const QString scheme = url.scheme().toLower();
    if ((scheme != QLatin1String("http") && scheme != QLatin1String("https")) || !url.hasQuery())
        return url;

    static const QSet<QString> alwaysStrip = {
        QStringLiteral("utm_source"),      QStringLiteral("utm_medium"),
        QStringLiteral("utm_campaign"),    QStringLiteral("utm_term"),
        QStringLiteral("utm_content"),     QStringLiteral("utm_id"),
        QStringLiteral("utm_cid"),         QStringLiteral("utm_reader"),
        QStringLiteral("utm_name"),        QStringLiteral("utm_pubreferrer"),
        QStringLiteral("utm_swu"),         QStringLiteral("fbclid"),
        QStringLiteral("gclid"),           QStringLiteral("dclid"),
        QStringLiteral("gbraid"),          QStringLiteral("wbraid"),
        QStringLiteral("msclkid"),         QStringLiteral("mc_cid"),
        QStringLiteral("mc_eid"),          QStringLiteral("igshid"),
        QStringLiteral("yclid"),           QStringLiteral("_hsenc"),
        QStringLiteral("_hsmi"),
    };

    const QString rawQuery = url.query(QUrl::FullyEncoded);
    if (rawQuery.isEmpty())
        return url;

    const QString host = normalizeHost(url.host());
    const bool stripSi = host == QLatin1String("youtube.com") || host.endsWith(QLatin1String(".youtube.com"))
        || host == QLatin1String("youtu.be") || host.endsWith(QLatin1String(".youtu.be"))
        || host == QLatin1String("open.spotify.com") || host.endsWith(QLatin1String(".open.spotify.com"));

    const QString lowerPath = url.path().toLower();
    const bool keepMktTok = lowerPath.contains(QLatin1String("unsubscribe"))
        || lowerPath.contains(QLatin1String("optout"))
        || lowerPath.contains(QLatin1String("preferences"));

    const QStringList parts = rawQuery.split(QLatin1Char('&'));
    QStringList kept;
    kept.reserve(parts.size());
    bool removed = false;
    for (const QString &part : parts) {
        const qsizetype eq = part.indexOf(QLatin1Char('='));
        const QString rawKey = eq >= 0 ? part.left(eq) : part;
        const QString key = QUrl::fromPercentEncoding(rawKey.toUtf8()).toLower();
        const bool drop = alwaysStrip.contains(key)
            || (key == QLatin1String("mkt_tok") && !keepMktTok)
            || (key == QLatin1String("si") && stripSi);
        if (drop)
            removed = true;
        else
            kept.append(part);
    }
    if (!removed)
        return url;

    QUrl cleaned = url;
    if (kept.isEmpty() || (kept.size() == 1 && kept.first().isEmpty()))
        cleaned.setQuery(QString());
    else
        cleaned.setQuery(kept.join(QLatin1Char('&')), QUrl::StrictMode);
    if (changed)
        *changed = true;
    return cleaned;
}

QString AdBlocker::cleanUrl(const QString &url) {
    const QUrl parsed(url);
    if (!parsed.isValid())
        return url;
    bool changed = false;
    const QUrl cleaned = cleanTrackingUrl(parsed, &changed);
    return changed ? cleaned.toString(QUrl::FullyEncoded) : url;
}

bool AdBlocker::upgradeExempt(const QUrl &url) {
    if (url.port() != -1 && url.port() != 80)
        return true;
    QString host = url.host().toLower();
    while (host.endsWith('.'))
        host.chop(1);
    if (host.isEmpty() || !host.contains('.'))
        return true;
    // An IP address has no certificate to offer in practice; [::1] arrives without brackets.
    if (!QHostAddress(host).isNull())
        return true;
    static const QStringList localSuffixes = {".localhost", ".local", ".lan", ".home", ".home.arpa",
                                              ".internal", ".intranet", ".corp", ".private"};
    for (const QString &suffix : localSuffixes)
        if (host.endsWith(suffix))
            return true;
    return false;
}

AdBlocker::HttpDecision AdBlocker::decideHttp(const QUrl &url, bool isRedirect, QUrl *upgraded) {
    if (!httpsOnly() || url.scheme() != "http" || upgradeExempt(url))
        return HttpDecision::Allow;
    const QString host = normalizeHost(url.host());
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QMutexLocker locker(&m_mutex);
    if (m_httpAllowed.contains(host))
        return HttpDecision::Allow;
    const auto last = m_upgrades.constFind(host);
    // The https page sent the browser straight back to http: upgrading again would loop.
    if (isRedirect && last != m_upgrades.constEnd() && now - last->at < 10000)
        return HttpDecision::Block;
    if (m_upgrades.size() >= 64 && last == m_upgrades.constEnd())
        m_upgrades.clear();
    m_upgrades.insert(host, {url.toString(), now});
    QUrl secure = url;
    secure.setScheme("https");
    secure.setPort(-1);
    *upgraded = secure;
    return HttpDecision::Upgrade;
}

QString AdBlocker::httpFallback(const QString &url) const {
    const QString host = normalizeHost(url);
    if (host.isEmpty())
        return {};
    QMutexLocker locker(&m_mutex);
    if (m_httpAllowed.contains(host))
        return {};
    const auto last = m_upgrades.constFind(host);
    if (last == m_upgrades.constEnd() || QDateTime::currentMSecsSinceEpoch() - last->at > 30000)
        return {};
    return last->from;
}

void AdBlocker::allowHttp(const QString &urlOrHost) {
    const QString host = normalizeHost(urlOrHost);
    if (host.isEmpty())
        return;
    QMutexLocker locker(&m_mutex);
    m_httpAllowed.insert(host);
    m_upgrades.remove(host);
}

QStringList AdBlocker::httpAllowedHosts() const {
    QMutexLocker locker(&m_mutex);
    return QStringList(m_httpAllowed.cbegin(), m_httpAllowed.cend());
}

void AdBlocker::forgetHttp(const QString &host) {
    const QString normalized = normalizeHost(host);
    QMutexLocker locker(&m_mutex);
    m_httpAllowed.remove(normalized);
    m_upgrades.remove(normalized);
}

bool AdBlocker::isHttpAllowed(const QString &urlOrHost) const {
    QMutexLocker locker(&m_mutex);
    return m_httpAllowed.contains(normalizeHost(urlOrHost));
}

AdBlocker::MainFrameAction AdBlocker::decideMainFrame(const QUrl &url, bool isRedirect, QUrl *target) {
    QUrl current = url;
    bool changed = false;
    QUrl upgraded;
    switch (decideHttp(url, isRedirect, &upgraded)) {
    case HttpDecision::Allow:
        break;
    case HttpDecision::Upgrade:
        current = upgraded;
        changed = true;
        break;
    case HttpDecision::Block:
        return MainFrameAction::Block;
    }

    if (stripTrackingParams()) {
        const QString host = normalizeHost(current.host());
        bool paused = false;
        {
            QMutexLocker locker(&m_mutex);
            paused = !host.isEmpty() && m_allowedHosts.contains(host);
        }
        if (!paused) {
            bool stripped = false;
            const QUrl cleaned = cleanTrackingUrl(current, &stripped);
            if (stripped) {
                const QString key = cleaned.toString(QUrl::FullyEncoded);
                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                bool loop = false;
                {
                    QMutexLocker locker(&m_mutex);
                    const auto prev = m_recentStrips.constFind(key);
                    if (isRedirect && prev != m_recentStrips.constEnd() && now - *prev < 5000) {
                        loop = true;
                    } else {
                        if (m_recentStrips.size() >= 64 && prev == m_recentStrips.constEnd())
                            m_recentStrips.clear();
                        m_recentStrips.insert(key, now);
                    }
                }
                if (!loop) {
                    current = cleaned;
                    changed = true;
                }
            }
        }
    }

    if (changed && current != url) {
        if (target)
            *target = current;
        return MainFrameAction::Redirect;
    }
    return MainFrameAction::Allow;
}

bool AdBlocker::shouldSendGpc(const QUrl &requestUrl, const QUrl &firstPartyUrl, bool isMainFrame) const {
    if (!sendGpc())
        return false;
    const QString scheme = requestUrl.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
        return false;
    const QString pageHost = normalizeHost(isMainFrame ? requestUrl.host() : firstPartyUrl.host());
    if (pageHost.isEmpty())
        return true;
    QMutexLocker locker(&m_mutex);
    return !m_allowedHosts.contains(pageHost);
}

void AdBlocker::interceptRequest(QWebEngineUrlRequestInfo &info) {
    const bool isMainFrame = info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame;
    const auto maybeSetGpc = [&] {
        if (shouldSendGpc(info.requestUrl(), info.firstPartyUrl(), isMainFrame))
            info.setHttpHeader("Sec-GPC", "1");
    };
    if (isMainFrame) {
        // Only GET and HEAD are redirected: a redirect would turn a form POST into a GET.
        const QByteArray method = info.requestMethod();
        if (method == "GET" || method == "HEAD") {
            QUrl target;
            switch (decideMainFrame(info.requestUrl(),
                                    info.navigationType() == QWebEngineUrlRequestInfo::NavigationTypeRedirect,
                                    &target)) {
            case MainFrameAction::Allow:
                break;
            case MainFrameAction::Redirect:
                info.redirect(target);
                return;
            case MainFrameAction::Block:
                info.block(true);
                return;
            }
        }
        maybeSetGpc();
        return;
    }
    if (!rules()->decide(adfilter::Request::make(info.requestUrl(), info.firstPartyUrl(),
                                                 requestType(info.resourceType())))) {
        maybeSetGpc();
        return;
    }
    const QString pageHost = normalizeHost(info.firstPartyUrl().host());
    {
        QMutexLocker locker(&m_mutex);
        if (!pageHost.isEmpty() && m_allowedHosts.contains(pageHost))
            return;
        if (!pageHost.isEmpty()) {
            // Counts for pages long closed are never asked for again: keep the table small.
            if (m_blockedByHost.size() >= 256 && !m_blockedByHost.contains(pageHost))
                m_blockedByHost.clear();
            m_blockedByHost[pageHost] += 1;
        }
    }
    info.block(true);
    if (!pageHost.isEmpty() && !m_notifyPending.exchange(true, std::memory_order_acq_rel)) {
        QMetaObject::invokeMethod(this, [this]() {
            m_notifyPending.store(false, std::memory_order_release);
            emit changed();
        }, Qt::QueuedConnection);
    }
}
