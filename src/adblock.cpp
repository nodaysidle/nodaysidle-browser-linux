#include "adblock.h"
#include "sitedata.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHostAddress>
#include <QThread>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>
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

// "ads.example.com." is the same host as "ads.example.com"; without this a trailing dot in a
// page's request would walk past every rule.
QByteArray requestHost(const QUrl &url) {
    QByteArray host = url.host(QUrl::FullyEncoded).toLower().toLatin1();
    while (host.endsWith('.'))
        host.chop(1);
    return host;
}

bool isLocalName(const QByteArray &host) {
    return host == "localhost" || host == "localhost.localdomain" || host == "local" || host == "broadcasthost"
        || host == "0.0.0.0" || host.startsWith("ip6-");
}

// "||host^" with nothing after the separator but options this matcher honours as written.
// Any other option ($script, domain=, a redirect) narrows the rule to something a domain set
// cannot express, so the rule is skipped instead of being widened to the whole domain.
bool parseNetworkRule(const QByteArray &rule, QByteArray *host) {
    if (!rule.startsWith("||"))
        return false;
    const qsizetype caret = rule.indexOf('^', 2);
    if (caret < 0)
        return false;
    const QByteArray rest = rule.mid(caret + 1);
    if (!rest.isEmpty()) {
        if (!rest.startsWith('$'))
            return false;
        for (const QByteArray &option : rest.mid(1).split(',')) {
            const QByteArray o = option.trimmed();
            // Third-party only: the blocker already lets a site load from its own domain.
            if (o != "third-party" && o != "3p" && o != "all" && o != "important")
                return false;
        }
    }
    const QByteArray candidate = rule.mid(2, caret - 2).toLower();
    if (!validHost(candidate))
        return false;
    *host = candidate;
    return true;
}

// The page domains an "@@" rule's options limit it to. Returns false for an option this
// blocker has no way to honour (a redirect, a CSP, "document"), so the rule is skipped.
// Request-type options are read as "any type": letting a little more through on the sites
// the list names is better than breaking them.
bool parseExceptionOptions(const QByteArray &options, ScopedException *scope) {
    static const QSet<QByteArray> types = {"script", "image", "stylesheet", "object", "xmlhttprequest",
                                           "subdocument", "ping", "media", "font", "websocket", "other",
                                           "webrtc", "fetch", "xhr", "css", "frame", "third-party", "3p",
                                           "match-case", "important", "all"};
    bool hasDomainOption = false;
    for (const QByteArray &raw : options.split(',')) {
        const QByteArray option = raw.trimmed();
        if (option.startsWith("domain=")) {
            hasDomainOption = true;
            for (const QByteArray &domain : option.mid(7).split('|')) {
                const QByteArray candidate = domain.trimmed().toLower();
                if (candidate.startsWith('~')) {
                    // "~site" takes a site back out. One this matcher cannot read ("~shop.*")
                    // would widen the exception if it were dropped, so the rule goes instead.
                    const QByteArray excluded = candidate.mid(1);
                    if (!validHost(excluded))
                        return false;
                    scope->exceptSites.append(excluded);
                } else if (validHost(candidate)) {
                    // A site this matcher cannot read ("example.*") only narrows the rule.
                    scope->sites.append(candidate);
                }
            }
            continue;
        }
        // A first-party-only exception changes nothing: first-party requests are never blocked.
        // Skipping it keeps it from turning into "allowed everywhere".
        if (option == "~third-party" || option == "1p" || option == "first-party")
            return false;
        const QByteArray bare = option.startsWith('~') ? option.mid(1) : option;
        if (!types.contains(bare))
            return false;
    }
    // Never widen a domain-scoped exception (e.g. $domain=~foo.com or $domain=example.*)
    // into a global allowlist when no positive domain could be parsed.
    if (hasDomainOption && scope->sites.isEmpty())
        return false;
    return true;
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

QByteArray BlockRules::match(const QByteArray &host, const QByteArray &pageHost) const {
    if (host.isEmpty())
        return {};
    QByteArray found;
    qsizetype start = 0;
    while (start < host.size()) {
        // Views into host: no allocation per suffix on the request path.
        const QByteArray suffix = QByteArray::fromRawData(host.constData() + start, host.size() - start);
        if (!suffix.contains('.'))
            break;
        if (exceptions.contains(suffix))
            return {};
        if (!pageHost.isEmpty() && !scopedExceptions.isEmpty()) {
            const auto scoped = scopedExceptions.constFind(suffix);
            if (scoped != scopedExceptions.constEnd())
                for (const ScopedException &rule : *scoped)
                    if (rule.covers(pageHost))
                        return {};
        }
        if (found.isEmpty() && blocked.contains(suffix))
            found = QByteArray(suffix.constData(), suffix.size());
        const qsizetype dot = host.indexOf('.', start);
        if (dot < 0)
            break;
        start = dot + 1;
    }
    return found;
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
        if (line.isEmpty() || line.startsWith('!') || line.startsWith('#') || line.startsWith('['))
            continue;
        // Cosmetic rules hide page elements; there is no page-side engine for them.
        if (line.contains("##") || line.contains("#@#") || line.contains("#?#") || line.contains("#$#")) {
            ++skippedRules;
            continue;
        }
        QByteArray host;
        if (line.startsWith("@@")) {
            if (parseNetworkRule(line.mid(2), &host)) {
                exceptions.insert(host);
                continue;
            }
            // "@@||host^$options": kept when its options only name sites and request types.
            const QByteArray rule = line.mid(2);
            const qsizetype caret = rule.indexOf('^');
            ScopedException scope;
            if (rule.startsWith("||") && caret > 2 && rule.mid(caret + 1).startsWith('$')
                && validHost(rule.mid(2, caret - 2).toLower())
                && parseExceptionOptions(rule.mid(caret + 2), &scope)) {
                const QByteArray excepted = rule.mid(2, caret - 2).toLower();
                if (scope.sites.isEmpty())
                    exceptions.insert(excepted);
                else
                    scopedExceptions[excepted].append(scope);
            } else {
                ++skippedRules;
            }
            continue;
        }
        if (line.startsWith("||")) {
            if (parseNetworkRule(line, &host)) {
                if (!blocked.contains(host)) {
                    blocked.insert(host);
                    ++listDomains;
                }
            } else {
                ++skippedRules;
            }
            continue;
        }
        if (adblockSyntax) {
            ++skippedRules;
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
}

std::shared_ptr<const BlockRules> BlockRules::load(const QString &directory) {
    auto rules = std::make_shared<BlockRules>();
    rules->blocked = builtIn();
    if (directory.isEmpty())
        return rules;
    const QFileInfoList files = QDir(directory).entryInfoList(QDir::Files | QDir::Readable, QDir::Name);
    for (const QFileInfo &info : files) {
        if (info.fileName().startsWith('.') || info.size() > maxListBytes) {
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
    const QByteArray host = requestHost(info.requestUrl());
    const QByteArray pageHostAce = requestHost(info.firstPartyUrl());
    const QByteArray listed = rules()->match(host, pageHostAce);
    if (listed.isEmpty()) {
        maybeSetGpc();
        return;
    }
    // First party: the page is on the listed domain itself, so insights.hotjar.com can
    // load static.hotjar.com. Comparing the two hosts alone misses that.
    if (pageHostAce == listed || pageHostAce.endsWith("." + listed)) {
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
