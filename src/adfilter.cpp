#include "adfilter.h"
#include "sitedata.h"

#include <QByteArrayView>
#include <QGlobalStatic>
#include <QSet>
#include <cstring>

namespace adfilter {

namespace {

// Caps on what one list line may ask of the matcher. The longest rule in EasyList and
// EasyPrivacy (2026-12) is 6,520 bytes, its pattern 135, its domain list 449 entries and its
// wildcards 4; anything far past these is not a filter anyone wrote.
constexpr qsizetype maxLineBytes = 16 * 1024;
constexpr qsizetype maxPatternBytes = 1024;
constexpr int maxWildcards = 16;
constexpr int maxDomains = 1024;

// The registrable-domain cache is per thread and bounded: hosts repeat for every request of
// a page, so a small table answers nearly every lookup.
constexpr int maxCachedDomains = 1024;

bool isTokenChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '%';
}

// "^": anything but a letter, a digit or one of "_-.%"; the end of the address counts too.
bool isSeparator(char c) {
    return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'
             || c == '.' || c == '%');
}

bool isDomainChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_';
}

bool readableDomain(const QByteArray &domain) {
    if (domain.isEmpty() || domain.size() > 253 || domain.startsWith('.') || domain.endsWith('.'))
        return false;
    for (const char c : domain)
        if (!isDomainChar(c))
            return false;
    return true;
}

bool onDomain(const QByteArray &host, const QByteArray &domain) {
    return host == domain
        || (host.size() > domain.size() && host.endsWith(domain) && host.at(host.size() - domain.size() - 1) == '.');
}

std::size_t tokenHash(const char *data, qsizetype size) {
    return qHash(QByteArrayView(data, size), 0);
}

// Tokens that occur in nearly every address make a rule's bucket get looked at for nearly
// every request; a rule is filed under one of them only when it has nothing better.
bool commonToken(QByteArrayView token) {
    static const QSet<QByteArray> common = {"http", "https", "www", "com", "net", "org", "js", "html", "php",
                                            "png", "jpg", "gif", "css", "cdn", "static", "assets", "img", "api"};
    return token.size() <= 1 || common.contains(token.toByteArray());
}

Q_GLOBAL_STATIC(SuffixProbe, sharedSuffixes)

}  // namespace

QByteArray registrableDomain(const QByteArray &host) {
    if (host.isEmpty())
        return host;
    thread_local QHash<QByteArray, QByteArray> cache;
    const auto cached = cache.constFind(host);
    if (cached != cache.constEnd())
        return *cached;
    const QByteArray site = SiteData::registrableDomainWith(QString::fromLatin1(host), *sharedSuffixes).toLatin1();
    if (cache.size() >= maxCachedDomains)
        cache.clear();
    cache.insert(host, site);
    return site;
}

Request Request::make(const QUrl &url, const QUrl &page, std::uint32_t type) {
    Request request;
    request.type = type;
    request.page = page;
    const auto hostOf = [](const QUrl &u) {
        QByteArray host = u.host(QUrl::FullyEncoded).toLower().toLatin1();
        while (host.endsWith('.'))
            host.chop(1);
        return host;
    };
    request.pageHost = hostOf(page);
    const QByteArray scheme = url.scheme().toLower().toLatin1();
    if (scheme != "http" && scheme != "https" && scheme != "ws" && scheme != "wss")
        return request;  // data:, blob: and the browser's own pages are never filtered
    request.host = hostOf(url);
    if (request.host.isEmpty())
        return request;
    request.url = scheme + "://";
    request.hostStart = request.url.size();
    request.url += request.host;
    if (url.port() != -1)
        request.url += ':' + QByteArray::number(url.port());
    const QByteArray rest = url.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority | QUrl::RemoveFragment);
    // The engine always sends a path; QUrl keeps "https://a.example?q" without one.
    if (!rest.startsWith('/'))
        request.url += '/';
    request.url += rest;
    request.lowerUrl = request.url.toLower();
    return request;
}

bool Request::thirdParty() const {
    if (m_thirdParty < 0)
        m_thirdParty = registrableDomain(host) != registrableDomain(pageHost) ? 1 : 0;
    return m_thirdParty == 1;
}

bool Rule::matchesPage(const QByteArray &pageHost) const {
    if (sites.isEmpty() && exceptSites.isEmpty())
        return true;
    if (pageHost.isEmpty())
        return false;
    // The most specific listed domain the page is on decides; on a tie the negation wins.
    qsizetype best = -1;
    bool included = sites.isEmpty();
    for (const QByteArray &site : sites)
        if (site.size() > best && onDomain(pageHost, site)) {
            best = site.size();
            included = true;
        }
    for (const QByteArray &site : exceptSites)
        if (site.size() >= best && onDomain(pageHost, site)) {
            best = site.size();
            included = false;
        }
    return included;
}

bool Rule::matchesUrl(const QByteArray &url, qsizetype hostStart, qsizetype hostEnd) const {
    const qsizetype n = url.size();
    const char *u = url.constData();
    // Position n is the end of the address: only a "^" that ends a segment may stand there.
    const auto at = [&](const Segment &s, qsizetype pos) {
        const qsizetype len = s.text.size();
        if (pos < 0 || pos + len > n + 1)
            return false;
        const char *p = s.text.constData();
        for (qsizetype i = 0; i < len; ++i) {
            const qsizetype k = pos + i;
            if (k == n) {
                if (p[i] != '^' || i != len - 1)
                    return false;
                continue;
            }
            if (p[i] == '^' ? !isSeparator(u[k]) : u[k] != p[i])
                return false;
        }
        return true;
    };
    // Leftmost occurrence at or after from. A segment without "^" is a plain substring
    // (memmem is linear); one with "^" is compared in place, at most pattern-length work per
    // position, and the pattern is capped.
    const auto find = [&](const Segment &s, qsizetype from) -> qsizetype {
        if (from > n)
            return s.text.isEmpty() ? from : -1;
        if (!s.hasSeparator) {
            if (s.text.isEmpty())
                return from;
            const void *hit = memmem(u + from, size_t(n - from), s.text.constData(), size_t(s.text.size()));
            return hit ? static_cast<const char *>(hit) - u : -1;
        }
        for (qsizetype pos = from; pos <= n; ++pos)
            if (at(s, pos))
                return pos;
        return -1;
    };
    const qsizetype last = segments.size() - 1;
    // Segments after the first are placed leftmost, each after the one before: a glob of
    // fixed-length pieces needs no backtracking, so the cost stays linear in the pieces.
    const auto rest = [&](qsizetype first) {
        qsizetype pos = first + segments.at(0).text.size();
        if (last == 0)
            return !endAnchor || pos == n || pos == n + 1;
        for (qsizetype i = 1; i < last; ++i) {
            const qsizetype found = find(segments.at(i), pos);
            if (found < 0)
                return false;
            pos = found + segments.at(i).text.size();
        }
        const Segment &tail = segments.at(last);
        if (!endAnchor)
            return find(tail, pos) >= 0;
        for (const qsizetype end : {n, n + 1}) {
            const qsizetype start = end - tail.text.size();
            if (start >= pos && at(tail, start))
                return true;
        }
        return false;
    };
    const Segment &head = segments.at(0);
    if (hostAnchor) {
        // "||": the pattern starts where the host does or right after one of its dots.
        for (qsizetype p = hostStart; p < hostEnd; ++p)
            if ((p == hostStart || u[p - 1] == '.') && at(head, p) && rest(p))
                return true;
        return false;
    }
    if (startAnchor)
        return at(head, 0) && rest(0);
    if (last == 0 && endAnchor)
        return at(head, n - head.text.size()) || at(head, n + 1 - head.text.size());
    const qsizetype first = find(head, 0);
    return first >= 0 && rest(first);
}

bool Rule::matches(const Request &request) const {
    if (!(types & request.type) || request.url.isEmpty())
        return false;
    if (!matchesUrl(matchCase ? request.url : request.lowerUrl, request.hostStart,
                    request.hostStart + request.host.size()))
        return false;
    if (!matchesPage(request.pageHost))
        return false;
    if (party != 0) {
        if (request.pageHost.isEmpty())
            return false;
        if (request.thirdParty() != (party == 1))
            return false;
    }
    return true;
}

bool NetworkFilters::add(const QByteArray &line, Skip *reason) {
    const auto skip = [reason](Skip why) {
        if (reason)
            *reason = why;
        return false;
    };
    if (line.size() > maxLineBytes)
        return skip(Skip::TooLong);
    for (const char c : line)
        if (static_cast<unsigned char>(c) >= 0x80 || c == '\0')
            return skip(Skip::NonAscii);
    Rule rule;
    rule.exception = line.startsWith("@@");
    const QByteArray body = rule.exception ? line.mid(2) : line;
    if (body.startsWith('/') && (body.endsWith('/') || body.contains("/$")) && body.size() > 2)
        return skip(Skip::Regex);
    const qsizetype dollar = body.lastIndexOf('$');
    QByteArray pattern = dollar >= 0 ? body.left(dollar) : body;
    const QByteArray options = dollar >= 0 ? body.mid(dollar + 1) : QByteArray();

    std::uint32_t positive = 0;
    std::uint32_t negative = 0;
    std::uint32_t pageKinds = 0;
    bool badFilter = false;
    QList<QByteArray> kept;
    if (dollar >= 0) {
        static const QHash<QByteArray, std::uint32_t> typeNames = {
            {"script", Script},       {"image", Image},
            {"stylesheet", Stylesheet}, {"css", Stylesheet},
            {"xmlhttprequest", Xhr},  {"xhr", Xhr},
            {"subdocument", Subdocument}, {"frame", Subdocument},
            {"font", Font},           {"media", Media},
            {"websocket", Websocket}, {"ping", Ping},
            {"beacon", Ping},         {"other", Other},
            {"object", Object},
        };
        for (const QByteArray &raw : options.split(',')) {
            const QByteArray option = raw.trimmed().toLower();
            if (option == "badfilter") {
                badFilter = true;
                continue;
            }
            kept.append(raw);
            const bool negated = option.startsWith('~');
            const QByteArray name = negated ? option.mid(1) : option;
            const auto type = typeNames.constFind(name);
            if (type != typeNames.constEnd()) {
                (negated ? negative : positive) |= *type;
            } else if (name == "third-party" || name == "3p") {
                rule.party = negated ? 2 : 1;
            } else if (name == "first-party" || name == "1p") {
                rule.party = negated ? 1 : 2;
            } else if (option == "all") {
                positive |= AnyRequest;
            } else if (option == "important") {
                rule.important = true;
            } else if (option == "match-case") {
                rule.matchCase = true;
            } else if (rule.exception && (option == "document" || option == "doc")) {
                pageKinds |= Document;
            } else if (rule.exception && (option == "generichide" || option == "ghide")) {
                pageKinds |= GenericHide;
            } else if (rule.exception && (option == "elemhide" || option == "ehide")) {
                pageKinds |= ElemHide;
            } else if (option.startsWith("domain=") || option.startsWith("from=")) {
                const QList<QByteArray> domains = option.mid(option.indexOf('=') + 1).split('|');
                if (domains.size() > maxDomains)
                    return skip(Skip::TooLong);
                for (const QByteArray &entry : domains) {
                    const bool except = entry.startsWith('~');
                    const QByteArray domain = except ? entry.mid(1) : entry;
                    // "example.*", a regex or an empty entry: dropping one would widen either
                    // the rule or, for an exception, what it lets through. The rule goes.
                    if (!readableDomain(domain))
                        return skip(Skip::Unreadable);
                    (except ? rule.exceptSites : rule.sites).append(domain);
                }
            } else {
                // $redirect, $removeparam, $csp, $popup, $document on a block rule and anything
                // unknown: applying the rest without it would act wider than it was written.
                return skip(Skip::Option);
            }
        }
    }
    if (badFilter) {
        QByteArray target = rule.exception ? QByteArray("@@") : QByteArray();
        target += pattern;
        if (!kept.isEmpty())
            target += '$' + kept.join(',');
        m_badFilters.insert(qHash(target, 0));
        return skip(Skip::Option);
    }
    rule.types = positive ? (positive & ~negative) : (AnyRequest & ~negative);
    if (!positive && !negative && pageKinds)
        rule.types = 0;  // "@@||site^$document" is about the page, not its requests
    rule.types |= pageKinds;
    if (!rule.types)
        return skip(Skip::Option);

    if (pattern.startsWith("||")) {
        rule.hostAnchor = true;
        pattern = pattern.mid(2);
    } else if (pattern.startsWith('|')) {
        rule.startAnchor = true;
        pattern = pattern.mid(1);
    }
    if (pattern.endsWith('|')) {
        rule.endAnchor = true;
        pattern.chop(1);
    }
    if (!rule.matchCase) {
        pattern = pattern.toLower();
    } else if (rule.hostAnchor) {
        // Host names have no case; only the rest of a match-case pattern does.
        qsizetype end = 0;
        while (end < pattern.size() && (isDomainChar(pattern.at(end)) || (pattern.at(end) >= 'A' && pattern.at(end) <= 'Z')))
            ++end;
        pattern = pattern.left(end).toLower() + pattern.mid(end);
    }
    while (pattern.contains("**"))
        pattern.replace("**", "*");
    if (pattern.startsWith('*')) {
        pattern = pattern.mid(1);
        rule.hostAnchor = rule.startAnchor = false;
    }
    if (pattern.endsWith('*')) {
        pattern.chop(1);
        rule.endAnchor = false;
    }
    if (pattern.size() > maxPatternBytes || pattern.count('*') > maxWildcards)
        return skip(Skip::TooLong);
    // A rule that matches every address must at least be held to some sites.
    if ((pattern.isEmpty() || pattern == "^") && rule.sites.isEmpty())
        return skip(Skip::Broad);
    if (rule.hostAnchor && pattern.isEmpty())
        return skip(Skip::Broad);
    for (const QByteArray &piece : pattern.split('*'))
        rule.segments.append({piece, piece.contains('^')});
    m_rules.push_back(std::move(rule));
    m_ruleHashes.push_back(qHash(line, 0));
    return true;
}

void NetworkFilters::place(Index &index, std::uint32_t ruleIndex) {
    const Rule &rule = m_rules[ruleIndex];
    QByteArray pattern;
    for (qsizetype i = 0; i < rule.segments.size(); ++i) {
        if (i)
            pattern += '*';
        pattern += rule.segments.at(i).text;
    }
    pattern = pattern.toLower();
    // A token is a whole run of [a-z0-9%] in the pattern whose edges are fixed: not next to
    // a "*", and at an end of the pattern only where an anchor pins that end. Such a run is
    // then a whole token of every address the rule matches, so the rule is only looked at for
    // requests that hold it.
    qsizetype bestStart = -1;
    qsizetype bestLen = 0;
    int bestScore = -1;
    for (qsizetype i = 0; i < pattern.size();) {
        if (!isTokenChar(pattern.at(i))) {
            ++i;
            continue;
        }
        qsizetype j = i;
        while (j < pattern.size() && isTokenChar(pattern.at(j)))
            ++j;
        const bool leftFixed = i > 0 ? pattern.at(i - 1) != '*' : (rule.hostAnchor || rule.startAnchor);
        const bool rightFixed = j < pattern.size() ? pattern.at(j) != '*' : rule.endAnchor;
        if (leftFixed && rightFixed) {
            const QByteArrayView token(pattern.constData() + i, j - i);
            const int score = (commonToken(token) ? 0 : 1000) + int(std::min<qsizetype>(j - i, 100));
            if (score > bestScore) {
                bestScore = score;
                bestStart = i;
                bestLen = j - i;
            }
        }
        i = j;
    }
    if (bestStart < 0) {
        index.untokenized.push_back(ruleIndex);
        ++m_untokenized;
        return;
    }
    index.byToken[tokenHash(pattern.constData() + bestStart, bestLen)].push_back(ruleIndex);
}

void NetworkFilters::finish() {
    if (!m_badFilters.isEmpty()) {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < m_rules.size(); ++i) {
            if (m_badFilters.contains(m_ruleHashes[i]))
                continue;
            if (kept != i) {
                m_rules[kept] = std::move(m_rules[i]);
                m_ruleHashes[kept] = m_ruleHashes[i];
            }
            ++kept;
        }
        m_rules.resize(kept);
        m_ruleHashes.resize(kept);
    }
    for (Index *index : {&m_block, &m_important, &m_exception, &m_importantException, &m_page})
        *index = Index();
    m_untokenized = 0;
    for (std::uint32_t i = 0; i < m_rules.size(); ++i) {
        const Rule &rule = m_rules[i];
        if (rule.exception) {
            if (rule.types & AnyRequest)
                place(rule.important ? m_importantException : m_exception, i);
            if (rule.types & (Document | GenericHide | ElemHide))
                place(m_page, i);
        } else {
            place(rule.important ? m_important : m_block, i);
        }
    }
}

bool NetworkFilters::anyMatch(const Index &index, const Request &request) const {
    if (request.url.isEmpty())
        return false;
    if (!index.byToken.empty()) {
        const QByteArray &url = request.lowerUrl;
        const char *u = url.constData();
        for (qsizetype i = 0; i < url.size();) {
            if (!isTokenChar(u[i])) {
                ++i;
                continue;
            }
            qsizetype j = i;
            while (j < url.size() && isTokenChar(u[j]))
                ++j;
            const auto bucket = index.byToken.find(tokenHash(u + i, j - i));
            if (bucket != index.byToken.end())
                for (const std::uint32_t rule : bucket->second)
                    if (m_rules[rule].matches(request))
                        return true;
            i = j;
        }
    }
    for (const std::uint32_t rule : index.untokenized)
        if (m_rules[rule].matches(request))
            return true;
    return false;
}

NetworkFilters::Verdict NetworkFilters::matchBlock(const Request &request) const {
    if (anyMatch(m_important, request))
        return {true, true};
    return {anyMatch(m_block, request), false};
}

bool NetworkFilters::matchException(const Request &request, bool importantOnly) const {
    return anyMatch(m_importantException, request) || (!importantOnly && anyMatch(m_exception, request));
}

bool NetworkFilters::pageException(const QUrl &page, std::uint32_t kind) const {
    return anyMatch(m_page, Request::make(page, page, kind));
}

bool NetworkFilters::linearMatch(const Request &request, bool exception) const {
    for (const Rule &rule : m_rules)
        if (rule.exception == exception && (rule.types & AnyRequest) && rule.matches(request))
            return true;
    return false;
}

namespace {

bool isCosmeticPrefixChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
        || c == '.' || c == '-' || c == '_' || c == '~' || c == ',';
}

bool validCosmeticHost(const QByteArray &host) {
    if (host.size() < 3 || host.size() > 253 || !host.contains('.'))
        return false;
    if (host.startsWith('.') || host.endsWith('.') || host.startsWith('-') || host.contains(".."))
        return false;
    for (const char c : host) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_'))
            return false;
    }
    return true;
}

bool coveredByAny(const QByteArray &host, const QList<QByteArray> &sites) {
    for (const QByteArray &site : sites)
        if (onDomain(host, site))
            return true;
    return false;
}

bool isIdentStart(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
        || c == '_' || c == '-' || c >= 0x80;
}

}  // namespace

bool CosmeticFilters::isCosmeticLine(const QByteArray &line) {
    const qsizetype hash = line.indexOf('#');
    if (hash < 0 || hash + 1 >= line.size())
        return false;
    for (qsizetype i = 0; i < hash; ++i)
        if (!isCosmeticPrefixChar(line.at(i)))
            return false;
    const QByteArray tail = line.mid(hash);
    return tail.startsWith("##") || tail.startsWith("#@#") || tail.startsWith("#?#")
        || tail.startsWith("#$#") || tail.startsWith("#%#") || tail.startsWith("#@?#")
        || tail.startsWith("#@$#") || tail.startsWith("#@%#");
}

bool CosmeticFilters::validSelector(const QByteArray &selector) {
    if (selector.isEmpty() || selector.size() > 512)
        return false;
    if (selector.startsWith("+js(") || selector.startsWith('^'))
        return false;
    for (const char c : selector) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f)
            return false;
        if (c == '{' || c == '}' || c == '\\' || c == '<' || c == ';' || c == '@')
            return false;
    }
    if (selector.contains("/*") || selector.contains("*/"))
        return false;

    const QByteArray lower = selector.toLower();
    static const char *const forbidden[] = {
        "url(", "expression(", ":has-text(", ":-abp-", ":upward(", ":xpath(",
        ":matches-css", ":matches-path(", ":watch-attr(", ":style(", ":remove(",
        ":min-text-length(", ":others(", ":subject", ":contains(", ":if(",
        ":if-not(", ":matches-attr(", ":matches-media(", ":matches-prop(",
    };
    for (const char *tok : forbidden)
        if (lower.contains(tok))
            return false;

    char quote = 0;
    int parens = 0;
    int brackets = 0;
    bool prevComma = true;
    bool prevCombinator = false;
    for (qsizetype i = 0; i < selector.size(); ++i) {
        const char c = selector.at(i);
        if (quote) {
            if (c == quote)
                quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
            prevComma = false;
            prevCombinator = false;
            continue;
        }
        if (c == '[') {
            ++brackets;
            prevComma = false;
            prevCombinator = false;
            continue;
        }
        if (c == ']') {
            if (brackets == 0)
                return false;
            --brackets;
            continue;
        }
        if (c == '(') {
            ++parens;
            prevComma = false;
            prevCombinator = false;
            continue;
        }
        if (c == ')') {
            if (parens == 0)
                return false;
            --parens;
            continue;
        }
        if (brackets > 0 || parens > 0)
            continue;
        if (c == ' ' || c == '\t')
            continue;
        if (c == ',') {
            if (prevComma || prevCombinator)
                return false;
            prevComma = true;
            continue;
        }
        if (c == '>' || c == '+' || c == '~') {
            if (prevComma || prevCombinator)
                return false;
            prevCombinator = true;
            continue;
        }
        if ((c == '.' || c == '#')
            && (i + 1 >= selector.size() || !isIdentStart(static_cast<unsigned char>(selector.at(i + 1))))) {
            return false;
        }
        prevComma = false;
        prevCombinator = false;
    }
    return quote == 0 && parens == 0 && brackets == 0 && !prevComma && !prevCombinator;
}

bool CosmeticFilters::add(const QByteArray &line) {
    const qsizetype hash = line.indexOf('#');
    if (hash < 0)
        return false;
    const QByteArray prefix = line.left(hash);
    const QByteArray tail = line.mid(hash);
    bool exception = false;
    QByteArray selector;
    if (tail.startsWith("##")) {
        selector = tail.mid(2).trimmed();
    } else if (tail.startsWith("#@#")) {
        exception = true;
        selector = tail.mid(3).trimmed();
    } else {
        return false;
    }
    if (!validSelector(selector))
        return false;

    QList<QByteArray> sites;
    QList<QByteArray> exceptSites;
    if (!prefix.isEmpty()) {
        for (const QByteArray &part : prefix.split(',')) {
            const QByteArray item = part.trimmed().toLower();
            if (item.isEmpty())
                return false;
            const bool neg = item.startsWith('~');
            const QByteArray host = neg ? item.mid(1) : item;
            if (!validCosmeticHost(host))
                return false;
            (neg ? exceptSites : sites).append(host);
        }
    }

    if (exception) {
        if (sites.isEmpty() && exceptSites.isEmpty()) {
            m_globalExceptions.insert(selector);
        } else if (sites.isEmpty()) {
            m_negatedExceptions.append({selector, exceptSites});
        } else {
            for (const QByteArray &site : sites)
                m_siteExceptions[site].append({selector, exceptSites});
        }
        ++m_count;
        return true;
    }

    if (sites.isEmpty() && exceptSites.isEmpty()) {
        if (!m_genericSeen.contains(selector)) {
            m_genericSeen.insert(selector);
            m_generic.append(selector);
            ++m_count;
        }
        return true;
    }
    if (sites.isEmpty()) {
        m_negatedGeneric.append({selector, exceptSites});
        ++m_count;
        return true;
    }
    for (const QByteArray &site : sites)
        m_bySite[site].append({selector, exceptSites});
    ++m_count;
    return true;
}

QByteArray CosmeticFilters::stylesheetFor(const QByteArray &host, bool genericHide) const {
    if (host.isEmpty())
        return {};
    QSet<QByteArray> localExceptions;
    for (const Entry &entry : m_negatedExceptions)
        if (!coveredByAny(host, entry.exceptSites))
            localExceptions.insert(entry.selector);
    if (!m_siteExceptions.isEmpty()) {
        for (qsizetype start = 0; start < host.size();) {
            const QByteArray suffix = QByteArray::fromRawData(host.constData() + start, host.size() - start);
            if (!suffix.contains('.'))
                break;
            const auto it = m_siteExceptions.constFind(suffix);
            if (it != m_siteExceptions.constEnd())
                for (const Entry &entry : *it)
                    if (!coveredByAny(host, entry.exceptSites))
                        localExceptions.insert(entry.selector);
            const qsizetype dot = host.indexOf('.', start);
            if (dot < 0)
                break;
            start = dot + 1;
        }
    }

    const auto excepted = [&](const QByteArray &sel) {
        return m_globalExceptions.contains(sel) || localExceptions.contains(sel);
    };

    QByteArray css;
    QSet<QByteArray> emitted;
    const auto emitSel = [&](const QByteArray &sel) {
        if (excepted(sel) || emitted.contains(sel))
            return;
        emitted.insert(sel);
        css.append(sel);
        css.append("{display:none!important}\n");
    };

    if (!genericHide) {
        for (const QByteArray &sel : m_generic)
            emitSel(sel);
        for (const Entry &entry : m_negatedGeneric)
            if (!coveredByAny(host, entry.exceptSites))
                emitSel(entry.selector);
    }

    if (!m_bySite.isEmpty()) {
        for (qsizetype start = 0; start < host.size();) {
            const QByteArray suffix = QByteArray::fromRawData(host.constData() + start, host.size() - start);
            if (!suffix.contains('.'))
                break;
            const auto it = m_bySite.constFind(suffix);
            if (it != m_bySite.constEnd())
                for (const Entry &entry : *it)
                    if (!coveredByAny(host, entry.exceptSites))
                        emitSel(entry.selector);
            const qsizetype dot = host.indexOf('.', start);
            if (dot < 0)
                break;
            start = dot + 1;
        }
    }
    return css;
}

}  // namespace adfilter
