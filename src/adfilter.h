#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QSet>
#include <QUrl>
#include <cstdint>
#include <unordered_map>
#include <vector>

// Adblock Plus network rules past "||host^": paths, "|" anchors, "*" wildcards, the "^"
// separator, request types, first/third party, domain=, important, match-case and "@@"
// exceptions. Built once on a worker thread, then only read: the IO thread matches without a
// lock. Lists are untrusted text, so every length is capped and matching never backtracks.
namespace adfilter {

// Request types, as the Adblock option names them. Document, GenericHide and ElemHide only
// occur in "@@" rules, which then apply to the page itself rather than to its requests.
enum Type : std::uint32_t {
    Script = 1u << 0,
    Image = 1u << 1,
    Stylesheet = 1u << 2,
    Xhr = 1u << 3,
    Subdocument = 1u << 4,
    Font = 1u << 5,
    Media = 1u << 6,
    Websocket = 1u << 7,
    Ping = 1u << 8,
    Other = 1u << 9,
    Object = 1u << 10,
    AnyRequest = (1u << 11) - 1,
    Document = 1u << 11,
    GenericHide = 1u << 12,
    ElemHide = 1u << 13,
};

// One request as the rules see it. url is scheme://host[:port]/path?query, without user info
// or fragment; host is lower-case ASCII without a trailing dot; pageHost is the top-level
// page's host (QtWebEngine's firstPartyUrl is the top-level page also for a frame's
// requests), empty when there is none.
struct Request {
    QUrl page;
    QByteArray url;
    QByteArray lowerUrl;
    QByteArray host;
    QByteArray pageHost;
    qsizetype hostStart = 0;
    std::uint32_t type = Other;

    static Request make(const QUrl &url, const QUrl &page, std::uint32_t type);
    // Whether the request leaves the page's site (registrable domains differ). A request
    // with no page has no party.
    bool thirdParty() const;

private:
    mutable int m_thirdParty = -1;
};

// The registrable domain of a lower-case ASCII host ("a.b.example.co.uk" -> "example.co.uk"),
// from the same public suffix list as SiteData::registrableDomain, cached per thread.
QByteArray registrableDomain(const QByteArray &host);

struct Rule {
    struct Segment {
        QByteArray text;
        bool hasSeparator = false;
    };
    QList<Segment> segments;  // the pattern split at "*"
    QList<QByteArray> sites;
    QList<QByteArray> exceptSites;
    std::uint32_t types = AnyRequest;
    std::uint8_t party = 0;  // 0 any, 1 third party only, 2 first party only
    bool hostAnchor = false;
    bool startAnchor = false;
    bool endAnchor = false;
    bool matchCase = false;
    bool important = false;
    bool exception = false;

    bool matches(const Request &request) const;
    bool matchesUrl(const QByteArray &url, qsizetype hostStart, qsizetype hostEnd) const;
    bool matchesPage(const QByteArray &pageHost) const;
};

// Why a rule was not applied; the counts are shown so a list's coverage is never a guess.
enum class Skip { Regex, Option, Unreadable, TooLong, Broad, NonAscii, Count };

class NetworkFilters {
public:
    // Parses one network rule line (with "@@" if an exception). Returns false and fills
    // *reason when the rule is skipped.
    bool add(const QByteArray &line, Skip *reason);
    // Drops the rules "$badfilter" lines name and builds the token index again; call after
    // the last add() and before matching.
    void finish();

    struct Verdict {
        bool block = false;
        bool important = false;
    };
    // The block rules that match: important ones are looked for first.
    Verdict matchBlock(const Request &request) const;
    bool matchException(const Request &request, bool importantOnly) const;
    // "@@...$document", "$generichide" or "$elemhide" rules that cover this page address.
    bool pageException(const QUrl &page, std::uint32_t kind) const;

    // The same answers from a scan of every rule, without the index: the reference the
    // indexed matcher is checked against.
    bool linearMatch(const Request &request, bool exception) const;

    int ruleCount() const { return int(m_rules.size()); }
    int untokenizedCount() const { return m_untokenized; }

private:
    using Bucket = std::vector<std::uint32_t>;
    struct Index {
        std::unordered_map<std::size_t, Bucket> byToken;
        Bucket untokenized;
    };
    bool anyMatch(const Index &index, const Request &request) const;
    void place(Index &index, std::uint32_t rule);

    std::vector<Rule> m_rules;
    // Hashes of each rule's text and of the rules "$badfilter" lines take back.
    std::vector<std::size_t> m_ruleHashes;
    QSet<std::size_t> m_badFilters;
    Index m_block;
    Index m_important;
    Index m_exception;
    Index m_importantException;
    Index m_page;  // exceptions with document, generichide or elemhide
    int m_untokenized = 0;
};

// Cosmetic element hiding ("##selector", "a.com,~b.a.com##selector", "#@#selector").
// Selectors are validated strictly so untrusted filter lists can only hide elements and
// can never break out of a CSS rule, inject scripts/URLs, or use procedural filters.
class CosmeticFilters {
public:
    static bool isCosmeticLine(const QByteArray &line);
    static bool validSelector(const QByteArray &selector);

    // Parses one cosmetic line. Returns false when skipped (procedural, invalid, hostile).
    bool add(const QByteArray &line);

    // Builds the CSS hiding sheet for a lower-case ASCII host (empty when nothing applies).
    QByteArray stylesheetFor(const QByteArray &host, bool genericHide = false) const;

    int ruleCount() const { return m_count; }

private:
    struct Entry {
        QByteArray selector;
        QList<QByteArray> exceptSites;
    };
    QList<QByteArray> m_generic;
    QSet<QByteArray> m_genericSeen;
    QList<Entry> m_negatedGeneric;
    QHash<QByteArray, QList<Entry>> m_bySite;
    QSet<QByteArray> m_globalExceptions;
    QList<Entry> m_negatedExceptions;
    QHash<QByteArray, QList<Entry>> m_siteExceptions;
    int m_count = 0;
};

}  // namespace adfilter
