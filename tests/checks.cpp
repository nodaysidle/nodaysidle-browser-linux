// Automated checks for the parts of the browser that run without a window: URL handling,
// history, the password clipboard, the ad blocker's matching and the theme's contrast.
// Run by scripts/validate.sh in a scratch profile; exits non-zero on the first failing group.

#include "adblock.h"
#include "backend.h"
#include "prefs.h"
#include "sitedata.h"
#include "theme.h"

#include <QClipboard>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QMap>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace {

int failures = 0;
int passes = 0;

void check(bool ok, const QString &what) {
    if (ok) {
        ++passes;
        return;
    }
    ++failures;
    std::fprintf(stderr, "FAIL %s\n", qPrintable(what));
}

void checkEq(const QString &got, const QString &want, const QString &what) {
    check(got == want, what + QString(": got \"%1\", want \"%2\"").arg(got, want));
}

// --- URL handling --------------------------------------------------------------------

void urlChecks(Backend &b) {
    checkEq(b.normalizeUrl(""), "about:blank", "empty input");
    checkEq(b.normalizeUrl("github.com"), "https://github.com", "bare domain gets https");
    checkEq(b.normalizeUrl("  example.org/a?b=c  "), "https://example.org/a?b=c", "trimmed, path kept");
    checkEq(b.normalizeUrl("localhost:3000"), "http://localhost:3000", "localhost is plain http");
    checkEq(b.normalizeUrl("192.168.1.10/admin"), "http://192.168.1.10/admin", "IPv4 literal is plain http");
    checkEq(b.normalizeUrl("HTTPS://Example.com"), "https://Example.com", "scheme lower-cased only");
    checkEq(b.normalizeUrl("xn--bcher-kva.example"), "https://xn--bcher-kva.example", "punycode TLD label");
    // Things that must never be navigated to as typed.
    for (const QString &hostile : {QStringLiteral("javascript:alert(1)"), QStringLiteral("data:text/html,<b>x</b>"),
                                   QStringLiteral("view-source:https://a.com"), QStringLiteral("chrome://settings")}) {
        check(b.normalizeUrl(hostile).startsWith("https://duckduckgo.com/?q="),
              "searched, not opened: " + hostile + " -> " + b.normalizeUrl(hostile));
    }
    checkEq(QUrl(b.normalizeUrl("what is qt")).toString(QUrl::FullyEncoded), "https://duckduckgo.com/?q=what%20is%20qt",
            "words are a search");

    // splitUrl: the highlighted host must be the one Chromium connects to.
    const auto host = [&b](const QString &url) { return b.splitUrl(url).value("host").toString(); };
    checkEq(host("https://example.com/path"), "example.com", "plain host");
    checkEq(host("https://bank.com@evil.net/login"), "evil.net", "userinfo cannot spoof the host");
    checkEq(host("https://a@b@evil.net"), "evil.net", "last @ wins");
    checkEq(host("http://[::1]:8080/x"), "[::1]", "IPv6 literal");
    checkEq(host("https://example.com:8443"), "example.com", "port is not host");
    checkEq(host("about:blank"), "", "no host outside http(s)");

    // Addresses handed over by another launch go through normalizeAddress too.
    checkEq(Backend::normalizeAddress("https://a.com/x\nhttps://b.com"), "https://a.com/xhttps://b.com",
            "a line break cannot split one address into two");
    checkEq(Backend::normalizeAddress("qrc:/home.html"), "qrc:/home.html", "the start page opens by address");
    check(Backend::normalizeAddress("qrc:/Main.qml").startsWith("https://duckduckgo.com/?q="),
          "other internal pages are searched, not opened");
    check(Backend::normalizeAddress("file:///etc/hostname") == "file:///etc/hostname", "a file address opens");
}

// --- History -------------------------------------------------------------------------

void historyChecks(Backend &b) {
    b.clearHistory();
    b.recordVisit("https://a.example/", "Alpha");
    b.recordVisit("https://a.example/", "");            // reload keeps the title
    b.recordVisit("https://b.example/", "Bravo page");
    b.recordVisit("qrc:/home.html", "Start");             // not recorded
    b.recordVisit("file:///etc/passwd", "local file");    // not recorded
    const QVariantList all = b.searchHistory("", 50);
    check(all.size() == 2, QString("two visits recorded, got %1").arg(all.size()));
    checkEq(all.value(0).toMap().value("url").toString(), "https://b.example/", "newest first");
    checkEq(all.value(1).toMap().value("title").toString(), "Alpha", "reload kept the title");
    check(b.searchHistory("bravo", 10).size() == 1, "search matches titles case-insensitively");
    check(b.suggest("", 10).isEmpty(), "no suggestions for an empty query");
    check(b.suggest("a.ex", 10).size() == 1, "suggest matches URLs");

    b.flushHistory();
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/history.json";
    check((QFile::permissions(path) & (QFile::ReadGroup | QFile::ReadOther)) == 0, "history.json is private");

    b.clearHistory();
    check(b.searchHistory("", 10).isEmpty(), "clear empties history");
    b.recordVisit("https://c.example/", "Charlie");
    b.undoClearHistory();
    const QVariantList restored = b.searchHistory("", 10);
    check(restored.size() == 3, QString("undo restores and keeps the new visit, got %1").arg(restored.size()));
    checkEq(restored.value(0).toMap().value("url").toString(), "https://c.example/", "visit after clear is newest");

    for (int i = 0; i < 5100; ++i)
        b.recordVisit(QString("https://n%1.example/").arg(i), "n");
    check(b.searchHistory("", 6000).size() == 5000, "history is capped at 5000");
    b.clearHistory();
    b.flushHistory();
}

// A damaged history file is moved aside, never overwritten.
void corruptFileCheck(const QString &dataDir) {
    QFile f(dataDir + "/history.json");
    check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write corrupt history fixture");
    f.write("{not a list");
    f.close();
    {
        Backend b;
        b.flushHistory();
    }
    const QStringList kept = QDir(dataDir).entryList({"history.json.corrupt-*"}, QDir::Files);
    check(kept.size() == 1, QString("corrupt history kept aside, found %1").arg(kept.size()));
    for (const QString &name : kept)
        QFile::remove(dataDir + "/" + name);
}

// A private window's stores read the data folder and write nothing to it: not history, the
// session, bookmarks, settings or the vault, and a damaged file is not even moved aside.
QMap<QString, QByteArray> snapshot(const QString &dir) {
    QMap<QString, QByteArray> files;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile f(path);
        files.insert(path, f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<unreadable>"));
    }
    return files;
}

void privateSessionChecks(const QString &dataDir) {
    const auto put = [&](const QString &name, const QByteArray &bytes) {
        QFile f(dataDir + "/" + name);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write fixture " + name);
        f.write(bytes);
    };
    put("history.json", R"([{"url":"https://seen.example/","title":"Seen","time":1}])");
    put("bookmarks.json", "{damaged");
    put("session.json", R"({"urls":["https://open.example/"],"index":0})");
    put("settings.json", R"({"zoom":[["zoom.example",1.5]],"searchEngine":"kagi"})");
    put(".bookmarks_unseeded", "");
    const auto before = snapshot(dataDir);
    {
        Backend b(true);
        check(b.privateSession(), "the backend knows it is private");
        check(b.sessionTabs().isEmpty(), "a private window does not restore the normal window's tabs");
        check(b.suggest("seen", 5).isEmpty(), "a private window does not suggest the normal history");
        b.recordVisit("https://private.example/", "Private");
        check(b.suggest("private", 5).isEmpty(), "a private visit is not recorded, not even in memory");
        check(b.visitedOrigins().contains("https://private.example"),
              "a private visit's origin is known in memory, so a site clear reaches its storage");
        check(b.addImportedHistory({QVariantMap{{"url", "https://imported.example/"}, {"title", "I"}, {"time", 1}}}) == 0,
              "a private window imports no history");
        b.toggleBookmark("Private", "https://private.example/");
        check(!b.isBookmarked("https://private.example/"), "a private window does not add a bookmark");
        b.saveSession({QString("https://private.example/")}, 0);
        b.flushHistory();
        Preferences p(dataDir + "/settings.json", nullptr, true);
        checkEq(p.searchEngine(), "kagi", "a private window reads the normal settings");
        p.setZoomFor("https://zoom.example/", 2.0);
        p.setSearchEngine("brave");
        checkEq(p.searchEngine(), "brave", "a setting changes in the private window itself");
        p.flush();
    }
    QCoreApplication::processEvents();
    const auto after = snapshot(dataDir);
    check(after == before, QString("a private window writes nothing to the data folder (%1 files before, %2 after)")
                               .arg(before.size()).arg(after.size()));
    {
        // The same steps in a normal window do write, so the check above can fail.
        Backend b;
        b.saveSession({QString("https://normal.example/")}, 0);
    }
    check(snapshot(dataDir) != before, "a normal window does write (the check above is not vacuous)");
    for (const char *name : {"history.json", "bookmarks.json", "session.json", "settings.json", ".bookmarks_unseeded"})
        QFile::remove(dataDir + "/" + QString::fromLatin1(name));
    for (const QString &name : QDir(dataDir).entryList({"*.corrupt-*"}, QDir::Files))
        QFile::remove(dataDir + "/" + name);
}

// A history file that is there but cannot be read is left alone: nothing saves over it.
void unreadableFileCheck(const QString &dataDir) {
    const QString path = dataDir + "/history.json";
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write history fixture");
        f.write(R"([{"url":"https://kept.example/","title":"Kept","time":1}])");
    }
    QFile::setPermissions(path, QFileDevice::Permissions());
    QFile probe(path);
    if (probe.open(QIODevice::ReadOnly)) {
        // Running as root: permissions do not stop the read, so there is nothing to test.
        probe.close();
    } else {
        Backend b;
        b.recordVisit("https://new.example/", "New");
        b.flushHistory();
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
        QFile f(path);
        check(f.open(QIODevice::ReadOnly) && f.readAll().contains("kept.example"),
              "an unreadable history file is not overwritten");
    }
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    QFile::remove(path);
}

// --- Settings store and per-site zoom ------------------------------------------------

void prefsChecks(const QString &dataDir) {
    const QString path = dataDir + "/settings-check.json";
    QFile::remove(path);
    {
        Preferences p(path);
        check(p.zoomFor("https://example.com/") == 1.0, "no zoom stored gives 100%");
        check(p.setZoomFor("https://Example.com./a?b", 1.5) == 1.5, "zoom stored");
        check(p.zoomFor("http://example.com/other") == 1.5, "zoom is per host, any scheme or path");
        check(p.zoomFor("https://www.example.com/") == 1.0, "a subdomain is its own site");
        check(p.setZoomFor("https://big.example/", 9.0) == 5.0, "zoom clamped to 500%");
        check(p.setZoomFor("https://small.example/", 0.1) == 0.25, "zoom clamped to 25%");
        check(p.setZoomFor("https://round.example/", 1.234) == 1.23, "zoom rounded down to whole percent");
        check(p.setZoomFor("https://round.example/", 1.236) == 1.24, "zoom rounded up to whole percent");
        p.setZoomFor("http://[::1]:8080/", 1.75);
        check(p.setZoomFor("https://nan.example/", std::nan("")) == 1.0, "a broken value is 100%");
        p.setZoomFor("qrc:/home.html", 2.0);
        p.setZoomFor("file:///tmp/x.html", 2.0);
        check(p.zoomFor("qrc:/home.html") == 1.0 && p.zoomFor("file:///tmp/x.html") == 1.0,
              "the start page and files keep no zoom");
        // Non-web addresses that do have a host keep no zoom either.
        for (const char *other : {"ftp://h.example/", "file://server/share/x.html", "chrome://gpu/", "devtools://devtools/x"}) {
            p.setZoomFor(other, 2.0);
            check(p.zoomFor(other) == 1.0 && p.zoomHost(other).isEmpty(), QString("no zoom for %1").arg(other));
        }
        checkEq(p.zoomHost("https://A.Example/x"), "a.example", "zoom host is the lower-cased host");
        check(p.httpsOnly(), "HTTPS-only is on by default");
        p.setHttpsOnly(false);
        p.setZoomFor("https://round.example/", 1.0);
        check(p.zoomFor("https://round.example/") == 1.0, "100% removes the entry");
    }
    {
        QFile f(path);
        check(f.exists(), "settings written at destruction");
        // ReadUser/WriteUser mirror the owner bits for the current user: compare the rest.
        const QFileDevice::Permissions mode = f.permissions() & ~(QFile::ReadUser | QFile::WriteUser | QFile::ExeUser);
        check(mode == (QFile::ReadOwner | QFile::WriteOwner), "settings file is 0600");
        Preferences p(path);
        check(p.zoomFor("https://example.com/") == 1.5, "zoom survives a restart");
        check(p.zoomFor("https://round.example/") == 1.0, "a removed zoom stays removed");
        check(!p.httpsOnly(), "turning HTTPS-only off is saved");
        check(p.zoomFor("http://[::1]:8080/") == 1.75, "an IPv6 host's zoom survives a restart");
        check(p.zoomFor("https://big.example/") == 5.0, "clamped zoom saved as clamped");
        for (int i = 0; i < Preferences::maxZoomHosts + 10; ++i)
            p.setZoomFor(QString("https://h%1.example/").arg(i), 1.25);
        check(p.zoomFor("https://example.com/") == 1.0, "the least recently changed host goes first past the cap");
        check(p.zoomFor(QString("https://h%1.example/").arg(Preferences::maxZoomHosts + 9)) == 1.25,
              "the newest host is kept past the cap");
    }
    {
        Preferences p(path);
        check(p.zoomFor("https://h0.example/") == 1.0 && p.zoomFor("https://h509.example/") == 1.25,
              "the cap holds after a restart");
    }
    // Unknown keys from a newer build survive a save.
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write settings fixture");
        f.write(R"({"future":"kept","zoom":[["a.example",2]]})");
    }
    {
        Preferences p(path);
        p.setZoomFor("https://b.example/", 1.5);
    }
    {
        QFile f(path);
        check(f.open(QIODevice::ReadOnly) && f.readAll().contains("\"future\""), "unknown settings are kept");
    }
    // A damaged file is set aside, not lost.
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write damaged settings fixture");
        f.write("{not json");
    }
    {
        Preferences p(path);
        check(!p.setAside().isEmpty() && QFile::exists(dataDir + "/" + p.setAside()), "damaged settings set aside");
        check(p.zoomFor("https://a.example/") == 1.0, "defaults after a damaged file");
        QFile::remove(dataDir + "/" + p.setAside());
    }
    // A file that cannot be read is never saved over.
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write settings fixture");
        f.write(R"({"zoom":[["kept.example",2]]})");
    }
    // Writable but not readable (0200): only the read-only guard keeps it from being saved over.
    QFile::setPermissions(path, QFile::WriteOwner);
    QFile probe(path);
    if (!probe.open(QIODevice::ReadOnly)) {
        {
            Preferences p(path);
            check(p.readOnly(), "unreadable settings are read-only");
            p.setZoomFor("https://new.example/", 2.0);
        }
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
        QFile f(path);
        check(f.open(QIODevice::ReadOnly) && f.readAll().contains("kept.example"), "unreadable settings not overwritten");
    }
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    QFile::remove(path);
}

// --- Search engine (F08) -------------------------------------------------------------

void searchChecks(const QString &dataDir) {
    // Valid and refused custom templates.
    for (const char *good : {"https://example.com/search?q=%s", "https://search.example/%s", "https://a.example:8443/s?x=1&q=%s&y=2",
                             "https://example.com/?q=%s&t=%25"}) {
        check(Preferences::validSearchTemplate(good), QString("template accepted: %1").arg(good));
    }
    for (const char *bad : {"", "http://example.com/?q=%s", "https://example.com/?q=", "https://example.com/?q=%s&r=%s",
                            "https://%s.example/", "https://user:pw@example.com/?q=%s", "javascript:%s", "https:///?q=%s",
                            "ftp://example.com/%s", "https://example.com%s", "file:///tmp/%s",
                            "https://@example.com/?q=%s", "https://example.com#/%s", "https://example.com/?q=%%s",
                            "https://example.com/?q=%25s"}) {
        check(!Preferences::validSearchTemplate(bad), QString("template refused: %1").arg(bad));
    }
    check(!Preferences::validSearchTemplate("https://example.com/?q=%s&p=" + QString(2100, 'a')), "an overlong template is refused");

    // The query is percent-encoded into the template, never interpreted.
    const QString t = "https://example.com/?q=%s&t=%25";
    checkEq(Preferences::searchUrl(t, "c++"), "https://example.com/?q=c%2B%2B&t=%25", "plus signs stay plus signs");
    checkEq(Preferences::searchUrl(t, "a&b #1"), "https://example.com/?q=a%26b%20%231&t=%25", "& and # stay in the query");
    checkEq(Preferences::searchUrl(t, "ñandú 東京"), "https://example.com/?q=%C3%B1and%C3%BA%20%E6%9D%B1%E4%BA%AC&t=%25",
            "non-ASCII is UTF-8");
    checkEq(Preferences::searchUrl(t, "%s"), "https://example.com/?q=%25s&t=%25", "a typed %s is text");
    checkEq(Preferences::searchUrl("http://bad/%s", "x"), "https://duckduckgo.com/?q=x", "a bad template falls back to the default");
    checkEq(Preferences::searchUrl(QString(), "x y"), "https://duckduckgo.com/?q=x%20y", "no template is the default");

    const QString path = dataDir + "/settings-search.json";
    QFile::remove(path);
    {
        Preferences p(path);
        checkEq(p.searchEngine(), "duckduckgo", "DuckDuckGo by default");
        checkEq(p.searchTemplate(), Preferences::defaultSearchTemplate(), "default template");
        check(p.searchEngines().size() >= 4, "several engines to pick from");
        p.setSearchEngine("nonsense");
        checkEq(p.searchEngine(), "duckduckgo", "an unknown engine is ignored");
        p.setSearchEngine("custom");
        checkEq(p.searchEngine(), "duckduckgo", "custom without a template is ignored");
        check(!p.setCustomSearch("http://example.com/?q=%s"), "an http template is refused");
        checkEq(p.searchEngine(), "duckduckgo", "a refused template changes nothing");
        p.setSearchEngine("brave");
        checkEq(p.searchTemplate(), "https://search.brave.com/search?q=%s", "Brave chosen");
        check(p.blockAutoplay() == false && p.webrtcPublicOnly() == true, "autoplay allowed and WebRTC public-only by default");
        p.setBlockAutoplay(true);
        p.setWebrtcPublicOnly(false);

        Backend b;
        b.setSearchTemplate(p.searchTemplate());
        checkEq(b.normalizeUrl("what is qt"), "https://search.brave.com/search?q=what%20is%20qt", "the address bar searches with Brave");
        checkEq(b.normalizeUrl("github.com"), "https://github.com", "an address is still an address");
        check(b.normalizeUrl("javascript:alert(1)").startsWith("https://search.brave.com/search?q=javascript%3A"),
              "a hostile address is a search with the chosen engine");
        check(Backend::normalizeAddress("./.", p.searchTemplate(), false).startsWith("https://search.brave.com/search?q=.%2F."),
              "a forwarded relative path is searched, not resolved in the receiver's working directory");
        check(Backend::normalizeAddress("./.").startsWith("file://"), "a local relative path opens as a file");
        check(p.setCustomSearch("  https://kagi.example/search?q=%s  "), "a custom template is kept");
        checkEq(p.searchEngine(), "custom", "custom selected");
    }
    {
        QFile f(path);
        const QFileDevice::Permissions mode = f.permissions() & ~(QFile::ReadUser | QFile::WriteUser | QFile::ExeUser);
        check(mode == (QFile::ReadOwner | QFile::WriteOwner), "settings file is still 0600");
        Preferences p(path);
        checkEq(p.searchTemplate(), "https://kagi.example/search?q=%s", "the custom engine survives a restart");
        check(p.blockAutoplay() && !p.webrtcPublicOnly(), "autoplay and WebRTC choices survive a restart");
    }
    // A hand-edited file with a broken custom template reads as the default, never as empty.
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write search fixture");
        f.write(R"({"searchEngine":"custom","customSearch":"http://evil.example/?q=%s"})");
    }
    {
        Preferences p(path);
        checkEq(p.searchEngine(), "duckduckgo", "a broken stored template falls back to the default");
        checkEq(p.searchTemplate(), Preferences::defaultSearchTemplate(), "and searches with it");
    }
    QFile::remove(path);
}

// --- Password clipboard --------------------------------------------------------------

void clipboardChecks(Backend &b) {
    QClipboard *cb = QGuiApplication::clipboard();
    b.copySecret("hunter2");
    checkEq(cb->text(), "hunter2", "secret copied");
    check(cb->mimeData() && cb->mimeData()->data("x-kde-passwordManagerHint") == "secret",
          "secret is marked for clipboard managers");
    b.clearSecretClipboard();
    check(cb->text().isEmpty(), "secret cleared");

    b.copySecret("hunter2");
    cb->setText("something the user copied");
    b.clearSecretClipboard();
    checkEq(cb->text(), "something the user copied", "a later copy survives the clear");
    cb->clear();
}

// --- Ad blocker ----------------------------------------------------------------------

void adblockChecks() {
    checkEq(AdBlocker::blockedDomain("doubleclick.net"), "doubleclick.net", "listed domain");
    checkEq(AdBlocker::blockedDomain("stats.g.doubleclick.net"), "doubleclick.net", "subdomain of a listed domain");
    checkEq(AdBlocker::blockedDomain("notdoubleclick.net"), "", "suffix without a dot is not a match");
    checkEq(AdBlocker::blockedDomain("example.com"), "", "unlisted domain");
    checkEq(AdBlocker::blockedDomain(""), "", "empty host");
    checkEq(AdBlocker::normalizeHost("HTTPS://WWW.Example.com/x"), "www.example.com", "host from URL");
    checkEq(AdBlocker::normalizeHost("ads.example.com."), "ads.example.com", "a trailing dot is the same host");
    checkEq(AdBlocker::blockedDomain("stats.doubleclick.net."), "doubleclick.net", "trailing dot does not escape the list");

    // The three list formats, exceptions, and rules this blocker cannot honour.
    BlockRules r;
    r.parseList("# hosts file\n0.0.0.0 tracker.one\n127.0.0.1 tracker.two # note\n0.0.0.0 localhost\n:: ip6.three\n");
    checkEq(QString::fromLatin1(r.match("tracker.one")), "tracker.one", "hosts file 0.0.0.0 entry");
    checkEq(QString::fromLatin1(r.match("cdn.tracker.two")), "tracker.two", "hosts file entry covers subdomains");
    checkEq(QString::fromLatin1(r.match("ip6.three")), "ip6.three", "hosts file :: entry");
    checkEq(QString::fromLatin1(r.match("localhost")), "", "local names are never blocked");

    BlockRules abp;
    abp.parseList("[Adblock Plus 2.0]\n! comment\n||ads.four^\n||pixel.five^$third-party\n"
                  "||only.scripts^$script\n@@||ok.ads.four^\nexample.com##.banner\n/banner/*\n");
    checkEq(QString::fromLatin1(abp.match("x.ads.four")), "ads.four", "||host^ rule");
    checkEq(QString::fromLatin1(abp.match("pixel.five")), "pixel.five", "$third-party rule (always third party here)");
    checkEq(QString::fromLatin1(abp.match("only.scripts")), "", "a rule limited to some request types is skipped");
    checkEq(QString::fromLatin1(abp.match("ok.ads.four")), "", "@@ exception wins");
    checkEq(QString::fromLatin1(abp.match("deep.ok.ads.four")), "", "@@ exception covers its subdomains");
    check(abp.skippedRules >= 2, QString("unsupported rules are counted, got %1").arg(abp.skippedRules));

    // Site-scoped exceptions, as EasyPrivacy writes them to keep a site's sign-in or player working.
    BlockRules scoped;
    scoped.parseList("[Adblock Plus 2.0]\n||nr-data.net^\n@@||bam.nr-data.net^$xmlhttprequest,domain=abema.tv|~x.abema.tv\n"
                     "||amplitude.com^\n@@||analytics.amplitude.com^$~third-party\n"
                     "||clearbit.com^\n@@||autocomplete.clearbit.com^$xmlhttprequest\n"
                     "||redirected.example^\n@@||redirected.example^$redirect=noop.js\n");
    checkEq(QString::fromLatin1(scoped.match("bam.nr-data.net", "abema.tv")), "", "scoped exception on its site");
    checkEq(QString::fromLatin1(scoped.match("bam.nr-data.net", "www.abema.tv")), "", "scoped exception on a subdomain of its site");
    checkEq(QString::fromLatin1(scoped.match("bam.nr-data.net", "other.example")), "nr-data.net", "scoped exception elsewhere still blocks");
    checkEq(QString::fromLatin1(scoped.match("bam.nr-data.net", "notabema.tv")), "nr-data.net", "site match needs a dot boundary");
    checkEq(QString::fromLatin1(scoped.match("bam.nr-data.net")), "nr-data.net", "scoped exception without a page");
    checkEq(QString::fromLatin1(scoped.match("analytics.amplitude.com", "x.example")), "amplitude.com",
            "a first-party-only exception does not allow third-party loads");
    checkEq(QString::fromLatin1(scoped.match("autocomplete.clearbit.com", "x.example")), "",
            "an exception limited to request types applies to every type");
    checkEq(QString::fromLatin1(scoped.match("redirected.example", "x.example")), "redirected.example",
            "an exception with an option this blocker cannot honour is skipped");

    BlockRules plain;
    plain.parseList("six.example\nseven.example\nnot a domain\n");
    checkEq(QString::fromLatin1(plain.match("six.example")), "six.example", "plain domain list");
    checkEq(QString::fromLatin1(plain.match("not")), "", "junk lines are ignored");

    // A folder of lists, read off the GUI thread, on top of the built-in core.
    QTemporaryDir lists;
    {
        QFile f(lists.path() + "/mine.txt");
        check(f.open(QIODevice::WriteOnly), "write list fixture");
        f.write("0.0.0.0 tracker.eight\n");
    }
    AdBlocker blocker(lists.path());
    blocker.waitForLists();
    checkEq(blocker.matchedDomain("a.tracker.eight"), "tracker.eight", "a list in the folder is used");
    checkEq(blocker.matchedDomain("doubleclick.net"), "doubleclick.net", "the built-in core stays on");
    check(blocker.listFiles() == 1, QString("one list file counted, got %1").arg(blocker.listFiles()));
}

// --- Clear site data: what one "site" covers -------------------------------------------

void siteDataChecks() {
    SiteData sites(nullptr);
    const QList<QPair<const char *, const char *>> siteOf = {
        {"https://mail.example.com/inbox", "example.com"},
        {"https://a.b.example.co.uk/", "example.co.uk"},
        {"https://Example.COM./", "example.com"},
        {"https://foo.github.io/page", "foo.github.io"},  // a public suffix's subdomain is its own site
        {"https://github.io/", "github.io"},              // a suffix opened directly is only itself
        {"https://x.vercel.app/", "x.vercel.app"},
        {"http://localhost:3000/", "localhost"},
        {"http://nas.lan/", "nas.lan"},                   // an unlisted ending is still a suffix
        {"https://a.b.corp.internal/", "corp.internal"},
        {"https://site.example/", "site.example"},
        {"http://192.168.1.1/", "192.168.1.1"},
        {"http://[::1]:8080/", "::1"},
        {"file:///etc/passwd", ""},
        {"qrc:/home.html", ""},
        {"about:blank", ""},
    };
    for (const auto &[url, site] : siteOf)
        checkEq(sites.siteFor(url), site, QString("site of %1").arg(url));

    check(sites.inSite("https://a.b.example.com/x", "example.com"), "a deep subdomain is in the site");
    check(sites.inSite("example.com", "example.com"), "a bare host is in its own site");
    check(!sites.inSite("https://notexample.com/", "example.com"), "a name that only ends the same is not");
    check(!sites.inSite("https://bar.github.io/", "foo.github.io"), "a sibling on a shared suffix is not");
    check(!sites.inSite("https://foo.github.io/", "github.io"), "a suffix site does not take its subdomains");
    check(!sites.inSite("http://10.1.1.1/", "1.1.1"), "an IP address has no subdomains");
    check(!sites.inSite("http://printer.lan/", "nas.lan"), "two names under an unlisted ending are two sites");
    check(!sites.inSite("file:///home/example.com", "example.com"), "a file address is in no site");

    const QStringList origins = sites.storageOrigins(
        "example.com", {"https://mail.example.com/inbox?x=1#y", "http://user:pw@www.example.com:8080/a", "https://other.com/"});
    for (const char *want : {"https://mail.example.com", "http://www.example.com:8080", "https://example.com",
                             "https://www.example.com", "http://example.com", "http://www.example.com"})
        check(origins.contains(want), QString("storage origin %1 listed (got %2)").arg(want, origins.join(' ')));
    check(origins.size() == 6, QString("no other origin listed, got %1").arg(origins.join(' ')));
    const QStringList local = sites.storageOrigins("localhost", {"http://localhost:3000/app"});
    check(local == QStringList({"http://localhost:3000", "https://localhost", "http://localhost"}),
          QString("a dotless site gets no www, got %1").arg(local.join(' ')));
    check(sites.storageOrigins("", {"https://example.com/"}).isEmpty(), "no site, no origins");
    check(sites.cookieCount("example.com") == 0 && sites.clearSite("example.com") == 0,
          "without a profile nothing is counted or cleared");

    // Persisted cookies seeded from Chromium's SQLite Cookies store (expired filtered,
    // domain/subdomain/path/Secure/HttpOnly/session handled, no double counting on reload).
    QTemporaryDir cookieDir;
    check(cookieDir.isValid(), "create temp dir for Cookies fixture");
    const QString dbPath = cookieDir.filePath("Cookies");
    constexpr qint64 chromiumEpochOffsetUs = 11644473600000000LL;
    const qint64 nowUs = QDateTime::currentMSecsSinceEpoch() * 1000LL + chromiumEpochOffsetUs;
    const qint64 futureUs = nowUs + 3600LL * 1000000LL;
    const qint64 pastUs = nowUs - 3600LL * 1000000LL;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "nds-checks-cookies");
        db.setDatabaseName(dbPath);
        check(db.open(), "open Cookies fixture");
        QSqlQuery q(db);
        check(q.exec("CREATE TABLE cookies(host_key TEXT NOT NULL, name TEXT NOT NULL, path TEXT NOT NULL, "
                     "is_secure INTEGER NOT NULL, is_httponly INTEGER NOT NULL, expires_utc INTEGER NOT NULL, "
                     "has_expires INTEGER NOT NULL, is_persistent INTEGER NOT NULL, top_frame_site_key TEXT NOT NULL DEFAULT '')"),
              "create cookies table");
        auto insert = [&](const char *host, const char *name, const char *path, int sec, int ho, qint64 exp, int hasExp, int pers) {
            q.prepare("INSERT INTO cookies(host_key, name, path, is_secure, is_httponly, expires_utc, has_expires, is_persistent) "
                      "VALUES(?,?,?,?,?,?,?,?)");
            q.addBindValue(host);
            q.addBindValue(name);
            q.addBindValue(path);
            q.addBindValue(sec);
            q.addBindValue(ho);
            q.addBindValue(exp);
            q.addBindValue(hasExp);
            q.addBindValue(pers);
            check(q.exec(), QString("insert cookie %1").arg(name));
        };
        insert("site.example", "h_site", "/", 0, 0, futureUs, 1, 1);
        insert("site.example", "ho_site", "/", 0, 1, futureUs, 1, 1);
        insert("site.example", "p_site", "/sub", 0, 0, futureUs, 1, 1);
        insert("site.example", "__Host-x", "/", 1, 0, futureUs, 1, 1);
        insert(".site.example", "d_site", "/", 0, 0, futureUs, 1, 1);
        insert("a.site.example", "sub_site", "/", 1, 0, futureUs, 1, 1);
        insert("site.example", "expired", "/", 0, 0, pastUs, 1, 1);
        insert("site.example", "sess", "/", 0, 0, 0, 0, 0);
        insert("other.example", "keep", "/", 0, 0, futureUs, 1, 1);
        check(q.exec(QString("INSERT INTO cookies VALUES('site.example','part','/',1,0,%1,1,1,'https://embedder.example')").arg(futureUs)),
              "insert a partitioned cookie");
        db.close();
    }
    QSqlDatabase::removeDatabase("nds-checks-cookies");

    check(sites.loadPersistedCookies(cookieDir.filePath("missing")) == 0, "missing Cookies file loads 0");
    check(sites.loadPersistedCookies(dbPath, true) == 8, "8 live cookies loaded (expired skipped)");
    check(sites.cookieCount("site.example") == 7, "site.example counts host, domain, subdomain and session cookies");
    check(sites.cookieCount("other.example") == 1, "other.example counted separately");
    check(sites.storageOrigins("site.example", {}).contains("https://a.site.example"),
          "persisted subdomain cookie adds its origin to storageOrigins");
    check(sites.loadPersistedCookies(dbPath, true) == 0 && sites.cookieCount("site.example") == 7,
          "reloading the same Cookies file does not double-count");
    SiteData noSession(nullptr);
    check(noSession.loadPersistedCookies(dbPath, false) == 7 && noSession.cookieCount("site.example") == 6,
          "session cookies skipped when restoreSessionCookies is false");
}

// --- HTTPS-only ----------------------------------------------------------------------

void httpsOnlyChecks() {
    for (const char *local : {"http://localhost/", "http://router/", "http://192.168.1.1/", "http://[::1]:8080/",
                              "http://10.0.0.2/", "http://8.8.8.8/", "http://printer.local/", "http://nas.lan/",
                              "http://box.home.arpa/", "http://app.localhost/", "http://example.com:8080/",
                              "http://svc.internal/"})
        check(AdBlocker::upgradeExempt(QUrl(local)), QString("left on http: %1").arg(local));
    for (const char *site : {"http://example.com/", "http://www.example.com:80/a?b#c", "http://news.ycombinator.com/"})
        check(!AdBlocker::upgradeExempt(QUrl(site)), QString("upgraded: %1").arg(site));

    AdBlocker blocker;
    QUrl upgraded;
    check(blocker.decideHttp(QUrl("http://www.example.com:80/a?b#c"), false, &upgraded) == AdBlocker::HttpDecision::Upgrade,
          "an http page is upgraded");
    checkEq(upgraded.toString(), "https://www.example.com/a?b#c", "the upgrade keeps path, query and fragment, drops :80");
    checkEq(blocker.httpFallback("https://www.example.com/a?b#c"), "http://www.example.com:80/a?b#c",
            "a failed upgrade offers the address that was asked for");
    checkEq(blocker.httpFallback("https://other.example/"), "", "no fallback for a host that was not upgraded");
    check(blocker.decideHttp(QUrl("http://www.example.com/"), true, &upgraded) == AdBlocker::HttpDecision::Block,
          "https sending the browser back to http is a loop, and is stopped");
    check(blocker.decideHttp(QUrl("https://www.example.com/"), false, &upgraded) == AdBlocker::HttpDecision::Allow,
          "https is left alone");
    check(blocker.decideHttp(QUrl("http://localhost:3000/"), false, &upgraded) == AdBlocker::HttpDecision::Allow,
          "a local address is left alone");
    blocker.allowHttp("http://www.example.com/");
    check(blocker.isHttpAllowed("www.example.com"), "http allowed for the host");
    check(blocker.decideHttp(QUrl("http://www.example.com/"), false, &upgraded) == AdBlocker::HttpDecision::Allow,
          "an allowed host stays on http");
    checkEq(blocker.httpFallback("https://www.example.com/"), "", "no fallback offered once http is allowed");
    check(blocker.decideHttp(QUrl("http://sub.www.example.com/"), false, &upgraded) == AdBlocker::HttpDecision::Upgrade,
          "allowing a host does not allow its subdomains");
    blocker.setHttpsOnly(false);
    check(blocker.decideHttp(QUrl("http://plain.example/"), false, &upgraded) == AdBlocker::HttpDecision::Allow,
          "with HTTPS-only off nothing is upgraded");
}

// --- Theme contrast ------------------------------------------------------------------

double channel(double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); }
double luminance(const QColor &c) {
    return .2126 * channel(c.redF()) + .7152 * channel(c.greenF()) + .0722 * channel(c.blueF());
}
double contrast(const QColor &a, const QColor &b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + .05) / (std::min(la, lb) + .05);
}
QColor mix(const QColor &a, const QColor &b, double t) {
    const auto blend = [t](int from, int to) { return std::clamp(qRound(from + (to - from) * t), 0, 255); };
    return QColor::fromRgb(blend(a.red(), b.red()), blend(a.green(), b.green()), blend(a.blue(), b.blue()));
}

// Must match the tint amounts in src/theme.cpp and the Qt.alpha() values in the QML.
constexpr double tintMin = 0.12, rowTintMax = 0.22, tintMax = 0.34, redTint = 0.14;

int themePairsChecked = 0;

void themeChecks(const QString &dir) {
    Theme t(dir);
    const QString name = QFileInfo(dir).fileName();
    const QColor surface(t.surface()), chrome(t.chrome()), bg(t.background()), accent(t.accent()), red(t.red());
    const auto need = [&](const QString &ink, const QColor &ground, double ratio, const QString &what) {
        ++themePairsChecked;
        const double r = contrast(QColor(ink), ground);
        check(r + 1e-9 >= ratio, QString("%1: %2 %3 on %4 is %5:1, needs %6:1")
                                     .arg(name, what, ink, ground.name()).arg(r, 0, 'f', 2).arg(ratio));
    };
    for (const QColor &panel : {surface, chrome}) {
        need(t.textStrong(), panel, 4.5, "textStrong");
        need(t.text(), panel, 4.5, "text");
        need(t.mutedText(), panel, 4.5, "mutedText");
        need(t.linkText(), panel, 4.5, "linkText");
    }
    need(t.inputBorder(), surface, 3.0, "inputBorder");
    need(t.red(), surface, 4.5, "red");
    need(t.green(), surface, 4.5, "green");
    for (const QColor &base : {surface, chrome, bg}) {
        for (double a : {tintMin, tintMax})
            need(t.onTintStrong(), mix(base, accent, a), 4.5, "onTintStrong");
        for (double a : {tintMin, rowTintMax}) {
            need(t.onTintMuted(), mix(base, accent, a), 4.5, "onTintMuted");
            need(t.onTintLink(), mix(base, accent, a), 4.5, "onTintLink");
            need(t.onTintRed(), mix(base, accent, a), 4.5, "onTintRed on accent tint");
        }
        need(t.onTintRed(), mix(base, red, redTint), 4.5, "onTintRed on red tint");
        need(t.focusRing(), base, 3.0, "focusRing");
    }
}

QStringList themeDirs(const QString &fixtures) {
    QStringList dirs;
    const QStringList roots{fixtures, "/usr/share/omarchy/themes", QDir::homePath() + "/.config/omarchy/themes"};
    for (const QString &root : roots)
        for (const QString &entry : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (QFileInfo::exists(root + "/" + entry + "/colors.toml"))
                dirs << root + "/" + entry;
    return dirs;
}

}  // namespace

int main(int argc, char **argv) {
    // HOME is only read for installed themes; every write goes to a scratch profile.
    QTemporaryDir scratch;
    if (!scratch.isValid()) {
        std::fprintf(stderr, "cannot create a scratch directory\n");
        return 2;
    }
    qputenv("XDG_DATA_HOME", (scratch.path() + "/data").toUtf8());
    qputenv("XDG_CONFIG_HOME", (scratch.path() + "/config").toUtf8());
    qputenv("TYPESAFE_API_KEY", "");
    qputenv("DEEPSEEK_API_KEY", "");
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("nodaysidle-browser");
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    check(dataDir.startsWith(scratch.path()), "profile is the scratch one: " + dataDir);
    if (failures)
        return 1;
    QDir().mkpath(dataDir);

    const QString fixtures = QString::fromUtf8(NDS_TESTS_DIR) + "/themes";

    {
        Backend b;
        urlChecks(b);
        historyChecks(b);
        clipboardChecks(b);
    }
    corruptFileCheck(dataDir);
    privateSessionChecks(dataDir);
    unreadableFileCheck(dataDir);
    prefsChecks(dataDir);
    searchChecks(dataDir);
    adblockChecks();
    httpsOnlyChecks();
    siteDataChecks();

    const QStringList dirs = themeDirs(fixtures);
    for (const QString &dir : dirs)
        themeChecks(dir);
    check(dirs.size() >= 3, "at least the fixture themes were found");

    std::printf("checks: %d passed, %d failed (%lld themes, %d contrast pairs)\n", passes, failures,
                static_cast<long long>(dirs.size()), themePairsChecked);
    return failures == 0 ? 0 : 1;
}
