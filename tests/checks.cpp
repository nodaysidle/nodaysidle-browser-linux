// Automated checks for the parts of the browser that run without a window: URL handling,
// history, the password clipboard, the ad blocker's matching and the theme's contrast.
// Run by scripts/validate.sh in a scratch profile; exits non-zero on the first failing group.

#include "adblock.h"
#include "backend.h"
#include "handoff.h"
#include "importer.h"
#include "launch.h"
#include "listupdater.h"
#include "notifier.h"
#include "prefs.h"
#include "session.h"
#include "sitedata.h"
#include "theme.h"
#include "vault.h"

#include <QClipboard>
#include <QColor>
#include <QCryptographicHash>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QDateTime>
#include <QProcess>
#include <csignal>
#include <sys/prctl.h>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QMap>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QMimeDatabase>
#include <QElapsedTimer>
#include <QMutex>
#include <QRandomGenerator>
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>
#include <QUrl>
#include <memory>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>
#include <algorithm>
#include <atomic>
#include <thread>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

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
    // For http(s) Chromium reads "\\" as "/": it ends the authority, so the host is evil.net.
    checkEq(host("https://evil.net\\@bank.com/"), "evil.net", "a backslash ends the host like a slash");
    checkEq(host("http://evil.net\\bank.com"), "evil.net", "a backslash path is not part of the host");
    checkEq(b.splitUrl("https://evil.net\\@bank.com/").value("rest").toString(), "\\@bank.com/",
            "what follows the backslash is the rest of the address");
    checkEq(host("https://evil.net?@bank.com/"), "evil.net", "a query ends the host before a later @");
    checkEq(host("https://evil.net#@bank.com/"), "evil.net", "a fragment ends the host before a later @");
    checkEq(host("https://bank.com\t@evil.net/"), "evil.net", "a tab is part of the userinfo, not a host end");
    checkEq(host("HTTPS://Example.com/"), "Example.com", "the scheme is matched in any case");

    // Addresses handed over by another launch go through normalizeAddress too.
    checkEq(Backend::normalizeAddress("https://a.com/x\nhttps://b.com"), "https://a.com/xhttps://b.com",
            "a line break cannot split one address into two");
    checkEq(Backend::normalizeAddress("qrc:/home.html"), "qrc:/home.html", "the start page opens by address");
    check(Backend::normalizeAddress("qrc:/Main.qml").startsWith("https://duckduckgo.com/?q="),
          "other internal pages are searched, not opened");
    check(Backend::normalizeAddress("file:///etc/hostname") == "file:///etc/hostname", "a file address opens");

    // Local !bangs: instant search without a redirect hop.
    checkEq(b.normalizeUrl("!aw Hyprland config"), "https://wiki.archlinux.org/index.php?search=Hyprland%20config", "!aw bang");
    checkEq(b.normalizeUrl("!AW qt6"), "https://wiki.archlinux.org/index.php?search=qt6", "!bang is case-insensitive");
    checkEq(b.normalizeUrl("!aur yay"), "https://aur.archlinux.org/packages?K=yay", "!aur bang");
    checkEq(b.normalizeUrl("!gh c++ & qt #1"), "https://github.com/search?q=c%2B%2B%20%26%20qt%20%231", "!gh bang encodes query");
    checkEq(b.normalizeUrl("!r a+b"), "https://www.reddit.com/search/?q=a%2Bb", "Reddit bang");
    checkEq(b.normalizeUrl("!X #qt"), "https://x.com/search?q=%23qt", "X bang");
    checkEq(b.normalizeUrl("!drive A & B"), "https://drive.google.com/drive/search?q=A%20%26%20B", "Drive bang");
    checkEq(b.normalizeUrl("!mail from:team"), "https://mail.google.com/mail/u/0/#search/from%3Ateam", "Gmail bang");
    checkEq(b.normalizeUrl("!yt rust"), "https://www.youtube.com/results?search_query=rust", "!yt bang");
    checkEq(b.normalizeUrl("!w Wayland"), "https://en.wikipedia.org/w/index.php?search=Wayland", "!w bang");
    checkEq(b.normalizeUrl("!ddg privacy"), "https://duckduckgo.com/?q=privacy", "!ddg bang");
    checkEq(b.normalizeUrl("!g linux"), "https://www.google.com/search?q=linux", "!g bang");
    checkEq(b.normalizeUrl("!b arch"), "https://search.brave.com/search?q=arch", "!b bang");
    checkEq(b.normalizeUrl("!k qt6"), "https://kagi.com/search?q=qt6", "!k bang");
    checkEq(b.normalizeUrl("!mdn popover"), "https://developer.mozilla.org/en-US/search?q=popover", "!mdn bang");
    checkEq(b.normalizeUrl("!pkg linux"), "https://archlinux.org/packages/?q=linux", "!pkg bang");
    checkEq(b.normalizeUrl("!sp arch"), "https://www.startpage.com/do/search?query=arch", "!sp bang");
    checkEq(b.normalizeUrl("!so qt signal"), "https://stackoverflow.com/search?q=qt%20signal", "!so bang");
    checkEq(b.normalizeUrl("!crates serde"), "https://crates.io/search?q=serde", "!crates bang");
    checkEq(b.normalizeUrl("!npm react"), "https://www.npmjs.com/search?q=react", "!npm bang");
    checkEq(b.normalizeUrl("!pypi requests"), "https://pypi.org/search/?q=requests", "!pypi bang");
    check(b.normalizeUrl("!aw").startsWith("https://duckduckgo.com/?q="), "bare !bang without query searches normally");
    check(b.normalizeUrl("!aw   ").startsWith("https://duckduckgo.com/?q="), "!bang with spaces only searches normally");
    check(b.normalizeUrl("!unknown foo bar").startsWith("https://duckduckgo.com/?q="), "unknown !bang falls through to search");
    check(b.normalizeUrl("hello !aw world").startsWith("https://duckduckgo.com/?q="), "mid-string !bang is not expanded");

    // Backend::cleanUrl: strips tracking params, keeps order, encoding and fragments.
    checkEq(b.cleanUrl("https://example.com/a?utm_source=x&id=42&fbclid=abc&q=hello+world&flag&p=%2F#sec"),
            "https://example.com/a?id=42&q=hello+world&flag&p=%2F#sec",
            "cleanUrl strips tracking params while preserving order, encoding and fragment");
    checkEq(b.cleanUrl("https://example.com/post?fbclid=1&gclid=2&gbraid=3&wbraid=4&dclid=5&msclkid=6"
                       "&mc_cid=7&mc_eid=8&igshid=9&yclid=10&_hsenc=11&_hsmi=12#top"),
            "https://example.com/post#top", "cleanUrl drops ? when only tracking params existed");
    checkEq(b.cleanUrl("https://example.com/a?utm_medium=m&utm_campaign=c&utm_term=t&utm_content=co"
                       "&utm_id=i&utm_cid=ci&utm_reader=r&utm_name=n&utm_pubreferrer=pr&utm_swu=s"),
            "https://example.com/a", "cleanUrl strips all utm_* tracking params");
    checkEq(b.cleanUrl("https://example.com/p?x=1&y=2#frag"),
            "https://example.com/p?x=1&y=2#frag", "cleanUrl returns URL unchanged when nothing stripped");
    checkEq(b.cleanUrl("https://example.com/article?mkt_tok=secret&id=5"),
            "https://example.com/article?id=5", "cleanUrl strips mkt_tok on normal paths");
    checkEq(b.cleanUrl("https://example.com/email/Unsubscribe?mkt_tok=secret&id=5"),
            "https://example.com/email/Unsubscribe?mkt_tok=secret&id=5", "cleanUrl keeps mkt_tok on unsubscribe paths");
    checkEq(b.cleanUrl("https://example.com/optout?mkt_tok=secret"),
            "https://example.com/optout?mkt_tok=secret", "cleanUrl keeps mkt_tok on optout paths");
    checkEq(b.cleanUrl("https://example.com/account/preferences?mkt_tok=secret"),
            "https://example.com/account/preferences?mkt_tok=secret", "cleanUrl keeps mkt_tok on preferences paths");
    checkEq(b.cleanUrl("https://www.youtube.com/watch?v=dQw4w9WgXcQ&si=track123&t=42"),
            "https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=42", "cleanUrl strips si on youtube.com");
    checkEq(b.cleanUrl("https://youtu.be/dQw4w9WgXcQ?si=track123"),
            "https://youtu.be/dQw4w9WgXcQ", "cleanUrl strips si on youtu.be");
    checkEq(b.cleanUrl("https://open.spotify.com/track/123?si=track123"),
            "https://open.spotify.com/track/123", "cleanUrl strips si on open.spotify.com");
    checkEq(b.cleanUrl("https://example.com/page?si=keepme"),
            "https://example.com/page?si=keepme", "cleanUrl keeps si on other domains");
    checkEq(b.cleanUrl("https://notyoutube.com/watch?si=keepme"),
            "https://notyoutube.com/watch?si=keepme", "cleanUrl si check requires dot boundary");
    checkEq(b.cleanUrl("file:///tmp/test.html?utm_source=x"),
            "file:///tmp/test.html?utm_source=x", "cleanUrl leaves non-http(s) URLs untouched");

    // pdfPath: truncates overlong page titles below NAME_MAX.
    const QString longPdf = b.pdfPath(QString(400, 'a'));
    const QString longFile = QFileInfo(longPdf).fileName();
    check(longFile.endsWith(".pdf") && longFile.toUtf8().size() <= 124,
          QString("pdfPath caps long title filename (got %1 bytes)").arg(longFile.toUtf8().size()));
    checkEq(QFileInfo(b.pdfPath("   ...   ")).fileName(), "page.pdf", "pdfPath falls back to page.pdf for dot/space titles");
}

// --- Launch: the single-instance socket -----------------------------------------------

void launchChecks() {
    // The socket must never sit in a folder other accounts can write to (/tmp): whoever
    // creates it there first receives every address later launches hand over.
    checkEq(Launch::instanceSocketPath("/run/user/1000", "/home/u/.local/share/nodaysidle-browser"),
            "/run/user/1000/nodaysidle-browser.sock", "socket in XDG_RUNTIME_DIR");
    checkEq(Launch::instanceSocketPath("", "/home/u/.local/share/nodaysidle-browser"),
            "/home/u/.local/share/nodaysidle-browser/instance.sock", "no runtime dir: socket in the 0700 data folder");
    const QString deep = "/home/u/" + QString(192, 'd');
    check(deep.size() == 200, "fixture: a 200-character data path");
    checkEq(Launch::instanceSocketPath("", deep), "",
            "no runtime dir and a data path too long for sun_path: no socket, never a name in /tmp");
    // The budget counts UTF-8 bytes, as sun_path does: 104 fits, 105 does not.
    const QString fits = "/" + QString(104 - 1 - int(QByteArray("/instance.sock").size()), 'f');
    checkEq(Launch::instanceSocketPath("", fits), fits + "/instance.sock", "a 104-byte socket path fits");
    const QString over = "/" + QString(104 - 1 - int(QByteArray("/instance.sock").size()) - 1, 'f') + QString::fromUtf8("\xC3\xA9");
    check(over.size() + 14 == 104 && Launch::instanceSocketPath("", over).isEmpty(),
          "104 characters but 105 UTF-8 bytes do not fit");
    const QString longRuntime = "/" + QString(120, 'r');
    checkEq(Launch::instanceSocketPath(longRuntime, "/home/u/.local/share/nodaysidle-browser"),
            "/home/u/.local/share/nodaysidle-browser/instance.sock",
            "a runtime dir too long for sun_path falls back to the data folder");
    checkEq(Launch::instanceSocketPath("", ""), "", "no runtime dir and no data folder: no socket");
}

// --- Launch: command-line options ----------------------------------------------------

void argumentChecks() {
    const auto parse = [](const QStringList &arguments) { return Launch::parseArguments(arguments); };
    // Omarchy's launcher asks for a private window with --incognito (Chromium) or
    // --private-window (Firefox); each must open a private window, never a normal one.
    for (const char *flag : {"--private", "--incognito", "--private-window"}) {
        const Launch::Options o = parse({QString::fromLatin1(flag)});
        check(o.privateWindow && !o.help && !o.version && o.addresses.isEmpty() && o.unknownFlags.isEmpty(),
              QString("%1 opens a private window").arg(flag));
        const Launch::Options mixed = parse({"--ozone-platform=wayland", QString::fromLatin1(flag), "https://a.example/"});
        check(mixed.privateWindow, QString("%1 stays private next to an unknown flag").arg(flag));
        check(mixed.addresses == QStringList{"https://a.example/"},
              QString("%1 with an address keeps the address, got %2").arg(flag, mixed.addresses.join(' ')));
        check(mixed.unknownFlags == QStringList{"--ozone-platform=wayland"}, QString("%1: the unknown flag is set aside").arg(flag));
        check(parse({"https://a.example/", QString::fromLatin1(flag), "--bogus"}).privateWindow,
              QString("%1 after an address and before an unknown flag is still private").arg(flag));
    }
    const Launch::Options plain = parse({"https://a.example/", "--enable-features=X", "b.example"});
    check(!plain.privateWindow && !plain.help && !plain.version, "an unknown flag alone is ignored: a normal launch");
    check(plain.addresses == QStringList({"https://a.example/", "b.example"}),
          QString("addresses around an unknown flag are kept in order, got %1").arg(plain.addresses.join(' ')));
    check(!parse({"--privateer"}).privateWindow && !parse({"--incognito-ish"}).privateWindow,
          "only the exact private flags count");

    for (const char *flag : {"--help", "-h"}) {
        const Launch::Options o = parse({QString::fromLatin1(flag), "https://a.example/"});
        check(o.help && !o.version, QString("%1 asks for help").arg(flag));
    }
    for (const char *flag : {"--version", "-v"}) {
        const Launch::Options o = parse({QString::fromLatin1(flag)});
        check(o.version && !o.help, QString("%1 asks for the version").arg(flag));
    }
    // "--" ends the options: what follows is an address even when it starts with a dash.
    const Launch::Options dashed = parse({"--private", "--", "--help", "-v", "--incognito"});
    check(dashed.privateWindow && !dashed.help && !dashed.version, "options after -- are not read as options");
    check(dashed.addresses == QStringList({"--help", "-v", "--incognito"}),
          QString("everything after -- is an address, got %1").arg(dashed.addresses.join(' ')));
    check(!parse({"--", "--private"}).privateWindow, "--private after -- is an address, not a private window");

    const QString text = Launch::usage();
    for (const char *flag : {"--private", "--incognito", "--private-window", "--help", "-h", "--version", "-v"})
        check(text.contains(QString::fromLatin1(flag)), QString("the help names %1").arg(flag));
    // Omarchy's launcher greps --help for MOZ_LOG to spot Firefox-family browsers.
    check(!text.isEmpty() && !text.contains("MOZ_LOG"), "the help never says MOZ_LOG, so the launcher passes --incognito");
    check(QString::fromLatin1(Launch::version).count('.') == 2, "a version number");
}

// --- Handoff: the launcher's way to the running window --------------------------------

namespace {

// Runs Handoff::send on a thread while this one serves a QLocalServer at path, which writes
// the protocol-2 greeting greetAfterMs after the connection (never when it is negative).
// Returns what the window received.
QByteArray handOver(const QString &path, int greetAfterMs, const std::vector<std::string> &lines, bool newWindow,
                    Handoff::Result *result) {
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(path)) {
        check(false, "fixture: listen on " + path + ": " + server.errorString());
        return {};
    }
    QByteArray received;
    bool closed = false;
    QObject::connect(&server, &QLocalServer::newConnection, [&] {
        QLocalSocket *socket = server.nextPendingConnection();
        QObject::connect(socket, &QLocalSocket::readyRead, [&received, socket] { received += socket->readAll(); });
        QObject::connect(socket, &QLocalSocket::disconnected, [&closed, &received, socket] {
            received += socket->readAll();
            closed = true;
        });
        if (greetAfterMs == 0)
            socket->write("nodaysidle 2\n");
        else if (greetAfterMs > 0)
            QTimer::singleShot(greetAfterMs, socket, [socket] { socket->write("nodaysidle 2\n"); });
    });
    std::atomic<bool> done{false};
    std::thread client([&] {
        *result = Handoff::send(path.toStdString(), lines, newWindow);
        done = true;
    });
    QElapsedTimer timer;
    timer.start();
    while ((!done || (*result == Handoff::Result::Sent && !closed)) && timer.elapsed() < 3000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    client.join();
    return received;
}

}  // namespace

void handoffChecks() {
    // The bytes on the socket are the protocol the running window (and a v0.6.0 one) reads.
    checkEq(QString::fromStdString(Handoff::payload({}, false, true)), "\n", "no addresses: a lone line break, a new window");
    checkEq(QString::fromStdString(Handoff::payload({"https://a.example/", "b c"}, true, true)),
            "nodaysidle:new-window\nhttps://a.example/\nb c\n", "protocol 2: the new-window line, then one line each");
    checkEq(QString::fromStdString(Handoff::payload({"https://a.example/"}, true, false)), "https://a.example/\n",
            "a v0.6.0 window never gets the new-window line");

    // The launcher hands addresses over without the window's Qt, so it must send lines the
    // window opens exactly as it opened the lines the app used to send (Backend::addressFor).
    QTemporaryDir dir;
    const QString root = QFileInfo(dir.path()).canonicalFilePath();
    QDir().mkpath(root + "/sub");
    QDir().mkpath(root + "/home");
    for (const QString &name : QStringList{"/page.html", "/sub/x.html", "/home/h.html"}) {
        QFile f(root + name);
        check(f.open(QIODevice::WriteOnly), "fixture: " + name);
    }
    const QString oldCwd = QDir::currentPath();
    const QByteArray oldHome = qgetenv("HOME");
    QDir::setCurrent(root + "/sub");
    qputenv("HOME", (root + "/home").toUtf8());
    const QString tmpl = "https://search.example/?q=%s";
    for (const QString &input : QStringList{"./x.html", "../page.html", " ./x.html ", "./x.html\n", "./missing.html",
                                 "../sub/./x.html", "~/h.html", "~/missing.html", root + "/page.html",
                                 root + "/nothing", "https://a.example/x?y=1", "HTTP://A.example", "example.com",
                                 "two words", "a\nb", "localhost:8080/x", "file:///etc/hostname", "", "about:blank",
                                 "javascript:alert(1)", "../", ".", "x.html", "page.html", "index.html"}) {
        const QString address = Backend::addressFor(input);
        const QString oldLine = address.isEmpty() ? Backend::cleanInput(input) : address;
        const QString newLine = QString::fromStdString(
            Handoff::lineFor(input.toStdString(), (root + "/sub").toStdString(), (root + "/home").toStdString()));
        check(!newLine.contains('\n') && !newLine.contains('\r'), "a handed-over line holds no line break: " + input);
        checkEq(Backend::normalizeAddress(newLine, tmpl, false), Backend::normalizeAddress(oldLine, tmpl, false),
                "the window opens the same address from the launcher's line for '" + input + "'");
    }
    QDir::setCurrent(oldCwd);
    qputenv("HOME", oldHome);
    // getcwd fails when the folder was deleted: then a relative path stays text, as it did in
    // the app (QFileInfo finds nothing), and never becomes the same path under /.
    checkEq(QString::fromStdString(Handoff::lineFor("./etc/hostname", "", "")), "./etc/hostname",
            "no working folder: ./etc/hostname is not read as /etc/hostname");
    checkEq(QString::fromStdString(Handoff::lineFor("../etc/hostname", "", "")), "../etc/hostname",
            "no working folder: ../etc/hostname stays text");

    // Where the launcher looks for the window: only a 0700 folder of this user's.
    check(Handoff::socketPath(nullptr).empty(), "no XDG_RUNTIME_DIR: the launcher leaves it to the app");
    check(Handoff::socketPath("run/user/1000").empty(), "a relative XDG_RUNTIME_DIR is not trusted");
    const QString run = root + "/run";
    QDir().mkpath(run);
    QFile::setPermissions(run, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    checkEq(QString::fromStdString(Handoff::socketPath(run.toUtf8().constData())), run + "/nodaysidle-browser.sock",
            "a 0700 runtime folder: the same socket the app listens on");
    checkEq(QString::fromStdString(Handoff::socketPath(run.toUtf8().constData())),
            Launch::instanceSocketPath(run, root + "/data"), "the launcher and the app agree on the socket");
    QFile::setPermissions(run, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::ExeGroup
                                   | QFile::ReadOther | QFile::ExeOther);
    check(Handoff::socketPath(run.toUtf8().constData()).empty(), "a 0755 runtime folder is not trusted");
    QFile::setPermissions(run, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString deep = root + "/" + QString(std::max<qsizetype>(1, 104 - root.size() - 23), 'd');
    QDir().mkpath(deep);
    QFile::setPermissions(deep, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    check((deep + "/nodaysidle-browser.sock").toUtf8().size() > 104 && Handoff::socketPath(deep.toUtf8().constData()).empty(),
          "a socket path over 104 bytes is left to the app");

    // On the wire: what a window receives from Handoff::send.
    const QString socket = run + "/nodaysidle-browser.sock";
    Handoff::Result result = Handoff::Result::Unavailable;
    QByteArray got = handOver(socket, 0, {"https://a.example/", root.toStdString() + "/page.html"}, true, &result);
    check(result == Handoff::Result::Sent, "protocol-2 window: sent");
    checkEq(QString::fromUtf8(got), "nodaysidle:new-window\nhttps://a.example/\n" + root + "/page.html\n",
            "protocol-2 window gets the new-window line and every address");
    got = handOver(socket, 0, {}, false, &result);
    check(result == Handoff::Result::Sent && got == "\n", "no addresses: the window gets a lone line break");
    got = handOver(socket, -1, {"https://a.example/"}, true, &result);
    check(result == Handoff::Result::Sent && got == "https://a.example/\n",
          "a v0.6.0 window (no greeting) gets the addresses without the new-window line, got " + QString::fromUtf8(got));
    // A window too busy to greet within 150 ms is read as a v0.6.0 one, as the app's own client
    // (waitForReadyRead(150) at 7776c91) did: the addresses arrive, the new-window line does not.
    got = handOver(socket, 400, {"https://a.example/"}, true, &result);
    check(result == Handoff::Result::Sent && got == "https://a.example/\n",
          "a window that greets after 400 ms gets the addresses as from the old client, got " + QString::fromUtf8(got));

    QElapsedTimer timer;
    timer.start();
    check(Handoff::send(socket.toStdString(), {"https://a.example/"}, false) == Handoff::Result::Unavailable,
          "nothing listening: unavailable, so the launcher starts the app");
    // A socket file left behind by a crash: connect is refused at once.
    const int stale = ::socket(AF_UNIX, SOCK_STREAM, 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, socket.toUtf8().constData(), sizeof address.sun_path - 1);
    check(::bind(stale, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0, "fixture: a stale socket file");
    ::close(stale);
    check(QFileInfo::exists(socket) && Handoff::send(socket.toStdString(), {"https://a.example/"}, false) == Handoff::Result::Unavailable,
          "a stale socket file: unavailable");
    check(timer.elapsed() < 150, QString("an absent window costs no wait, took %1 ms").arg(timer.elapsed()));

    // A peer streaming bytes without '\n' past the greeting cap/deadline must not make
    // Handoff::send() hang past the deadline or grow received without bound.
    {
        const QString floodSock = run + "/flood.sock";
        QFile::remove(floodSock);
        const int listenFd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        check(listenFd >= 0, "fixture: flood listen socket");
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::strncpy(addr.sun_path, floodSock.toUtf8().constData(), sizeof addr.sun_path - 1);
        check(::bind(listenFd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0 && ::listen(listenFd, 4) == 0,
              "fixture: flood socket listening");
        QByteArray receivedPayload;
        std::thread server([&] {
            pollfd lp{listenFd, POLLIN, 0};
            if (::poll(&lp, 1, 2000) <= 0)
                return;
            const int cfd = ::accept4(listenFd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (cfd < 0)
                return;
            const std::string chunk(1024, 'x');
            QElapsedTimer floodTimer;
            floodTimer.start();
            bool writing = true;
            bool peerOpen = true;
            while (peerOpen && floodTimer.elapsed() < 2000) {
                if (floodTimer.elapsed() >= 1200)
                    writing = false;
                pollfd p{cfd, short(POLLIN | (writing ? POLLOUT : 0)), 0};
                const int r = ::poll(&p, 1, 50);
                if (r <= 0)
                    continue;
                if (p.revents & POLLIN) {
                    char buf[256];
                    const ssize_t n = ::read(cfd, buf, sizeof buf);
                    if (n > 0)
                        receivedPayload.append(buf, int(n));
                    else if (n == 0)
                        peerOpen = false;
                }
                if (writing && (p.revents & POLLOUT)) {
                    const ssize_t w = ::send(cfd, chunk.data(), chunk.size(), MSG_NOSIGNAL);
                    if (w < 0 && errno != EAGAIN && errno != EINTR)
                        writing = false;
                }
                if (p.revents & (POLLHUP | POLLERR))
                    writing = false;
            }
            ::close(cfd);
        });
        QElapsedTimer sendTimer;
        sendTimer.start();
        const Handoff::Result floodResult = Handoff::send(floodSock.toStdString(), {"https://a.example/"}, true);
        const qint64 floodMs = sendTimer.elapsed();
        server.join();
        ::close(listenFd);
        QFile::remove(floodSock);
        check(floodResult == Handoff::Result::Sent, "flooding peer: Handoff::send still sends payload");
        check(floodMs < 500, QString("flooding peer: Handoff::send returned promptly in %1 ms (must be < 500)").arg(floodMs));
        checkEq(QString::fromUtf8(receivedPayload), "https://a.example/\n",
                "flooding peer: invalid greeting omits new-window line");
    }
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
    const QStringList restoreUrls = {"https://b.example/", "https://a.example/", "https://a.example/#other", "https://b.example/"};
    check(b.restoredTitles(restoreUrls) == QStringList{"Bravo page", "Alpha", "", "Bravo page"},
          "restored titles respect tab order, duplicates and exact URLs");

    b.flushHistory();
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/history.json";
    check((QFile::permissions(path) & (QFile::ReadGroup | QFile::ReadOther)) == 0, "history.json is private");

    b.clearHistory();
    check(b.restoredTitles(restoreUrls) == QStringList{"", "", "", ""}, "cleared history no longer supplies tab titles");
    check(b.searchHistory("", 10).isEmpty(), "clear empties history");
    b.recordVisit("https://c.example/", "Charlie");
    b.undoClearHistory();
    const QVariantList restored = b.searchHistory("", 10);
    check(restored.size() == 3, QString("undo restores and keeps the new visit, got %1").arg(restored.size()));
    checkEq(restored.value(0).toMap().value("url").toString(), "https://c.example/", "visit after clear is newest");

    // A second clear of an already empty history (pressed again while the first toast is up)
    // must not throw away what the first clear removed.
    b.clearHistory();
    b.clearHistory();
    b.undoClearHistory();
    check(b.searchHistory("", 10).size() == 3,
          QString("clear, clear, undo restores the first clear's visits, got %1").arg(b.searchHistory("", 10).size()));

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
    QQmlEngine sessionEngine;
    QQmlComponent mockWindowComp(&sessionEngine);
    mockWindowComp.setData(
        "import QtQml\n"
        "QtObject {\n"
        "    function sessionState() {\n"
        "        return { urls: ['https://private-tab.example/'], index: 0, width: 1280, height: 800 };\n"
        "    }\n"
        "}\n",
        QUrl());
    std::unique_ptr<QObject> mockWindow(mockWindowComp.create());
    check(mockWindow != nullptr, "fixture: mock window with sessionState()");
    const QString freshSession = dataDir + "/private-session.json";
    QFile::remove(freshSession);
    {
        Backend b(true);
        check(b.privateSession(), "the backend knows it is private");
        check(b.suggest("seen", 5).isEmpty(), "a private window does not suggest the normal history");
        b.recordVisit("https://private.example/", "Private");
        check(b.suggest("private", 5).isEmpty(), "a private visit is not recorded, not even in memory");
        check(b.visitedOrigins().contains("https://private.example"),
              "a private visit's origin is known in memory, so a site clear reaches its storage");
        check(b.addImportedHistory({QVariantMap{{"url", "https://imported.example/"}, {"title", "I"}, {"time", 1}}}) == 0,
              "a private window imports no history");
        b.toggleBookmark("Private", "https://private.example/");
        check(!b.isBookmarked("https://private.example/"), "a private window does not add a bookmark");
        b.flushHistory();
        check(!Session::saveWindows(dataDir + "/session.json", {mockWindow.get()}, /*privateSession=*/true),
              "a private window does not overwrite an existing session.json");
        check(!Session::saveWindows(freshSession, {mockWindow.get()}, /*privateSession=*/true),
              "a private window does not create a new session.json");
        check(!QFileInfo::exists(freshSession), "no session.json file is created in a private session");
        Preferences p(dataDir + "/settings.json", nullptr, true);
        checkEq(p.searchEngine(), "kagi", "a private window reads the normal settings");
        check(!p.readOnly(), "a private start that read its settings does not say settings.json could not be read");
        {
            Preferences fresh(dataDir + "/no-such-dir/settings.json", nullptr, true);
            check(!fresh.readOnly(), "a private start with no settings file does not say settings.json could not be read");
        }
        p.setZoomFor("https://zoom.example/", 2.0);
        p.setSearchEngine("brave");
        checkEq(p.searchEngine(), "brave", "a setting changes in the private window itself");
        p.flush();
        // F12 C08: a filter-list reload in a private window reads only — it creates no folder
        // and writes nothing (createDirectory=false is how Main.qml builds the private blocker).
        AdBlocker ab(dataDir + "/blocklists", nullptr, /*createDirectory=*/false);
        ab.reloadLists();
        ab.waitForLists();
    }
    QCoreApplication::processEvents();
    const auto after = snapshot(dataDir);
    check(after == before, QString("a private window writes nothing to the data folder (%1 files before, %2 after)")
                               .arg(before.size()).arg(after.size()));
    check(!QDir(dataDir + "/blocklists").exists(), "a private window's filter-list reload creates no folder");
    {
        // The same steps in a normal window do write, so the checks above can fail: a normal
        // blocker creates the filter-list folder, a visit is written to history.json, and
        // Session::saveWindows writes session.json.
        Backend b;
        b.recordVisit("https://normal.example/", "Normal");
        b.flushHistory();
        check(Session::saveWindows(freshSession, {mockWindow.get()}, /*privateSession=*/false),
              "a normal window does write session.json (non-vacuous)");
        QFile writtenSession(freshSession);
        const Session::State savedState = Session::decode(
            writtenSession.open(QIODevice::ReadOnly) ? writtenSession.readAll() : QByteArray());
        check(savedState.windows.size() == 1
                  && savedState.windows[0].urls == QStringList{"https://private-tab.example/"}
                  && savedState.windows[0].width == 1280 && savedState.windows[0].height == 800,
              "a normal window saves its sessionState() tabs and geometry");
        check((QFile::permissions(freshSession)
               & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther))
                  == 0,
              "saved session.json is 0600");
        QFile::remove(freshSession);
        AdBlocker ab(dataDir + "/blocklists", nullptr, /*createDirectory=*/true);
        ab.reloadLists();
        ab.waitForLists();
    }
    check(snapshot(dataDir) != before, "a normal window does write (the check above is not vacuous)");
    check(QDir(dataDir + "/blocklists").exists(), "a normal window's blocker does create the folder (non-vacuous)");
    for (const char *name : {"history.json", "bookmarks.json", "session.json", "settings.json", ".bookmarks_unseeded"})
        QFile::remove(dataDir + "/" + QString::fromLatin1(name));
    for (const QString &name : QDir(dataDir).entryList({"*.corrupt-*"}, QDir::Files))
        QFile::remove(dataDir + "/" + name);
    QDir(dataDir + "/blocklists").removeRecursively();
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
        check(p.stripTrackingParams(), "stripTrackingParams is on by default");
        check(p.sendGpc(), "sendGpc is on by default");
        p.setHttpsOnly(false);
        p.setStripTrackingParams(false);
        p.setSendGpc(false);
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
        check(!p.stripTrackingParams(), "turning stripTrackingParams off is saved");
        check(!p.sendGpc(), "turning sendGpc off is saved");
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

    // A settings source whose size is unknown ahead of time (FIFO) is still bounded at 64 MiB:
    // marked read-only and never renamed aside as corrupt.
    {
        const QString fifoPath = dataDir + "/settings-fifo.json";
        QFile::remove(fifoPath);
        check(::mkfifo(fifoPath.toUtf8().constData(), 0600) == 0, "fixture: create settings FIFO");
        std::thread writer([fifoPath] {
            const int fd = ::open(fifoPath.toUtf8().constData(), O_WRONLY);
            if (fd < 0)
                return;
            const QByteArray chunk(64 * 1024, 'a');
            qint64 remaining = 64 * 1024 * 1024 + 1;
            while (remaining > 0) {
                const ssize_t want = ssize_t(std::min<qint64>(chunk.size(), remaining));
                const ssize_t n = ::write(fd, chunk.constData(), size_t(want));
                if (n <= 0) {
                    if (n < 0 && errno == EINTR)
                        continue;
                    break;
                }
                remaining -= n;
            }
            ::close(fd);
        });
        Preferences p(fifoPath);
        writer.join();
        check(p.readOnly(), "settings FIFO over 64 MiB is read-only");
        check(p.setAside().isEmpty() && QFileInfo::exists(fifoPath),
              "settings FIFO over 64 MiB is not renamed aside as corrupt");
        QFile::remove(fifoPath);
        for (const QString &name : QDir(dataDir).entryList({"settings-fifo.json.corrupt-*"}, QDir::Files))
            QFile::remove(dataDir + "/" + name);
    }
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

// --- Downloads: what the shelf may offer to open -----------------------------------------
//
// Backend::canOpenDownload judges the saved file itself. These checks call only that function,
// never openDownload: if the guard were ever broken, openDownload would hand the file to
// xdg-open on the desktop of whoever runs the checks.
//
// Cases marked "MIME database" depend on shared-mime-info on the machine running them: they
// assert the refusal only when QMimeDatabase maps the file the way the comment says.

void downloadOpenChecks(Backend &b) {
    QTemporaryDir dir;
    if (!dir.isValid()) {
        check(false, "download checks: scratch directory");
        return;
    }
    const QFile::Permissions plainMode = QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther;
    const auto make = [&dir, plainMode](const QString &name, const QByteArray &bytes,
                                        QFile::Permissions mode = QFile::Permissions()) {
        const QString path = dir.filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) {
            check(false, "download checks: could not write " + name);
            return path;
        }
        f.close();
        QFile::setPermissions(path, mode ? mode : plainMode);
        return path;
    };
    const auto refused = [&b](const QString &path, const QString &what) {
        check(!b.canOpenDownload(path), "download refused: " + what);
    };
    const auto accepted = [&b](const QString &path, const QString &what) {
        check(b.canOpenDownload(path), "download accepted: " + what);
    };

    // Contents. A desktop entry that would run a program if it were ever launched.
    const QByteArray desktopEntry = "[Desktop Entry]\nType=Application\nName=Invoice\nExec=/bin/true\n";
    const QByteArray shebang = "#!/bin/sh\necho hello\n";
    QByteArray elfHeader("\x7f" "ELF\x02\x01\x01", 7);
    elfHeader += QByteArray(9, '\0');
    QByteArray elfExec = elfHeader + QByteArray("\x02\x00\x3e\x00", 4) + QByteArray(100, '\0');   // ET_EXEC, x86-64
    QByteArray elfDyn = elfHeader + QByteArray("\x03\x00\x3e\x00", 4) + QByteArray(100, '\0');    // ET_DYN, a PIE or .so
    const QByteArray pdf = "%PDF-1.4\n1 0 obj\n<< /Type /Catalog >>\nendobj\ntrailer\n<< /Root 1 0 R >>\n%%EOF\n";
    QByteArray png("\x89PNG\r\n\x1a\n", 8);
    png += QByteArray("\x00\x00\x00\x0dIHDR\x00\x00\x00\x01\x00\x00\x00\x01\x08\x06\x00\x00\x00\x1f\x15\xc4\x89", 21);

    // --- accepted: ordinary documents and images
    accepted(make("notes.txt", "just some words\n"), "plain text file");
    accepted(make("report.pdf", pdf), "PDF with a real header");
    accepted(make("photo.png", png), "PNG with a real signature");
    accepted(make("README", "plain text, no extension\n"), "no extension, plain text content");
    accepted(make("empty.txt", ""), "empty .txt");

    // --- refused: not a regular, plain, non-executable file
    check(!b.canOpenDownload(QString()), "download refused: empty path");
    refused(dir.filePath("never-saved.txt"), "path that does not exist");
    const QString folder = dir.filePath("folder.txt");
    check(QDir().mkpath(folder), "download checks: create a directory");
    // Without its execute bit a directory is refused only because it is not a regular file.
    QFile::setPermissions(folder, plainMode);
    check(!(QFileInfo(folder).permissions() & QFile::ExeOwner), "download checks: the directory has no execute bit");
    refused(folder, "a directory, even one named like a text file");

    const QString target = make("target.txt", "harmless\n");
    accepted(target, "the symlink target on its own");
    const QString link = dir.filePath("link.txt");
    check(QFile::link(target, link) && QFileInfo(link).isSymLink(), "download checks: create a symlink");
    refused(link, "symlink to an acceptable file");
    const QString dangling = dir.filePath("dangling.txt");
    check(QFile::link(dir.filePath("gone.txt"), dangling), "download checks: create a dangling symlink");
    refused(dangling, "dangling symlink");
    const QString folderLink = dir.filePath("folderlink.txt");
    check(QFile::link(folder, folderLink), "download checks: create a symlink to a directory");
    refused(folderLink, "symlink to a directory");

    struct ExecBit {
        QFile::Permissions bit;
        const char *name;
    };
    const ExecBit bits[] = {{QFile::ExeOwner, "owner"}, {QFile::ExeGroup, "group"}, {QFile::ExeOther, "other"}};
    for (const ExecBit &eb : bits) {
        const QString path = make(QString("exec-%1.txt").arg(eb.name), "harmless\n", plainMode | eb.bit);
        check(QFileInfo(path).permissions() & eb.bit, QString("download checks: %1 execute bit was set").arg(eb.name));
        refused(path, QString("acceptable file with only the %1 execute bit").arg(eb.name));
        QFile::setPermissions(path, plainMode);
        accepted(path, QString("same file once the %1 execute bit is cleared").arg(eb.name));
    }
    refused(make("exec-all.pdf", pdf, plainMode | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther),
            "PDF with every execute bit");

    // --- refused by name: the extension alone maps to a runnable type (harmless content)
    const char *const byName[] = {"run.sh", "app.desktop", "tool.py", "lib.jar", "Editor.AppImage",
                                  "RUN.SH", "App.DESKTOP", "app.appimage"};
    for (const char *name : byName)
        refused(make(name, "hello\n"), QString("by name: %1").arg(name));
    refused(make("empty.sh", ""), "by name: an empty .sh file");
    // The rest map to an entry of kRunnableTypes (directly or by inheritance) in shared-mime-info.
    // MIME database: each is asserted only if QMimeDatabase gives the expected type for the name.
    struct NamedType {
        const char *ext;
        const char *mime;
    };
    const NamedType byType[] = {
        {"exe", "application/x-msdownload"},
        {"dll", "application/x-msdownload"},
        {"msi", "application/x-msi"},
        {"lnk", "application/x-ms-shortcut"},
        {"url", "application/x-mswinurl"},
        {"bat", "application/x-bat"},
        {"cmd", "application/x-bat"},
        {"ps1", "application/x-powershell"},
        {"jnlp", "application/x-java-jnlp-file"},
        {"flatpak", "application/vnd.flatpak"},
        {"flatpakref", "application/vnd.flatpak.ref"},
        {"flatpakrepo", "application/vnd.flatpak.repo"},
        {"deb", "application/vnd.debian.binary-package"},
        {"rpm", "application/x-rpm"},
        {"snap", "application/vnd.snap"},
        {"so", "application/x-sharedlib"},
        {"pl", "application/x-perl"},
        {"rb", "application/x-ruby"},
        {"fish", "application/x-fishscript"},
    };
    QMimeDatabase db;
    int byTypeExercised = 0;
    for (const NamedType &nt : byType) {
        const QString name = QString("file.%1").arg(nt.ext);
        if (db.mimeTypeForFile(name, QMimeDatabase::MatchExtension).name() != nt.mime)
            continue;
        ++byTypeExercised;
        refused(make(name, "hello\n"), QString("by name (%1): %2").arg(nt.mime, name));
    }
    check(byTypeExercised >= 10, QString("download checks: the MIME database knows the runnable extensions (%1 of %2)")
                                     .arg(byTypeExercised).arg(int(sizeof(byType) / sizeof(byType[0]))));

    // --- refused by content, whatever the file is called
    const struct {
        const char *what;
        QByteArray bytes;
    } runnableBytes[] = {
        {"shell script", shebang},
        {"python script", "#!/usr/bin/env python3\nprint('hi')\n"},
        {"ELF executable", elfExec},
        {"ELF PIE or shared object", elfDyn},
        {"desktop entry", desktopEntry},
    };
    for (const auto &rb : runnableBytes) {
        for (const char *name : {"notes.txt", "report.pdf", "photo.png", "no-extension"})
            refused(make(name, rb.bytes), QString("%1 content named %2").arg(rb.what, name));
    }

    // --- the name trick: a long run of spaces pushes the real extension out of sight
    const QString spaces(60, ' ');
    refused(make("invoice.pdf" + spaces + ".desktop", desktopEntry), "invoice.pdf + 60 spaces + .desktop (desktop entry)");
    refused(make("invoice2.pdf" + spaces + ".desktop", "hello\n"), "invoice.pdf + 60 spaces + .desktop (plain bytes)");
    refused(make("invoice3.pdf" + spaces + ".sh", "hello\n"), "invoice.pdf + 60 spaces + .sh");
    refused(make("invoice4.pdf" + spaces + ".AppImage", "hello\n"), "invoice.pdf + 60 spaces + .AppImage");
    accepted(make("invoice5.pdf" + spaces + ".txt", "hello\n"), "invoice.pdf + 60 spaces + .txt is only text");

    // --- the three ways the type is read are not interchangeable
    // MIME database: ".pm" is ambiguous (Perl or PageMaker). By extension alone it is PageMaker,
    // by content it is plain text, and only the default (extension, then content) says Perl.
    {
        const QString name = "module.pm";
        const QString path = make(name, "hello\n");
        if (db.mimeTypeForFile(path, QMimeDatabase::MatchDefault).name() == "application/x-perl"
            && db.mimeTypeForFile(path, QMimeDatabase::MatchExtension).name() != "application/x-perl"
            && db.mimeTypeForFile(path, QMimeDatabase::MatchContent).name() == "text/plain")
            refused(path, "type only the default match finds (module.pm)");
    }
    // MIME database: ".t" is Perl by extension, but troff text sniffs as troff both by content and by
    // default, so only the extension match sees the runnable type.
    {
        const QString path = make("page.t", ".\\\" a comment\n.TH PAGE 1\n.SH NAME\npage\n");
        if (db.mimeTypeForFile(path, QMimeDatabase::MatchExtension).name() == "application/x-perl"
            && db.mimeTypeForFile(path, QMimeDatabase::MatchContent).name() == "text/troff"
            && db.mimeTypeForFile(path, QMimeDatabase::MatchDefault).name() == "text/troff")
            refused(path, "type only the extension match finds (page.t)");
    }
    // --- a failed download's partial, found by its real temp name (F11): the plain or the renamed
    //     "<name>.download", told apart by received size, never a link, directory or finished file
    {
        const QString root = dir.path();
        const QString finished = make("big.iso", "an older, finished copy");
        const QString partial = make("big.iso.download", "half");        // 4 bytes
        // removePartialDownload refuses anything that is not a plain ".download" file in the folder.
        check(!b.removePartialDownload(QString(), "big.iso.download"), "partial: no folder, nothing removed");
        check(!b.removePartialDownload(root, QString()), "partial: no name, nothing removed");
        check(!b.removePartialDownload(root, "big.iso"), "partial: a name without .download is refused");
        check(!b.removePartialDownload(root, "../" + QFileInfo(root).fileName() + "/big.iso.download"),
              "partial: a name with a slash is refused");
        check(QFile::exists(partial), "partial: still there after every refused call");
        // partialDownloadFor finds the one candidate for this stem and ignores the finished file.
        checkEq(b.partialDownloadFor(root, "big.iso", 4), QString("big.iso.download"), "partial: the stem's temp found");
        check(b.removePartialDownload(root, b.partialDownloadFor(root, "big.iso", 4)) && !QFile::exists(partial),
              "partial: removed by its real name");
        check(QFile::exists(finished), "partial: the finished file of the same name is kept");

        // Two downloads of one name: the second keeps a renamed temp. Each dismiss removes only
        // its own, told apart by the bytes received.
        const QString pa = make("cut.bin.download", "AAAAAAAAAA");       // 10 bytes
        const QString pb = make("cut.bin (1).download", "BBBBB");        // 5 bytes
        checkEq(b.partialDownloadFor(root, "cut.bin", 5), QString("cut.bin (1).download"), "partial: renamed temp by size");
        checkEq(b.partialDownloadFor(root, "cut.bin", 10), QString("cut.bin.download"), "partial: plain temp by size");
        check(b.removePartialDownload(root, "cut.bin (1).download") && !QFile::exists(pb) && QFile::exists(pa),
              "partial: only the matched download's file is removed");
        check(b.removePartialDownload(root, "cut.bin.download") && !QFile::exists(pa),
              "partial: the other goes on its own dismiss");
        check(b.partialDownloadFor(root, "gone.bin", 0).isEmpty(), "partial: no candidate for a stem with none");

        // A link or directory named like a partial is never a candidate and never removed.
        const QString linkTarget = make("keep-me.txt", "not a download");
        check(QFile::link(linkTarget, dir.filePath("linked.bin.download")), "partial: create a link named like one");
        check(b.partialDownloadFor(root, "linked.bin", -1).isEmpty(), "partial: a link is not a candidate");
        check(!b.removePartialDownload(root, "linked.bin.download"), "partial: a link is not removed");
        check(QFile::exists(linkTarget) && QFileInfo(dir.filePath("linked.bin.download")).isSymLink(),
              "partial: the link and its target are untouched");
        check(QDir().mkpath(dir.filePath("folder.bin.download")), "partial: create a directory named like one");
        check(b.partialDownloadFor(root, "folder.bin", -1).isEmpty(), "partial: a directory is not a candidate");
        check(!b.removePartialDownload(root, "folder.bin.download") && QFileInfo(dir.filePath("folder.bin.download")).isDir(),
              "partial: a directory is not removed");
    }
    QFile::setPermissions(folder, plainMode | QFile::ExeOwner);
}

// --- Ad blocker ----------------------------------------------------------------------

// One request through every rule, as interceptRequest asks.
bool blocks(const BlockRules &rules, const char *url, const char *page, std::uint32_t type) {
    return rules.decide(adfilter::Request::make(QUrl(QString::fromLatin1(url)), QUrl(QString::fromLatin1(page)), type));
}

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
    checkEq(QString::fromLatin1(abp.match("ok.ads.four")), "", "@@ exception wins");
    checkEq(QString::fromLatin1(abp.match("deep.ok.ads.four")), "", "@@ exception covers its subdomains");
    // A rule limited to a request type and a path rule are network rules now, held to what
    // they say; only the cosmetic ## rule is left.
    check(blocks(abp, "https://only.scripts/a.js", "https://site.example", adfilter::Script)
              && !blocks(abp, "https://only.scripts/a.png", "https://site.example", adfilter::Image),
          "a rule limited to scripts blocks scripts only");
    check(blocks(abp, "https://cdn.example/banner/1.png", "https://site.example", adfilter::Image),
          "the /banner/* path rule applies");
    // An address with a query but no path is read with its "/" path, as the engine sends it.
    checkEq(QString::fromLatin1(adfilter::Request::make(QUrl("https://query.example?q=1"), QUrl(), adfilter::Image).url),
            "https://query.example/?q=1", "an empty path before a query reads as /");
    BlockRules queryRule;
    queryRule.parseList("|https://query.example/?q=\n");
    check(blocks(queryRule, "https://query.example?q=1", "https://site.example", adfilter::Image),
          "a rule written with the / path matches the same address without it");
    check(abp.skippedRules == 0 && abp.networkRules == 2 && abp.cosmeticRules == 1,
          QString("one cosmetic rule, two network rules, zero skipped, got %1/%2/%3")
              .arg(abp.cosmeticRules).arg(abp.networkRules).arg(abp.skippedRules));

    // Site-scoped exceptions, as EasyPrivacy writes them to keep a site's sign-in or player working.
    BlockRules scoped;
    scoped.parseList("[Adblock Plus 2.0]\n||nr-data.net^\n@@||bam.nr-data.net^$xmlhttprequest,domain=abema.tv|~x.abema.tv\n"
                     "||amplitude.com^\n@@||analytics.amplitude.com^$~third-party\n"
                     "||clearbit.com^\n@@||autocomplete.clearbit.com^$xmlhttprequest\n"
                     "||redirected.example^\n@@||redirected.example^$redirect=noop.js\n");
    const auto xhr = [&scoped](const char *page) {
        return blocks(scoped, "https://bam.nr-data.net/1", page, adfilter::Xhr);
    };
    check(!xhr("https://abema.tv/"), "scoped exception on its site");
    check(!xhr("https://www.abema.tv/"), "scoped exception on a subdomain of its site");
    check(xhr("https://other.example/"), "scoped exception elsewhere still blocks");
    check(xhr("https://notabema.tv/"), "site match needs a dot boundary");
    check(blocks(scoped, "https://bam.nr-data.net/1", "", adfilter::Xhr), "scoped exception without a page");
    check(blocks(scoped, "https://bam.nr-data.net/1", "https://abema.tv/", adfilter::Image),
          "scoped exception for xhr does not let an image through");
    // "~x.abema.tv" takes that subdomain, and everything under it, back out of the exception.
    check(xhr("https://x.abema.tv/"), "a ~negated page domain is not excepted");
    check(xhr("https://a.x.abema.tv/"), "a subdomain of a ~negated page domain is not excepted");
    check(!xhr("https://xx.abema.tv/"), "a ~negation needs a dot boundary too");
    // One rule's negation must not cancel another rule's positive domain for the same host,
    // and a more specific positive domain under a negated one still counts (longest wins).
    BlockRules twoRules;
    twoRules.parseList("[Adblock Plus 2.0]\n||cdn.example^\n"
                       "@@||cdn.example^$domain=site.example|~shop.site.example\n"
                       "@@||cdn.example^$domain=shop.site.example\n"
                       "@@||cdn.example^$domain=~news.example|live.news.example\n");
    checkEq(QString::fromLatin1(twoRules.match("cdn.example", "shop.site.example")), "",
            "another rule's positive domain still excepts a page one rule negates");
    checkEq(QString::fromLatin1(twoRules.match("cdn.example", "www.site.example")), "", "the first rule still applies");
    checkEq(QString::fromLatin1(twoRules.match("cdn.example", "live.news.example")), "",
            "a positive domain more specific than a negated one is excepted");
    checkEq(QString::fromLatin1(twoRules.match("cdn.example", "news.example")), "cdn.example",
            "the negated parent of a positive domain is not excepted");
    BlockRules unreadableNegation;
    unreadableNegation.parseList("[Adblock Plus 2.0]\n||cdn.example^\n@@||cdn.example^$domain=site.example|~shop.*\n");
    check(blocks(unreadableNegation, "https://cdn.example/x", "https://site.example/", adfilter::Script),
          "a rule with a ~negation the matcher cannot read is skipped, not widened");
    check(blocks(scoped, "https://analytics.amplitude.com/e", "https://x.example/", adfilter::Xhr),
          "a first-party-only exception does not allow third-party loads");
    check(!blocks(scoped, "https://autocomplete.clearbit.com/q", "https://x.example/", adfilter::Xhr),
          "an exception limited to xhr lets xhr through");
    check(blocks(scoped, "https://autocomplete.clearbit.com/q", "https://x.example/", adfilter::Script),
          "an exception limited to xhr does not let a script through");
    check(blocks(scoped, "https://redirected.example/a.js", "https://x.example/", adfilter::Script),
          "an exception with an option this blocker cannot honour is skipped");

    // A negated-only $domain= exception means "everywhere but there", as written; wildcard-TLD
    // or empty ones cannot be read and are skipped, never promoted to global allowlists.
    BlockRules domGuard;
    domGuard.parseList("[Adblock Plus 2.0]\n"
                       "||negonly.example^\n@@||negonly.example^$domain=~foo.com\n"
                       "||wildtld.example^\n@@||wildtld.example^$domain=example.*\n"
                       "||emptydom.example^\n@@||emptydom.example^$domain=\n");
    check(!blocks(domGuard, "https://negonly.example/", "https://bar.com/", adfilter::Script),
          "negated-only $domain=~foo.com exception lets other sites through");
    check(blocks(domGuard, "https://negonly.example/", "https://foo.com/", adfilter::Script),
          "negated-only $domain=~foo.com still blocks foo.com");
    check(blocks(domGuard, "https://wildtld.example/", "https://example.com/", adfilter::Script),
          "wildcard $domain=example.* exception is skipped, not global");
    check(blocks(domGuard, "https://wildtld.example/", "https://other.org/", adfilter::Script),
          "wildcard $domain=example.* does not allow unrelated sites");
    check(blocks(domGuard, "https://emptydom.example/", "https://other.org/", adfilter::Script),
          "empty $domain= exception is skipped, not global");
    check(domGuard.skippedRules == 2, QString("the 2 unreadable $domain= rules counted as skipped, got %1").arg(domGuard.skippedRules));

    // Bundled curated core blocklist (:/blocklist_core.txt) loaded with zero network calls.
    check(BlockRules::builtIn().size() >= 400,
          QString("bundled core blocklist loaded (%1 domains)").arg(BlockRules::builtIn().size()));
    for (const char *tracker : {"clarity.ms", "triplelift.com", "33across.com", "indexww.com",
                                "adform.net", "logrocket.io", "chartbeat.com", "doubleverify.com",
                                "omtrdc.net", "exelator.com"}) {
        checkEq(AdBlocker::blockedDomain(tracker), tracker, QString("bundled tracker blocked: %1").arg(tracker));
    }
    for (const char *safe : {"github.com", "google.com", "accounts.google.com", "stripe.com",
                             "cloudflare.com", "youtube.com", "example.com", "yottaa.net"}) {
        checkEq(AdBlocker::blockedDomain(safe), "", QString("core site/auth/CDN not blocked: %1").arg(safe));
    }

    BlockRules plain;
    plain.parseList("six.example\nseven.example\nnot a domain\n");
    checkEq(QString::fromLatin1(plain.match("six.example")), "six.example", "plain domain list");
    checkEq(QString::fromLatin1(plain.match("not")), "", "junk lines are ignored");

    // A list saved with a UTF-8 byte order mark keeps its first entry and its format.
    BlockRules bomPlain;
    bomPlain.parseList("\xEF\xBB\xBF" "first.example\nsecond.example\n");

    // F13 C02: >=120 rule/request pairs covering every network construct (block + no-block each).
    {
        struct Case {
            const char *rule;
            const char *blockUrl;
            const char *blockPage;
            std::uint32_t blockType;
            const char *allowUrl;
            const char *allowPage;
            std::uint32_t allowType;
            const char *label;
        };
        const Case cases[] = {
            // ||host/path^, | anchors, * wildcards, ^ separator, plain substrings
            {"||ads.example/banner^", "https://ads.example/banner?id=1", "https://site.example/", adfilter::Image,
             "https://ads.example/banners/1.png", "https://site.example/", adfilter::Image, "||host/path^"},
            {"||ads.example/sub/path^", "https://x.ads.example/sub/path/a", "https://site.example/", adfilter::Script,
             "https://notads.example/sub/path/a", "https://site.example/", adfilter::Script, "||host subdomain boundary"},
            {"|https://start.example/ad", "https://start.example/ad.js", "https://site.example/", adfilter::Script,
             "http://start.example/ad.js", "https://site.example/", adfilter::Script, "| start anchor"},
            {"/pixel.gif|", "https://cdn.example/a/pixel.gif", "https://site.example/", adfilter::Image,
             "https://cdn.example/a/pixel.gif?v=1", "https://site.example/", adfilter::Image, "| end anchor"},
            {"|https://exact.example/a.js|", "https://exact.example/a.js", "https://site.example/", adfilter::Script,
             "https://exact.example/a.js?x=1", "https://site.example/", adfilter::Script, "both start and end | anchors"},
            {"||wild.example/a/*/z.js", "https://wild.example/a/foo/bar/z.js", "https://site.example/", adfilter::Script,
             "https://wild.example/a/foo/y.js", "https://site.example/", adfilter::Script, "* wildcard"},
            {"/ad_slot^", "https://cdn.example/ad_slot?1", "https://site.example/", adfilter::Image,
             "https://cdn.example/ad_slot2", "https://site.example/", adfilter::Image, "^ separator"},
            {"/tracking_beacon", "https://cdn.example/v1/tracking_beacon.png", "https://site.example/", adfilter::Image,
             "https://cdn.example/v1/normal.png", "https://site.example/", adfilter::Image, "plain substring"},
            // Request types and their ~ negations
            {"||t.example/r$script", "https://t.example/r", "https://site.example/", adfilter::Script,
             "https://t.example/r", "https://site.example/", adfilter::Image, "$script"},
            {"||t.example/r$~script", "https://t.example/r", "https://site.example/", adfilter::Image,
             "https://t.example/r", "https://site.example/", adfilter::Script, "$~script"},
            {"||t.example/r$image", "https://t.example/r", "https://site.example/", adfilter::Image,
             "https://t.example/r", "https://site.example/", adfilter::Script, "$image"},
            {"||t.example/r$~image", "https://t.example/r", "https://site.example/", adfilter::Script,
             "https://t.example/r", "https://site.example/", adfilter::Image, "$~image"},
            {"||t.example/r$stylesheet", "https://t.example/r", "https://site.example/", adfilter::Stylesheet,
             "https://t.example/r", "https://site.example/", adfilter::Script, "$stylesheet"},
            {"||t.example/r$~stylesheet", "https://t.example/r", "https://site.example/", adfilter::Script,
             "https://t.example/r", "https://site.example/", adfilter::Stylesheet, "$~stylesheet"},
            {"||t.example/r$xmlhttprequest", "https://t.example/r", "https://site.example/", adfilter::Xhr,
             "https://t.example/r", "https://site.example/", adfilter::Image, "$xmlhttprequest"},
            {"||t.example/r$~xmlhttprequest", "https://t.example/r", "https://site.example/", adfilter::Image,
             "https://t.example/r", "https://site.example/", adfilter::Xhr, "$~xmlhttprequest"},
            {"||t.example/r$subdocument", "https://t.example/r", "https://site.example/", adfilter::Subdocument,
             "https://t.example/r", "https://site.example/", adfilter::Script, "$subdocument"},
            {"||t.example/r$~subdocument", "https://t.example/r", "https://site.example/", adfilter::Script,
             "https://t.example/r", "https://site.example/", adfilter::Subdocument, "$~subdocument"},
            {"||t.example/r$font", "https://t.example/r", "https://site.example/", adfilter::Font,
             "https://t.example/r", "https://site.example/", adfilter::Image, "$font"},
            {"||t.example/r$~font", "https://t.example/r", "https://site.example/", adfilter::Image,
             "https://t.example/r", "https://site.example/", adfilter::Font, "$~font"},
            {"||t.example/r$media", "https://t.example/r", "https://site.example/", adfilter::Media,
             "https://t.example/r", "https://site.example/", adfilter::Image, "$media"},
            {"||t.example/r$~media", "https://t.example/r", "https://site.example/", adfilter::Image,
             "https://t.example/r", "https://site.example/", adfilter::Media, "$~media"},
            {"||t.example/r$websocket", "wss://t.example/r", "https://site.example/", adfilter::Websocket,
             "https://t.example/r", "https://site.example/", adfilter::Xhr, "$websocket"},
            {"||t.example/r$~websocket", "https://t.example/r", "https://site.example/", adfilter::Xhr,
             "wss://t.example/r", "https://site.example/", adfilter::Websocket, "$~websocket"},
            {"||t.example/r$ping", "https://t.example/r", "https://site.example/", adfilter::Ping,
             "https://t.example/r", "https://site.example/", adfilter::Xhr, "$ping"},
            {"||t.example/r$~ping", "https://t.example/r", "https://site.example/", adfilter::Xhr,
             "https://t.example/r", "https://site.example/", adfilter::Ping, "$~ping"},
            {"||t.example/r$other", "https://t.example/r", "https://site.example/", adfilter::Other,
             "https://t.example/r", "https://site.example/", adfilter::Script, "$other"},
            {"||t.example/r$~other", "https://t.example/r", "https://site.example/", adfilter::Script,
             "https://t.example/r", "https://site.example/", adfilter::Other, "$~other"},
            // Party options: third-party/3p, ~third-party/1p
            {"||p.example/ad.js$third-party", "https://p.example/ad.js", "https://site.example/", adfilter::Script,
             "https://p.example/ad.js", "https://sub.p.example/", adfilter::Script, "$third-party"},
            {"||p.example/ad.js$3p", "https://p.example/ad.js", "https://site.example/", adfilter::Script,
             "https://p.example/ad.js", "https://p.example/", adfilter::Script, "$3p"},
            {"||p.example/ad.js$~third-party", "https://p.example/ad.js", "https://sub.p.example/", adfilter::Script,
             "https://p.example/ad.js", "https://site.example/", adfilter::Script, "$~third-party"},
            {"||p.example/ad.js$1p", "https://p.example/ad.js", "https://p.example/", adfilter::Script,
             "https://p.example/ad.js", "https://site.example/", adfilter::Script, "$1p"},
            // domain=a|~b, match-case, combined options
            {"||d.example/a$domain=news.example|~clean.news.example", "https://d.example/a", "https://news.example/", adfilter::Script,
             "https://d.example/a", "https://clean.news.example/", adfilter::Script, "$domain=a|~b"},
            {"||d.example/a$domain=a.example|b.example", "https://d.example/a", "https://sub.b.example/", adfilter::Image,
             "https://d.example/a", "https://c.example/", adfilter::Image, "$domain=a|b"},
            {"/AdBanner.JS$match-case", "https://cdn.example/AdBanner.JS", "https://site.example/", adfilter::Script,
             "https://cdn.example/adbanner.js", "https://site.example/", adfilter::Script, "$match-case"},
            {"||c.example/x$script,third-party,domain=site.example", "https://c.example/x", "https://site.example/", adfilter::Script,
             "https://c.example/x", "https://site.example/", adfilter::Image, "combined type+party+domain"},
            {"||c.example/x$script,image", "https://c.example/x", "https://site.example/", adfilter::Image,
             "https://c.example/x", "https://site.example/", adfilter::Xhr, "multi-type OR"},
            // Exceptions, $important, $document
            {"||ex.example/a\n@@||ex.example/a$script", "https://ex.example/a", "https://site.example/", adfilter::Image,
             "https://ex.example/a", "https://site.example/", adfilter::Script, "@@ exception with type"},
            {"||ex.example/a\n@@||ex.example/a$third-party", "https://ex.example/a", "https://ex.example/", adfilter::Script,
             "https://ex.example/a", "https://site.example/", adfilter::Script, "@@ exception with party"},
            {"||imp.example/a$important\n@@||imp.example/a", "https://imp.example/a", "https://site.example/", adfilter::Script,
             "https://other.example/a", "https://site.example/", adfilter::Script, "$important beats @@"},
            {"||imp.example/a$important\n@@||imp.example/a$important,script", "https://imp.example/a", "https://site.example/", adfilter::Image,
             "https://imp.example/a", "https://site.example/", adfilter::Script, "@@$important beats $important for type"},
            {"||doc.example/ad.js\n@@||safe.example^$document", "https://doc.example/ad.js", "https://other.example/", adfilter::Script,
             "https://doc.example/ad.js", "https://safe.example/page", adfilter::Script, "@@$document disables blocker on page"},
            // Additional distinct pairs to exceed 120 distinct rule/request pairs (64 rows = 128 pairs).
            {"||port.example^$script", "https://port.example:8443/ad?1", "https://site.example/", adfilter::Script,
             "https://port.example:8443/ad?1", "https://site.example/", adfilter::Image, "||host^ with port and $script"},
            {"||end.example/path^", "https://end.example/path", "https://site.example/", adfilter::Image,
             "https://end.example/path2", "https://site.example/", adfilter::Image, "^ matches end of URL"},
            {"||multi.example/a*b*c.js", "https://multi.example/a111b222c.js", "https://site.example/", adfilter::Script,
             "https://multi.example/a111b222d.js", "https://site.example/", adfilter::Script, "multiple * wildcards"},
            {"|http://plain.example/x", "http://plain.example/x/1", "https://site.example/", adfilter::Image,
             "https://plain.example/x/1", "https://site.example/", adfilter::Image, "|http:// anchor"},
            {"/promo.png|", "https://cdn.example/dir/promo.png", "https://site.example/", adfilter::Image,
             "https://cdn.example/dir/promo.png.webp", "https://site.example/", adfilter::Image, "end anchor suffix"},
            {"/ads/v2/slot", "https://shop.example/ads/v2/slot/hero", "https://shop.example/", adfilter::Image,
             "https://shop.example/ads/v3/slot/hero", "https://shop.example/", adfilter::Image, "first-party path substring"},
            {"||sub.example/r$script,third-party", "https://a.sub.example/r", "https://site.example/", adfilter::Script,
             "https://a.sub.example/r", "https://b.sub.example/", adfilter::Script, "same registrable domain is 1p"},
            {"||sub.example/r$script,1p", "https://a.sub.example/r", "https://b.sub.example/", adfilter::Script,
             "https://a.sub.example/r", "https://site.example/", adfilter::Script, "1p matches sibling subdomain"},
            {"||uk.example.co.uk/r$3p", "https://uk.example.co.uk/r", "https://other.co.uk/", adfilter::Xhr,
             "https://uk.example.co.uk/r", "https://www.example.co.uk/", adfilter::Xhr, "public suffix 3p/1p boundary"},
            {"||t.example/m$media,third-party", "https://t.example/m", "https://site.example/", adfilter::Media,
             "https://t.example/m", "https://t.example/", adfilter::Media, "$media,third-party"},
            {"||t.example/f$font,domain=news.example", "https://t.example/f", "https://news.example/", adfilter::Font,
             "https://t.example/f", "https://blog.example/", adfilter::Font, "$font,domain="},
            {"||t.example/p$ping,domain=~safe.example", "https://t.example/p", "https://news.example/", adfilter::Ping,
             "https://t.example/p", "https://safe.example/", adfilter::Ping, "$ping,domain=~"},
            {"||t.example/w$websocket,3p", "wss://t.example/w", "https://site.example/", adfilter::Websocket,
             "wss://t.example/w", "https://t.example/", adfilter::Websocket, "$websocket,3p"},
            {"||t.example/s$stylesheet,~third-party", "https://t.example/s", "https://t.example/", adfilter::Stylesheet,
             "https://t.example/s", "https://site.example/", adfilter::Stylesheet, "$stylesheet,~third-party"},
            {"||t.example/i$subdocument,domain=a.example|b.example", "https://t.example/i", "https://a.example/", adfilter::Subdocument,
             "https://t.example/i", "https://c.example/", adfilter::Subdocument, "$subdocument,domain=a|b"},
            {"||t.example/o$other,~script", "https://t.example/o", "https://site.example/", adfilter::Other,
             "https://t.example/o", "https://site.example/", adfilter::Image, "$other,~script"},
            {"||t.example/x$xmlhttprequest,match-case", "https://t.example/x", "https://site.example/", adfilter::Xhr,
             "https://t.example/X", "https://site.example/", adfilter::Xhr, "$xmlhttprequest,match-case"},
            {"||neg.example/a$domain=~a.example|~b.example", "https://neg.example/a", "https://c.example/", adfilter::Script,
             "https://neg.example/a", "https://sub.b.example/", adfilter::Script, "multi-negated domain"},
            {"||ex2.example/a\n@@||ex2.example/a$~image", "https://ex2.example/a", "https://site.example/", adfilter::Image,
             "https://ex2.example/a", "https://site.example/", adfilter::Xhr, "@@ exception with ~type"},
            {"||ex3.example/a\n@@||ex3.example/a$domain=ok.example", "https://ex3.example/a", "https://bad.example/", adfilter::Script,
             "https://ex3.example/a", "https://sub.ok.example/", adfilter::Script, "@@ exception with domain"},
            {"||imp2.example/a$script,important\n@@||imp2.example/a$script", "https://imp2.example/a", "https://site.example/", adfilter::Script,
             "https://imp2.example/a", "https://site.example/", adfilter::Image, "$script,important vs @@$script"},
            {"||doc2.example/ad.js\n@@|https://safe.example/app/$document", "https://doc2.example/ad.js", "https://safe.example/other/", adfilter::Script,
             "https://doc2.example/ad.js", "https://safe.example/app/index", adfilter::Script, "@@$document scoped to path"},
        };
        int pairs = 0;
        for (const Case &c : cases) {
            BlockRules br;
            br.parseList(QByteArray("[Adblock Plus 2.0]\n") + c.rule + "\n");
            check(blocks(br, c.blockUrl, c.blockPage, c.blockType),
                  QString("F13 C02 block: %1").arg(c.label));
            check(!blocks(br, c.allowUrl, c.allowPage, c.allowType),
                  QString("F13 C02 allow: %1").arg(c.label));
            const auto r1 = adfilter::Request::make(QUrl(c.blockUrl), QUrl(c.blockPage), c.blockType);
            const auto r2 = adfilter::Request::make(QUrl(c.allowUrl), QUrl(c.allowPage), c.allowType);
            check(br.network.matchBlock(r1).block == br.network.linearMatch(r1, false),
                  QString("F13 C02 linear eq block: %1").arg(c.label));
            check(br.network.matchBlock(r2).block == br.network.linearMatch(r2, false),
                  QString("F13 C02 linear eq allow: %1").arg(c.label));
            pairs += 2;
        }
        check(pairs >= 120, QString("F13 C02 covered %1 distinct pairs (>=120)").arg(pairs));
    }

    // F13 C03: unimplemented options skipped and counted, never applied wider.
    {
        BlockRules unimpl;
        unimpl.parseList("[Adblock Plus 2.0]\n"
                         "||u1.example^$redirect=noopjs\n"
                         "||u2.example^$removeparam=utm_source\n"
                         "||u3.example^$csp=script-src 'none'\n"
                         "||u4.example^$popup\n"
                         "||u5.example^$unknownopt=1\n");
        check(unimpl.skippedRules == 5, QString("F13 C03 all 5 unimplemented options skipped, got %1").arg(unimpl.skippedRules));
        for (const char *u : {"https://u1.example/a.js", "https://u2.example/a?utm_source=x",
                              "https://u3.example/a", "https://u4.example/a", "https://u5.example/a"}) {
            check(!blocks(unimpl, u, "https://site.example/", adfilter::Script),
                  QString("F13 C03 unimplemented rule blocks nothing: %1").arg(u));
        }
    }

    // F13 C04: cosmetic parsing (generic, per site, negated site, exception, invalid, procedural, hostile).
    {
        BlockRules cos;
        cos.parseList("[Adblock Plus 2.0]\n"
                      "##.generic-ad\n"
                      "site.example,~clean.site.example##.site-ad\n"
                      "site.example#@#.excepted-ad\n"
                      "##.excepted-ad\n"
                      "##.bad-brace{background:red}\n"
                      "##.bad-close</style><script>alert(1)</script>\n"
                      "##.bad-slash\\20\n"
                      "##div:has-text(Sponsored)\n"
                      "##div:upward(2)\n"
                      "site.example#?#.proc-ad\n"
                      "site.example##+js(nobab)\n"
                      "##@import 'evil.css'\n"
                      "##.unbalanced[attr\n");
        check(cos.cosmeticRules == 4, QString("F13 C04 4 valid cosmetic rules, got %1").arg(cos.cosmeticRules));
        check(cos.skippedRules == 9, QString("F13 C04 9 hostile/procedural/invalid rules skipped, got %1").arg(cos.skippedRules));
        const QByteArray siteCss = cos.cosmetic.stylesheetFor("site.example");
        check(siteCss.contains(".generic-ad{display:none!important}"), "F13 C04 generic rule on site.example");
        check(siteCss.contains(".site-ad{display:none!important}"), "F13 C04 site rule on site.example");
        check(!siteCss.contains(".excepted-ad"), "F13 C04 #@# exception removes selector on site.example");
        check(!siteCss.contains("bad-brace") && !siteCss.contains("</style") && !siteCss.contains("bad-slash")
                  && !siteCss.contains("has-text") && !siteCss.contains("alert("),
              "F13 C04 no hostile or procedural selector in sheet");
        const QByteArray cleanCss = cos.cosmetic.stylesheetFor("clean.site.example");
        check(cleanCss.contains(".generic-ad{display:none!important}"), "F13 C04 generic rule on negated subdomain");
        check(!cleanCss.contains(".site-ad"), "F13 C04 ~clean.site.example excludes site rule");
        const QByteArray otherCss = cos.cosmetic.stylesheetFor("other.example");
        check(otherCss.contains(".generic-ad{display:none!important}"), "F13 C04 generic rule on other.example");
        check(otherCss.contains(".excepted-ad{display:none!important}"), "F13 C04 site #@# does not affect other.example");
        check(!otherCss.contains(".site-ad"), "F13 C04 site rule does not leak to other.example");
        const QByteArray genHideCss = cos.cosmetic.stylesheetFor("site.example", true);
        check(!genHideCss.contains(".generic-ad") && genHideCss.contains(".site-ad"),
              "F13 C04 $generichide suppresses generic rules but keeps site rules");
    }
    checkEq(QString::fromLatin1(bomPlain.match("first.example")), "first.example", "a BOM does not eat the first entry");
    check(bomPlain.listDomains == 2 && bomPlain.skippedRules == 0,
          QString("BOM list: 2 domains, nothing skipped, got %1 and %2").arg(bomPlain.listDomains).arg(bomPlain.skippedRules));
    BlockRules bomAbp;
    bomAbp.parseList("\xEF\xBB\xBF[Adblock Plus 2.0]\n! a bare token is a URL substring rule here\nbare.example\n");
    checkEq(QString::fromLatin1(bomAbp.match("bare.example")), "", "a BOM does not hide the [Adblock header");

    // A plain or hosts line that is only a public suffix would block every site under it.
    BlockRules suffixes;
    suffixes.parseList("co.uk\ngithub.io\n0.0.0.0 s3.amazonaws.com\nads.example.co.uk\nxn--mnchen-3ya.de\ntrack_1.example\n");
    checkEq(QString::fromLatin1(suffixes.match("www.bbc.co.uk")), "", "a co.uk line does not block bbc.co.uk");
    checkEq(QString::fromLatin1(suffixes.match("foo.github.io")), "", "a github.io line does not block its sites");
    checkEq(QString::fromLatin1(suffixes.match("bucket.s3.amazonaws.com")), "", "a hosts line for a suffix is skipped too");
    checkEq(QString::fromLatin1(suffixes.match("x.ads.example.co.uk")), "ads.example.co.uk", "a host under a suffix still blocks");
    checkEq(QString::fromLatin1(suffixes.match("xn--mnchen-3ya.de")), "xn--mnchen-3ya.de", "a punycode entry still blocks");
    checkEq(QString::fromLatin1(suffixes.match("track_1.example")), "track_1.example", "an underscore host still blocks");
    check(suffixes.listDomains == 3 && suffixes.skippedRules == 3,
          QString("3 suffix lines skipped and counted, got %1 domains and %2 skipped").arg(suffixes.listDomains).arg(suffixes.skippedRules));

    // Each parser guard on its own (one mutant once dropped all three and survived).
    BlockRules dotless;
    dotless.parseList("intranet\n0.0.0.0 router\n");
    check(dotless.blocked.isEmpty() && dotless.listDomains == 0 && dotless.skippedRules == 2,
          QString("dotless names never become rules, got %1 domains, %2 skipped").arg(dotless.listDomains).arg(dotless.skippedRules));
    BlockRules localNames;
    localNames.parseList("0.0.0.0 localhost.localdomain\n127.0.0.1 ip6-allnodes.example\n");
    check(!localNames.blocked.contains("localhost.localdomain") && !localNames.blocked.contains("ip6-allnodes.example")
              && localNames.listDomains == 0 && localNames.skippedRules == 0,
          QString("a hosts file's local names are left out silently, got %1 domains, %2 skipped")
              .arg(localNames.listDomains).arg(localNames.skippedRules));
    BlockRules twoFields;
    twoFields.parseList("ads.one.example ads.two.example\n");
    check(twoFields.blocked.isEmpty() && twoFields.skippedRules == 1,
          "a line of two names without a hosts address is not a domain list entry");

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

// F12 C07: a reload swaps the rule set while requests are being matched on other threads.
// The GUI thread only exchanges a pointer; the old set is freed on a pool thread.
std::shared_ptr<const BlockRules> generatedRules(int domains, const QByteArray &tag) {
    auto rules = std::make_shared<BlockRules>();
    rules->blocked.reserve(domains + 2);
    for (int i = 0; i < domains; ++i)
        rules->blocked.insert("d" + QByteArray::number(i) + "." + tag + ".example");
    rules->blocked.insert("always.example");
    rules->blocked.insert(tag + ".only.example");
    return rules;
}

struct SwapRound {
    int wrong = 0;
    qint64 swapNs = 0;
    qint64 slowestNs = 0;
};

SwapRound swapRound() {
    AdBlocker blocker;
    blocker.swapRules(generatedRules(300000, "old"));
    std::atomic<bool> stop{false};
    std::atomic<int> wrong{0};
    std::atomic<long long> matched{0};
    std::atomic<qint64> slowestNs{0};
    QList<QThread *> threads;
    for (int t = 0; t < 4; ++t) {
        threads << QThread::create([&] {
            bool seenNew = false;
            QElapsedTimer call;
            while (!stop.load()) {
                call.start();
                const QString always = blocker.matchedDomain("x.always.example");
                const QString never = blocker.matchedDomain("never.example");
                const QString newOnly = blocker.matchedDomain("new.only.example");
                const QString oldOnly = blocker.matchedDomain("old.only.example");
                const qint64 took = call.nsecsElapsed();
                qint64 slowest = slowestNs.load();
                while (took > slowest && !slowestNs.compare_exchange_weak(slowest, took)) {}
                if (always != "always.example" || !never.isEmpty())
                    ++wrong;
                // Each answer comes from one whole set, and once the new set has answered the
                // old one never answers again (newOnly is asked first, so both at once is torn).
                if ((!newOnly.isEmpty() && !oldOnly.isEmpty()) || (seenNew && (newOnly.isEmpty() || !oldOnly.isEmpty())))
                    ++wrong;
                seenNew = seenNew || !newOnly.isEmpty();
                ++matched;
            }
        });
        threads.last()->start();
    }
    while (matched.load() < 2000)
        QThread::yieldCurrentThread();
    auto next = generatedRules(300000, "new");
    slowestNs = 0;
    const long long before = matched.load();
    QElapsedTimer timer;
    timer.start();
    blocker.swapRules(std::move(next));
    SwapRound round;
    round.swapNs = timer.nsecsElapsed();
    // Long enough for the old set to be freed while the threads keep matching.
    QThreadPool::globalInstance()->waitForDone();
    while (matched.load() < before + 2000)
        QThread::yieldCurrentThread();
    stop = true;
    for (QThread *thread : threads) {
        thread->wait();
        delete thread;
    }
    round.wrong = wrong.load();
    round.slowestNs = slowestNs.load();
    checkEq(blocker.matchedDomain("d299999.new.example"), "d299999.new.example", "the new set is in place");
    checkEq(blocker.matchedDomain("d1.old.example"), "", "the old set is gone");
    return round;
}

void ruleSwapChecks() {
    // Timings are the best of three rounds: other builds share this machine, and one
    // preempted thread is not the free landing in the wrong place.
    int wrong = 0;
    qint64 swapNs = std::numeric_limits<qint64>::max();
    qint64 slowestNs = std::numeric_limits<qint64>::max();
    for (int i = 0; i < 3; ++i) {
        const SwapRound round = swapRound();
        wrong += round.wrong;
        swapNs = std::min(swapNs, round.swapNs);
        slowestNs = std::min(slowestNs, round.slowestNs);
    }
    check(wrong == 0, QString("no wrong answer while the set is swapped, got %1").arg(wrong));
    check(swapNs < 2000000, QString("the GUI-thread part of a 300,000-domain swap is under 2 ms, took %1 us").arg(swapNs / 1000));
    // Freeing the old set where a request is matched would stall that request for as long as
    // the free takes (tens of milliseconds at this size).
    check(slowestNs < 15000000,
          QString("no request waits on the old set being freed, slowest took %1 us").arg(slowestNs / 1000));
    if (qEnvironmentVariableIsSet("NDS_BENCH_SWAP")) {
        auto alone = generatedRules(300000, "free");
        QElapsedTimer freeTimer;
        freeTimer.start();
        alone.reset();
        std::printf("bench-swap: GUI-thread swap %lld us; slowest request during the swap %lld us; "
                    "freeing a 300,000-domain set where it is dropped %lld us\n",
                    static_cast<long long>(swapNs / 1000), static_cast<long long>(slowestNs / 1000),
                    static_cast<long long>(freeTimer.nsecsElapsed() / 1000));
    }
}

// --- Clear site data: what one "site" covers -------------------------------------------

// A Chromium Cookies file with the given (host_key, name) rows, all live and persistent.
void writeCookieFixture(const QString &dbPath, const QList<QPair<QString, QString>> &rows) {
    constexpr qint64 chromiumEpochOffsetUs = 11644473600000000LL;
    const qint64 futureUs = QDateTime::currentMSecsSinceEpoch() * 1000LL + chromiumEpochOffsetUs + 3600LL * 1000000LL;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "nds-checks-cookie-fixture");
        db.setDatabaseName(dbPath);
        check(db.open(), "open cookie fixture " + dbPath);
        QSqlQuery q(db);
        check(q.exec("CREATE TABLE cookies(host_key TEXT NOT NULL, name TEXT NOT NULL, path TEXT NOT NULL, "
                     "is_secure INTEGER NOT NULL, is_httponly INTEGER NOT NULL, expires_utc INTEGER NOT NULL, "
                     "has_expires INTEGER NOT NULL, is_persistent INTEGER NOT NULL, top_frame_site_key TEXT NOT NULL DEFAULT '')"),
              "create cookie fixture table");
        for (const auto &[host, name] : rows) {
            q.prepare("INSERT INTO cookies(host_key, name, path, is_secure, is_httponly, expires_utc, has_expires, is_persistent) "
                      "VALUES(?,?,'/',1,0,?,1,1)");
            q.addBindValue(host);
            q.addBindValue(name);
            q.addBindValue(futureUs);
            check(q.exec(), "insert fixture cookie " + name);
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("nds-checks-cookie-fixture");
}

// Chromium writes its Cookies file in WAL mode, and rows can differ only in Secure.
void cookieFileChecks() {
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir for the WAL Cookies fixture");
    const QString dbPath = dir.filePath("Cookies");
    constexpr qint64 chromiumEpochOffsetUs = 11644473600000000LL;
    const qint64 futureUs = QDateTime::currentMSecsSinceEpoch() * 1000LL + chromiumEpochOffsetUs + 3600LL * 1000000LL;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "nds-checks-cookie-wal");
        db.setDatabaseName(dbPath);
        check(db.open(), "open the WAL Cookies fixture");
        QSqlQuery q(db);
        check(q.exec("PRAGMA journal_mode=WAL") && q.exec("PRAGMA wal_autocheckpoint=0"), "Cookies fixture in WAL mode");
        check(q.exec("CREATE TABLE cookies(host_key TEXT NOT NULL, name TEXT NOT NULL, path TEXT NOT NULL, "
                     "is_secure INTEGER NOT NULL, is_httponly INTEGER NOT NULL, expires_utc INTEGER NOT NULL, "
                     "has_expires INTEGER NOT NULL, is_persistent INTEGER NOT NULL, top_frame_site_key TEXT NOT NULL DEFAULT '')"),
              "create the WAL cookies table");
        const auto insert = [&](const char *host, const char *name, const char *path, int secure) {
            q.prepare("INSERT INTO cookies(host_key, name, path, is_secure, is_httponly, expires_utc, has_expires, is_persistent) "
                      "VALUES(?,?,?,?,0,?,1,1)");
            q.addBindValue(host);
            q.addBindValue(name);
            q.addBindValue(path);
            q.addBindValue(secure);
            q.addBindValue(futureUs);
            check(q.exec(), QString("insert WAL fixture cookie %1").arg(name));
        };
        // The Secure row first, so a load in table order would keep the plain one.
        insert("dup.example", "twin", "/", 1);
        insert("dup.example", "twin", "/", 0);
        insert("paths.example", "p", "", 0);
        insert("paths.example", "p", "/", 0);
        insert("paths.example", "q", "sub", 0);
        insert("paths.example", "q", "/sub", 0);
        check(q.exec("PRAGMA wal_checkpoint(TRUNCATE)"), "checkpoint the first rows into the main file");
        insert("wal.example", "late", "/", 0);
        check(QFileInfo(dbPath + "-wal").size() > 0, "the last row is only in the -wal file");

        SiteData sites(nullptr);
        check(sites.loadPersistedCookies(dbPath) == 4, "Cookies rows load: one per host, path and name");
        check(sites.cookieCount("wal.example") == 1, "a cookie still in the -wal file is read");
        const QList<QNetworkCookie> twins = sites.siteCookies("dup.example");
        check(twins.size() == 1 && twins.first().isSecure(),
              "two rows that differ only in Secure keep the Secure one, so a delete reaches both");
        check(sites.cookieCount("paths.example") == 2, "\"\" and \"/\", \"sub\" and \"/sub\" are one path each");
        db.close();
    }
    QSqlDatabase::removeDatabase("nds-checks-cookie-wal");
}

// An IDN site is one site in either spelling. Chromium stores cookie hosts in ASCII
// (punycode) while QUrl::host() gives Unicode for both spellings in Qt 6.
void idnSiteChecks() {
    const QString unicode = QString::fromUtf8("m\xC3\xBCnchen.de");
    const QString ace = "xn--mnchen-3ya.de";
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir for the IDN Cookies fixture");
    writeCookieFixture(dir.filePath("Cookies"), {{"." + ace, "root"}, {"www." + ace, "www"}, {"other.example", "other"}});
    SiteData sites(nullptr);
    check(sites.loadPersistedCookies(dir.filePath("Cookies")) == 3, "IDN fixture cookies loaded");

    const QString siteU = sites.siteFor("https://" + unicode + "/");
    const QString siteA = sites.siteFor("https://" + ace + "/");
    checkEq(siteU, siteA, "both spellings of an IDN address are one site");
    checkEq(sites.siteFor("https://shop." + unicode + "/a"), siteA, "a subdomain of an IDN site is that site");
    checkEq(siteU, unicode, "the site reads as the person typed it");
    for (const QString &site : {unicode, ace, siteU}) {
        check(sites.cookieCount(site) == 2, QString("cookies stored in punycode count for %1, got %2").arg(site).arg(sites.cookieCount(site)));
        check(sites.inSite("https://www." + unicode + "/", site), "a Unicode address is in " + site);
        check(sites.inSite("https://www." + ace + "/", site), "a punycode address is in " + site);
        check(sites.inSite("shop." + ace, site) && sites.inSite("shop." + unicode, site), "both spellings of a bare host are in " + site);
        check(!sites.inSite("https://other.example/", site), "another site is not in " + site);
    }
    const QStringList origins = sites.storageOrigins(siteU, {"https://www." + unicode + "/page", "https://shop." + ace + "/"});
    for (const char *want : {"https://xn--mnchen-3ya.de", "http://xn--mnchen-3ya.de", "https://www.xn--mnchen-3ya.de",
                             "https://shop.xn--mnchen-3ya.de"})
        check(origins.contains(want), QString("IDN storage origin %1 listed (got %2)").arg(want, origins.join(' ')));
    bool allAscii = true;
    for (const QString &origin : origins) {
        const QUrl url(origin);
        if (!url.isValid() || url.toString(QUrl::FullyEncoded) != origin || url.path() != ""
            || std::any_of(origin.cbegin(), origin.cend(), [](QChar c) { return c.unicode() > 0x7f; }))
            allAscii = false;
    }
    check(allAscii && origins.size() == QSet<QString>(origins.cbegin(), origins.cend()).size(),
          "IDN storage origins are valid ASCII origins, each listed once: " + origins.join(' '));
    // Without a cookie store nothing is cleared, and the count stays as it was.
    check(sites.clearSite(siteU) == 0 && sites.cookieCount(siteU) == 2, "without a profile clearSite deletes nothing");
}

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
    check(sites.inSite("fe80::1", "fe80::1"), "a bare IPv6 host is in its own site");
    check(sites.inSite("[::1]", "::1"), "a bracketed IPv6 host is in its own site");
    check(sites.inSite("[::1]:8080", "::1"), "a bracketed IPv6 host:port is in its own site");
    check(sites.inSite("http://[::1]:8080/x", "::1"), "an IPv6 URL is in its own site");
    check(sites.inSite("example.com:8080", "example.com"), "a bare host:port is in its site");
    check(sites.inSite("sub.example.com:8443", "example.com"), "a subdomain host:port is in its site");
    checkEq(SiteData::hostOf("fe80::1"), "fe80::1", "hostOf bare IPv6");
    checkEq(SiteData::hostOf("[::1]"), "::1", "hostOf bracketed IPv6");
    checkEq(SiteData::hostOf("[::1]:8080"), "::1", "hostOf bracketed IPv6 with port");
    checkEq(SiteData::hostOf("example.com:8080"), "example.com", "hostOf host:port");
    checkEq(SiteData::hostOf("localhost:3000"), "localhost", "hostOf localhost:port");
    checkEq(SiteData::hostOf("http://[::1]:8080/x"), "::1", "hostOf IPv6 URL");
    checkEq(SiteData::hostOf("about:blank"), "", "hostOf about:blank is empty");
    checkEq(SiteData::hostOf("qrc:/home.html"), "", "hostOf qrc is empty");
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
    const QStringList v6 = sites.storageOrigins("::1", {"http://[::1]:8080/app"});
    check(v6 == QStringList({"http://[::1]:8080", "https://[::1]", "http://[::1]"}),
          QString("IPv6 storageOrigins brackets the host, got %1").arg(v6.join(' ')));
    const QStringList fe80 = sites.storageOrigins("fe80::1", {});
    check(fe80 == QStringList({"https://[fe80::1]", "http://[fe80::1]"}),
          QString("bare IPv6 storageOrigins brackets the host, got %1").arg(fe80.join(' ')));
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
    check(sites.clearSite("site.example") == 0 && sites.cookieCount("site.example") == 7,
          "without a cookie store, clearSite deletes nothing even with cookies known");
    SiteData noSession(nullptr);
    check(noSession.loadPersistedCookies(dbPath, false) == 7 && noSession.cookieCount("site.example") == 6,
          "session cookies skipped when restoreSessionCookies is false");

    idnSiteChecks();
    cookieFileChecks();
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

    // Composed main-frame HTTPS-only + tracking-parameter stripping (single redirect, no loop) + Sec-GPC.
    AdBlocker priv;
    QUrl target;
    check(priv.decideMainFrame(QUrl("http://example.com/a?utm_source=tw&id=7#sec"), false, &target)
              == AdBlocker::MainFrameAction::Redirect,
          "http + tracking params redirects once");
    checkEq(target.toString(QUrl::FullyEncoded), "https://example.com/a?id=7#sec",
            "composed redirect upgrades to https AND strips tracking params together");
    check(priv.decideMainFrame(target, true, &target) == AdBlocker::MainFrameAction::Allow,
          "resulting clean https URL is allowed with no second redirect");
    check(priv.decideMainFrame(QUrl("https://example.com/a?id=7&utm_source=forced#sec"), true, &target)
              == AdBlocker::MainFrameAction::Allow,
          "server re-adding a tracking param on redirect does not loop");

    // Paused host skips tracking stripping and Sec-GPC.
    priv.toggleHostAllowed("paused.example");
    check(priv.decideMainFrame(QUrl("https://paused.example/?fbclid=123"), false, &target)
              == AdBlocker::MainFrameAction::Allow,
          "paused host skips tracking param stripping");
    check(!priv.shouldSendGpc(QUrl("https://paused.example/"), QUrl("https://paused.example/"), true),
          "paused host does not send Sec-GPC on main frame");
    check(!priv.shouldSendGpc(QUrl("https://cdn.other.example/a.js"), QUrl("https://paused.example/"), false),
          "paused host does not send Sec-GPC on subresources");
    check(priv.shouldSendGpc(QUrl("https://example.com/"), QUrl("https://example.com/"), true),
          "unpaused https page sends Sec-GPC");
    check(!priv.shouldSendGpc(QUrl("file:///tmp/x.html"), QUrl("file:///tmp/x.html"), true),
          "non-http(s) URL does not send Sec-GPC");

    priv.setStripTrackingParams(false);
    check(priv.decideMainFrame(QUrl("https://clean-off.example/?fbclid=123"), false, &target)
              == AdBlocker::MainFrameAction::Allow,
          "with stripTrackingParams off, tracking params stay");
    priv.setSendGpc(false);
    check(!priv.shouldSendGpc(QUrl("https://example.com/"), QUrl("https://example.com/"), true),
          "with sendGpc off, Sec-GPC is not sent");
}

// --- The real login.js mask, run in QJSEngine ----------------------------------------

// The "// checks: begin <name>" ... "// checks: end <name>" part of the shipped login.js.
QString loginJsPart(const QString &name) {
    QFile file(":/login.js");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString source = QString::fromUtf8(file.readAll());
    const QString begin = "// checks: begin " + name + "\n";
    const QString end = "// checks: end " + name;
    const qsizetype from = source.indexOf(begin);
    const qsizetype to = source.indexOf(end, from);
    return from < 0 || to < 0 ? QString() : source.mid(from + begin.size(), to - from - begin.size());
}

// Runs login.js's own send() and maskPayload() the way a submitted login does, and returns
// the console line it would print. Only what a page's isolated world has and QJSEngine lacks
// is stubbed here (TextEncoder, crypto.getRandomValues, btoa, console, location); the SHA-256,
// the keystream and the message come from the shipped file.
class LoginJs {
public:
    LoginJs(const QString &nonce, const QString &maskKey) {
        const QString send = loginJsPart("send");
        const QString mask = loginJsPart("mask");
        check(!send.isEmpty() && !mask.isEmpty(), "login.js has its checks: send and mask parts");
        const QString program = QStringLiteral(R"JS((function () {
    var lines = [];
    var console = { log: function (line) { lines.push(String(line)); } };
    var location = { origin: 'https://login.example' };
    function TextEncoder() {}
    TextEncoder.prototype.encode = function (text) {
        var out = [];
        for (var i = 0; i < text.length; ++i) {
            var c = text.codePointAt(i);
            if (c > 0xffff) ++i;
            if (c < 0x80) out.push(c);
            else if (c < 0x800) out.push(0xc0 | (c >> 6), 0x80 | (c & 63));
            else if (c < 0x10000) out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
            else out.push(0xf0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
        }
        return new Uint8Array(out);
    };
    var crypto = { getRandomValues: function (a) { for (var i = 0; i < a.length; ++i) a[i] = Math.floor(Math.random() * 256); return a; } };
    function btoa(bin) {
        var abc = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/', out = '';
        for (var i = 0; i < bin.length; i += 3) {
            var n = (bin.charCodeAt(i) << 16) | ((i + 1 < bin.length ? bin.charCodeAt(i + 1) : 0) << 8) | (i + 2 < bin.length ? bin.charCodeAt(i + 2) : 0);
            out += abc[(n >> 18) & 63] + abc[(n >> 12) & 63] + (i + 1 < bin.length ? abc[(n >> 6) & 63] : '=') + (i + 2 < bin.length ? abc[n & 63] : '=');
        }
        return out;
    }
    var __ndNonce = %1, __ndMaskKey = %2;
%3
%4
    return function (json) {
        var masked = maskPayload(JSON.parse(json));
        send({ t: 'save-masked', s: masked.s, d: masked.d });
        return lines[lines.length - 1];
    };
})())JS")
                                    .arg(jsString(nonce), jsString(maskKey), send, mask);
        m_submit = m_engine.evaluate(program, "login.js");
        check(!m_submit.isError() && m_submit.isCallable(), "login.js mask code runs in QJSEngine: " + m_submit.toString());
    }

    // The console line for a submitted login given as compact JSON.
    QString submit(const QString &json) {
        const QJSValue line = m_submit.call({QJSValue(json)});
        check(!line.isError(), "login.js masks a login: " + line.toString());
        return line.toString();
    }

private:
    static QString jsString(const QString &text) {
        return QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
    }
    QJSEngine m_engine;
    QJSValue m_submit;
};

// The masked payload of one console line: the JSON after the nonce.
QJsonObject loginLine(const QString &line, const QString &nonce) {
    if (!line.startsWith(nonce))
        return {};
    return QJsonDocument::fromJson(line.mid(nonce.size()).toUtf8()).object();
}

// --- Password vault (P0-2 IPv6, AES-GCM, generator, upsert) -------------------------

void vaultChecks(const QString &dataDir) {
    // Vault::originOf + IPv6 bracketing + passwordFillAllowed.
    checkEq(Vault::originOf("http://[::1]:8080/login"), "http://[::1]:8080", "originOf brackets IPv6 with port");
    checkEq(Vault::originOf(Vault::originOf("http://[::1]:8080/login")), "http://[::1]:8080",
            "IPv6 origin round-trips through originOf");
    checkEq(Vault::originOf("http://[::1]:80/"), "http://[::1]", "originOf drops default port 80 on IPv6");
    checkEq(Vault::originOf("https://[2001:db8::1]:443/path"), "https://[2001:db8::1]",
            "originOf brackets IPv6 and drops default port 443");
    checkEq(Vault::originOf("https://Example.COM:443/a"), "https://example.com", "originOf lowercases host");
    checkEq(Vault::originOf("ftp://example.com/"), "", "originOf rejects non-http(s)");
    checkEq(Vault::originOf("javascript:alert(1)"), "", "originOf rejects javascript:");

    check(Vault::passwordFillAllowed("https://example.com"), "https allowed for password fill");
    check(Vault::passwordFillAllowed("https://[2001:db8::1]"), "https IPv6 allowed for password fill");
    check(Vault::passwordFillAllowed("http://localhost:3000"), "http localhost allowed");
    check(Vault::passwordFillAllowed("http://127.0.0.1:8000"), "http 127.0.0.1 allowed");
    check(Vault::passwordFillAllowed(Vault::originOf("http://[::1]:8080/login")),
          "originOf(http://[::1]:8080/) matches passwordFillAllowed");
    check(Vault::passwordFillAllowed("http://[::1]"), "http [::1] without port allowed");
    check(!Vault::passwordFillAllowed("http://example.com"), "plain http remote host refused");
    check(!Vault::passwordFillAllowed("http://[2001:db8::1]"), "plain http non-loopback IPv6 refused");
    check(!Vault::passwordFillAllowed("file:///etc/passwd"), "file scheme refused");

    // AES-256-GCM seal / unseal + tamper rejection.
    const QByteArray key(32, '\x42');
    const QByteArray wrongKey(32, '\x24');
    const QByteArray plain = R"({"logins":[{"id":1,"origin":"https://a.example","user":"u","pass":"p"}]})";
    const QByteArray blob1 = Vault::seal(key, plain);
    const QByteArray blob2 = Vault::seal(key, plain);
    check(!blob1.isEmpty() && blob1 != blob2, "seal produces non-empty blobs with fresh random IVs");
    QByteArray out;
    check(Vault::unseal(key, blob1, &out) && out == plain, "unseal recovers exact plaintext");
    check(!Vault::unseal(wrongKey, blob1, &out) && out.isEmpty(), "wrong key rejected and output cleared");
    QByteArray badCipher = blob1;
    badCipher[badCipher.size() - 1] = badCipher[badCipher.size() - 1] ^ 0x01;
    check(!Vault::unseal(key, badCipher, &out) && out.isEmpty(), "tampered ciphertext rejected");
    QByteArray badTag = blob1;
    badTag[4 + 12] = badTag[4 + 12] ^ 0x80;
    check(!Vault::unseal(key, badTag, &out) && out.isEmpty(), "tampered GCM tag rejected");
    QByteArray badMagic = blob1;
    badMagic[0] = 'X';
    check(!Vault::unseal(key, badMagic, &out), "tampered magic header rejected");
    check(!Vault::unseal(key, blob1.left(10), &out), "truncated blob rejected");
    check(Vault::seal(QByteArray(16, 'a'), plain).isEmpty(), "seal rejects non-32-byte key");

    // End-to-end encrypted vault store (no keyring touched via openWithKey).
    const QString vaultPath = dataDir + "/check.vault";
    QFile::remove(vaultPath);
    {
        auto v = Vault::openWithKey(vaultPath, key, false);
        check(v->available(), "direct-key vault opens cleanly");
        check(v->upsertLogin("http://[::1]:8080/login", "alice", "s3cr3t!"), "upsertLogin saves IPv6 login");
        const QString script = v->fillScript("http://[::1]:8080", "alice", false);
        check(script.contains("alice") && script.contains("s3cr3t!"),
              "fillScript succeeds for http://[::1]:8080");
        check(v->upsertLogin("http://[::1]:8080/other", "alice", "updated99!"),
              "upsertLogin updates existing origin+user");
        const QVariantList items = v->list("");
        check(items.size() == 1, QString("upsert updated in place, got %1 entries").arg(items.size()));
        checkEq(v->reveal(items.first().toMap().value("id").toInt()), "updated99!", "revealed updated password");
        check(!v->upsertLogin("javascript:alert(1)", "a", "b"), "upsertLogin rejects invalid origin");
        check(!v->upsertLogin("https://example.com", "a", ""), "upsertLogin rejects empty password");

        // Password generator: clamped 12..64, all 4 character classes guaranteed, random.
        check(v->generatePassword().size() == 20, "generatePassword default length is 20");
        check(v->generatePassword(4).size() == 12, "generatePassword clamps min length to 12");
        check(v->generatePassword(200).size() == 64, "generatePassword clamps max length to 64");
        QSet<QString> seenPw;
        bool classesOk = true;
        for (int i = 0; i < 25; ++i) {
            const QString pw = v->generatePassword(16);
            seenPw.insert(pw);
            bool hasU = false, hasL = false, hasD = false, hasS = false;
            for (const QChar c : pw) {
                if (c.isUpper()) hasU = true;
                else if (c.isLower()) hasL = true;
                else if (c.isDigit()) hasD = true;
                else hasS = true;
            }
            if (!(pw.size() == 16 && hasU && hasL && hasD && hasS))
                classesOk = false;
        }
        check(classesOk, "generatePassword guarantees upper, lower, digit and symbol classes");
        check(seenPw.size() == 25, "generatePassword produces distinct random passwords");

        // The save-masked line: login.js's real masking code against Vault::unmaskPayload.
        check(v->maskKey().size() >= 64 && v->maskKey() != v->nonce() && !v->maskKey().contains(v->nonce())
                  && !v->nonce().contains(v->maskKey()),
              "the mask key is its own 256-bit secret, not the nonce");
        check(Vault::openWithKey(dataDir + "/check-key2.vault", key, true)->maskKey() != v->maskKey(),
              "each run gets its own mask key");
        LoginJs js(v->nonce(), v->maskKey());
        const QString shortJson = R"({"user":"alice","pass":"s3cr3t!"})";
        const QString line = js.submit(shortJson);
        const QJsonObject message = loginLine(line, v->nonce());
        check(message.value("t").toString() == "save-masked" && message.value("o").toString() == "https://login.example",
              "login.js sends save-masked behind the nonce: " + line);
        check(!line.contains("s3cr3t!") && !line.contains("alice") && !line.contains(v->maskKey()),
              "the console line carries neither the login nor the mask key");
        const QString salt = message.value("s").toString();
        const QString shortB64 = message.value("d").toString();
        check(QJsonDocument::fromJson(v->unmaskPayload(salt, shortB64).toUtf8()).object()
                  == QJsonDocument::fromJson(shortJson.toUtf8()).object(),
              "a login masked by login.js unmasks in the vault");

        // C++ mirror of login.js's keystream, for keys the page never has (kept in step with
        // maskPayload in src/login.js; the round trips above run the real one).
        auto maskWith = [](const QString &maskKey, const QString &saltHex, const QString &plainStr) -> QString {
            QByteArray bytes = plainStr.toUtf8();
            const QByteArray prefix = maskKey.toUtf8() + ':' + saltHex.toUtf8() + ':';
            for (qsizetype off = 0, counter = 0; off < bytes.size(); off += 32, ++counter) {
                const QByteArray block = QCryptographicHash::hash(prefix + QByteArray::number(counter), QCryptographicHash::Sha256);
                const qsizetype n = std::min<qsizetype>(32, bytes.size() - off);
                for (qsizetype i = 0; i < n; ++i)
                    bytes[off + i] = static_cast<char>(bytes[off + i] ^ block[i]);
            }
            return QString::fromLatin1(bytes.toBase64());
        };
        // One console line carries the nonce, the salt and the masked data. A keystream made
        // from the nonce would let anyone holding that line unmask the password.
        const QString fromLogLine = maskWith(v->nonce(), salt, shortJson);
        check(!v->unmaskPayload(salt, fromLogLine).contains("s3cr3t!"),
              "a payload masked with the nonce alone (what one log line shows) does not unmask");
        check(!v->unmaskPayload(salt, shortB64).isEmpty() && maskWith(v->maskKey(), salt, shortJson) == shortB64,
              "the C++ mirror matches login.js");

        // Multi-block (>64 bytes) + multi-byte UTF-8 characters (accented, CJK, 4-byte emoji).
        const QString longUtf8Json = QString::fromUtf8(
            "{\"user\":\"\xC3\xA9lise@\xE6\x9D\xB1\xE4\xBA\xAC.example\",\"pass\":\"p\xC3\xA4ssw\xC3\xB6rd\xF0\x9F\x94\x90"
            "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-extra-block-padding!\"}");
        const QJsonObject longMessage = loginLine(js.submit(longUtf8Json), v->nonce());
        const QString longSalt = longMessage.value("s").toString();
        const QString longB64 = longMessage.value("d").toString();
        check(v->unmaskPayload(longSalt, longB64) == longUtf8Json,
              "a multi-block non-ASCII login masked by login.js unmasks in the vault");
        // Each 32-byte block has its own keystream: XOR of the masked bytes with the known
        // plaintext gives the keystream, and its blocks must differ.
        const QByteArray longPlain = longUtf8Json.toUtf8();
        const QByteArray longMasked = QByteArray::fromBase64(longB64.toLatin1());
        QByteArray stream(longMasked.size(), 0);
        for (qsizetype i = 0; i < longMasked.size() && i < longPlain.size(); ++i)
            stream[i] = static_cast<char>(longMasked[i] ^ longPlain[i]);
        check(longMasked.size() == longPlain.size() && stream.size() > 96 && stream.mid(0, 32) != stream.mid(32, 32)
                  && stream.mid(32, 32) != stream.mid(64, 32),
              "login.js's keystream changes from block to block");
        check(js.submit(shortJson) != line, "every submit gets a fresh salt");

        // Wrong salt or wrong mask key must garble the output (never recover plaintext).
        const QString wrongSaltOut = v->unmaskPayload("fedcba9876543210fedcba9876543210", longB64);
        check(wrongSaltOut != longUtf8Json && !wrongSaltOut.contains("extra-block-padding"),
              "unmaskPayload with wrong salt does not recover plaintext");
        auto otherVault = Vault::openWithKey(dataDir + "/check-other.vault", key, true);
        const QString wrongKeyOut = otherVault->unmaskPayload(longSalt, longB64);
        check(wrongKeyOut != longUtf8Json && !wrongKeyOut.contains("extra-block-padding"),
              "unmaskPayload with another run's mask key does not recover plaintext");

        // Invalid base64 / empty inputs return empty string.
        checkEq(v->unmaskPayload("", shortB64), "", "unmaskPayload rejects empty salt");
        checkEq(v->unmaskPayload(salt, ""), "", "unmaskPayload rejects empty payload");
        checkEq(v->unmaskPayload(salt, "!!!not-valid-base64!!!"), "", "unmaskPayload rejects invalid base64");
        // The caps: a salt up to 128 characters and a payload up to 64 KiB, nothing longer.
        const QString salt128(128, 'a'), salt129(129, 'a');
        checkEq(v->unmaskPayload(salt128, maskWith(v->maskKey(), salt128, shortJson)), shortJson, "a 128-character salt is accepted");
        checkEq(v->unmaskPayload(salt129, maskWith(v->maskKey(), salt129, shortJson)), "", "a 129-character salt is refused");
        const QString atCap(65536, 'x'), overCap(65537, 'x');
        checkEq(v->unmaskPayload(salt, maskWith(v->maskKey(), salt, atCap)), atCap, "a 64 KiB payload is accepted");
        checkEq(v->unmaskPayload(salt, maskWith(v->maskKey(), salt, overCap)), "", "a payload over 64 KiB is refused");
    }
    {
        QFile f(vaultPath);
        const QFileDevice::Permissions mode = f.permissions() & ~(QFile::ReadUser | QFile::WriteUser | QFile::ExeUser);
        check(mode == (QFile::ReadOwner | QFile::WriteOwner), "vault file is 0600");
        // Reopen in private mode: reads saved login, refuses writes.
        auto priv = Vault::openWithKey(vaultPath, key, true);
        check(priv->available() && priv->list("").size() == 1, "private vault reads existing encrypted logins");
        check(!priv->upsertLogin("https://new.example", "bob", "pass123"), "private vault refuses upsertLogin");
        check(priv->list("").size() == 1, "failed private upsert leaves vault state untouched");
    }
    {
        // Tamper with vault file on disk: must fail to open.
        QFile f(vaultPath);
        check(f.open(QIODevice::ReadWrite), "open vault for tamper test");
        QByteArray data = f.readAll();
        data[data.size() - 1] = data[data.size() - 1] ^ 0xFF;
        f.seek(0);
        f.write(data);
        f.close();
        auto tampered = Vault::openWithKey(vaultPath, key, false);
        check(!tampered->available() && !tampered->problem().isEmpty(), "tampered vault file is rejected");
    }
    QFile::remove(vaultPath);
}

// --- Password vault: fill gates, offers, the list and what survives a reopen -----------

void vaultStoreChecks(const QString &dataDir) {
    const QByteArray key(32, '\x5a');
    const QString path = dataDir + "/check-store.vault";
    QFile::remove(path);
    const auto idOf = [](Vault &v, const QString &origin, const QString &user) {
        for (const QVariant &item : v.list(""))
            if (item.toMap().value("origin").toString() == origin && item.toMap().value("username").toString() == user)
                return item.toMap().value("id").toInt();
        return -1;
    };
    {
        auto v = Vault::openWithKey(path, key, false);
        check(v->upsertLogin("http://plain.example/login", "pat", "plainPw1"), "save a login on a plain-http site");
        check(v->upsertLogin("https://a.example/login", "alice", "alicePw1"), "save alice on a.example");
        check(v->upsertLogin("https://a.example/login", "zed", "zed</script><script>x()</script>"), "save zed on a.example");
        check(v->upsertLogin("https://b.example/", "bob", "bobPw1"), "save bob on b.example");
        const int alice = idOf(*v, "https://a.example", "alice");
        const int zed = idOf(*v, "https://a.example", "zed");
        const int plain = idOf(*v, "http://plain.example", "pat");

        // Row 1: the fill gates.
        checkEq(v->fillScript("http://plain.example", "pat", false), "", "no password fill over non-loopback http");
        checkEq(v->fillScriptForId(plain, "http://plain.example", false), "", "no password fill by id over non-loopback http");
        check(v->fillScript("http://plain.example", "pat", true).contains("pat"), "the user name alone may fill over http");
        checkEq(v->fillScriptForId(alice, "https://b.example", false), "", "a login is never filled into another origin");
        check(v->fillScriptForId(alice, "https://a.example", false).contains("alicePw1"), "a login fills into its own origin");
        const QString zedScript = v->fillScript("https://a.example", "zed", false);
        check(zedScript.contains("zed<\\/script><script>x()<\\/script>") && !zedScript.contains("</"),
              "a password with </script> is escaped in the fill script: " + zedScript);
        check(v->fillScript("https://a.example", "", false).contains("zed"),
              "with no name typed, the most recent login fills, not the first saved");

        // Row 5: offers, the list filter and ids.
        checkEq(v->offerState("https://a.example/x", "alice", "alicePw1"), "same", "an unchanged login is not offered");
        checkEq(v->offerState("https://a.example/x", "alice", "alicePw2"), "update", "a changed password offers an update");
        checkEq(v->offerState("https://a.example/x", "carol", "carolPw"), "new", "a new account offers a save");
        checkEq(v->offerState("https://a.example/x", "", "alicePw1"), "same", "a known password without a name is not offered");
        checkEq(v->offerState("https://a.example/x", "", "otherPw"), "new", "an unknown password without a name is new");
        check(v->list("zzz").isEmpty(), "a list query that matches nothing lists nothing");
        check(v->list("BOB").size() == 1 && v->list("b.example").size() == 1, "the list matches user names and sites");
        check(alice > 0 && zed > 0 && plain > 0 && alice != zed && zed != plain && alice != plain,
              QString("every saved login gets its own id (%1, %2, %3)").arg(alice).arg(zed).arg(plain));

        // Row 6: remove, never and import, each written to the file.
    }
    // Each change is made in a vault that has nothing else to save (the fills above leave a
    // pending last-used write that the destructor flushes) and reopened straight after.
    {
        auto v = Vault::openWithKey(path, key, false);
        v->remove(idOf(*v, "https://b.example", "bob"));
    }
    {
        auto v = Vault::openWithKey(path, key, false);
        check(v->available(), "the store vault reopens");
        check(idOf(*v, "https://b.example", "bob") < 0, "a removed login stays removed after a reopen");
        v->never("https://never.example/login");
        v->never("https://unnever.example/login");
    }
    {
        auto v = Vault::openWithKey(path, key, false);
        check(v->neverList() == QStringList({"https://never.example", "https://unnever.example"}),
              "never is kept after a reopen, got " + v->neverList().join(' '));
        checkEq(v->offerState("https://never.example/x", "u", "p"), "never", "a never site is not offered a save");
        v->removeNever("https://unnever.example");
    }
    {
        auto v = Vault::openWithKey(path, key, false);
        check(v->neverList() == QStringList{"https://never.example"},
              "removeNever is kept after a reopen, got " + v->neverList().join(' '));
        const QList<Vault::Login> rows{{"https://imported.example/", "ivy", "ivyPw"}};
        check(v->addImported(rows) == 1, "an imported login is added");
        check(v->addImported(rows) == 0, "importing the same login again adds nothing");
    }
    {
        auto v = Vault::openWithKey(path, key, false);
        check(v->list("imported.example").size() == 1, "an imported login is kept once after a reopen");
    }
    QFile::remove(path);
}

// --- Imported bookmarks and history ------------------------------------------------------

void importedHistoryChecks(const QString &dataDir) {
    {
        Backend b;
        b.clearHistory();
        const QVariantList bookmarks{QVariantMap{{"url", "javascript:alert(1)"}, {"title", "js"}},
                                     QVariantMap{{"url", "file:///etc/passwd"}, {"title", "file"}},
                                     QVariantMap{{"url", "https://kept-bookmark.example/"}, {"title", "Kept"}}};
        check(b.addImportedBookmarks("Imported", bookmarks) == 1, "only the https bookmark is imported");
        check(b.isBookmarked("https://kept-bookmark.example/") && !b.isBookmarked("javascript:alert(1)")
                  && !b.isBookmarked("file:///etc/passwd"),
              "javascript: and file: bookmarks are dropped");
        check(b.addImportedBookmarks("Imported", bookmarks) == 0, "the same bookmarks again add nothing");
        const QVariantList history{QVariantMap{{"url", "https://h.example/"}, {"title", "H"}, {"time", 1704067200}},
                                   QVariantMap{{"url", "https://h.example/"}, {"title", "H"}, {"time", 1704067200}},
                                   QVariantMap{{"url", "https://zero.example/"}, {"title", "Z"}, {"time", 0}},
                                   QVariantMap{{"url", "https://neg.example/"}, {"title", "N"}, {"time", -5}}};
        check(b.addImportedHistory(history) == 1, "a duplicate row and rows without a time are not imported");
        check(b.addImportedHistory(history) == 0, "importing the same history again adds nothing");
        check(b.searchHistory("", 10).size() == 1, "one imported visit");
        b.clearHistory();
        b.flushHistory();
    }
    for (const char *name : {"history.json", "bookmarks.json", ".bookmarks_unseeded"})
        QFile::remove(dataDir + "/" + QString::fromLatin1(name));
}

// --- Address-bar suggestions and history search against the v0.6.0 implementation (F12) -----

// The v0.6.0 searchHistory and suggest, copied unchanged except that the lists are parameters.
// The faster implementation must return these rows, in this order, for every input.
QVariantList referenceSearchHistory(const QVariantList &history, const QString &query, int limit) {
    QVariantList result;
    QSet<QString> seen;
    const QString needle = query.trimmed();
    for (int i = history.size() - 1; i >= 0 && result.size() < limit; --i) {
        const QVariantMap entry = history[i].toMap();
        const QString url = entry["url"].toString();
        if (!needle.isEmpty() && !url.contains(needle, Qt::CaseInsensitive)
            && !entry["title"].toString().contains(needle, Qt::CaseInsensitive))
            continue;
        if (needle.isEmpty() || !seen.contains(url)) {
            seen.insert(url);
            result.append(entry);
        }
    }
    return result;
}

QVariantList referenceSuggest(const QVariantList &bookmarks, const QVariantList &history, const QString &query,
                              int limit) {
    QVariantList result;
    const QString needle = query.trimmed();
    if (needle.isEmpty() || limit <= 0)
        return result;
    QSet<QString> seen;
    auto consider = [&](const QVariantMap &entry) {
        const QString url = entry["url"].toString();
        if (seen.contains(url))
            return;
        if (url.contains(needle, Qt::CaseInsensitive) || entry["title"].toString().contains(needle, Qt::CaseInsensitive)) {
            seen.insert(url);
            result.append(entry);
        }
    };
    for (int i = 0; i < bookmarks.size() && result.size() < limit; ++i)
        consider(bookmarks[i].toMap());
    for (int i = history.size() - 1; i >= 0 && result.size() < limit; --i)
        consider(history[i].toMap());
    return result;
}

// The history as the file holds it: independent of anything the search keeps in memory.
QVariantList historyFromFile(const QString &dataDir) {
    QVariantList list;
    QFile f(dataDir + "/history.json");
    if (!f.open(QIODevice::ReadOnly))
        return list;
    for (const auto &entry : QJsonDocument::fromJson(f.readAll()).array())
        list.append(entry.toObject().toVariantMap());
    return list;
}

void historySearchEquivalenceChecks(const QString &dataDir) {
    QRandomGenerator rng(20261208u);
    // Letters whose case folding differs between Latin-1, Greek, the Kelvin sign, the long s,
    // the dotted capital I, and a pair outside the BMP (Deseret).
    const QStringList words{"alpha", "Bravo", "CHARLIE", "straße", "STRASSE", "İstanbul", "ısı", "ſolar", "Kelvin",
                            "Kelvin", "ΣΊΣΥΦΟΣ", "σίσυφος", "ς", "\U00010428\U00010400", "Ünï", "ünï", "café",
                            "CAFÉ", "日本語", "Привет", "ПРИВЕТ", "a.b", "x_y", "100%", "q&a", "tab\there"};
    const auto word = [&]() { return words.at(int(rng.bounded(quint32(words.size())))); };
    const auto lowerAscii = [](QString s) {
        for (QChar &c : s)
            if (c.unicode() < 128)
                c = c.toLower();
        return s;
    };

    Backend b;
    b.clearHistory();
    QVariantList marks;
    for (int i = 0; i < 40; ++i)
        marks.append(QVariantMap{{"url", QString("https://mark%1.example/%2").arg(i).arg(lowerAscii(word()))},
                                 {"title", word() + " " + word()}});
    // A bookmark and a history entry sharing one URL: the bookmark row must win, once.
    marks.append(QVariantMap{{"url", "https://shared.example/"}, {"title", "Shared bookmark"}});
    b.addImportedBookmarks("F12", marks);

    // 1,500 addresses visited over and over give the repeated URLs with different titles that the
    // de-duplication has to handle, and 5,300 visits run into the 5,000 cap.
    QStringList urls;
    for (int i = 0; i < 1500; ++i)
        urls << QString("https://%1.example/%2/%3").arg(lowerAscii(word()), QString::number(i % 97), lowerAscii(word()));
    urls << "https://shared.example/";
    const auto visit = [&]() {
        const QString url = urls.at(int(rng.bounded(quint32(urls.size()))));
        b.recordVisit(url, rng.bounded(7u) == 0 ? QString() : word() + " " + word() + " " + QString::number(rng.bounded(50u)));
    };
    for (int i = 0; i < 5300; ++i)
        visit();
    b.flushHistory();

    QVariantList reference = historyFromFile(dataDir);
    QVariantList refMarks = b.bookmarks();
    check(reference.size() == 5000, QString("the equivalence fixture holds 5,000 entries, got %1").arg(reference.size()));

    QStringList pool;
    for (const QVariant &e : reference.mid(0, 400))
        pool << e.toMap()["url"].toString() << e.toMap()["title"].toString();
    for (const QVariant &m : refMarks)
        pool << m.toMap()["url"].toString() << m.toMap()["title"].toString();
    const auto swapCase = [](QString s) {
        for (QChar &c : s)
            c = c.isUpper() ? c.toLower() : c.toUpper();
        return s;
    };
    const auto slice = [&](const QString &s) {
        if (s.isEmpty())
            return s;
        const int from = int(rng.bounded(quint32(s.size())));
        return s.mid(from, 1 + int(rng.bounded(quint32(std::min<int>(12, s.size() - from)))));
    };
    const QList<int> limits{1, 8, 8, 8, 200, 6000, 0, -1};

    int compared = 0;
    int mismatches = 0;
    const auto compare = [&](const QString &q, int limit) {
        ++compared;
        const bool sameSearch = b.searchHistory(q, limit) == referenceSearchHistory(reference, q, limit);
        const bool sameSuggest = b.suggest(q, limit) == referenceSuggest(refMarks, reference, q, limit);
        if (sameSearch && sameSuggest)
            return;
        if (++mismatches <= 5)
            std::fprintf(stderr, "FAIL history search differs for \"%s\" (limit %d): %s\n", qPrintable(q), limit,
                         sameSearch ? "suggest" : "searchHistory");
    };

    // Typed one character at a time, then deleted again: each keystroke extends or shortens the
    // text before it, which is when a search may reuse the previous one's matches.
    const auto typeChain = [&](const QString &text, int limit) {
        for (int n = 1; n <= text.size(); ++n)
            compare(text.left(n), limit);
        for (int n = text.size() - 1; n >= 1; --n)
            compare(text.left(n), limit);
    };
    // Changes the history between the queries, the way the browser does. The reference is
    // re-read from the file after each change, so a search that kept a stale copy fails.
    const auto mutate = [&](int step) {
        switch (step % 6) {
        case 0:
            visit();
            visit();
            break;
        case 1: {
            // The title arriving late for the newest page.
            const QString url = reference.last().toMap()["url"].toString();
            b.recordVisit(url, "Late " + word() + " " + word());
            break;
        }
        case 2: {
            QVariantList items;
            for (int i = 0; i < 25; ++i)
                items.append(QVariantMap{{"url", QString("https://import%1.example/%2").arg(i).arg(lowerAscii(word()))},
                                         {"title", word()},
                                         {"time", qint64(1500000000 + rng.bounded(40000000u))}});
            b.addImportedHistory(items);
            break;
        }
        case 3:
            b.clearHistory();
            visit();
            break;
        case 4:
            b.undoClearHistory();
            break;
        default:
            for (int i = 0; i < 30; ++i)
                visit();
            break;
        }
        b.flushHistory();
        reference = historyFromFile(dataDir);
    };

    int mutations = 0;
    while (compared < 2000) {
        for (int i = 0; i < 6; ++i) {
            const QString base = pool.at(int(rng.bounded(quint32(pool.size()))));
            compare(base, limits.at(i));
            compare(base.toUpper(), 8);
            compare(base.toLower(), 200);
            compare(swapCase(base), 8);
            compare(slice(base), limits.at(i + 2));
            compare("  " + slice(base) + " \t", 8);
            compare(slice(base) + QChar(0) + slice(base), 8);
        }
        typeChain(slice(pool.at(int(rng.bounded(quint32(pool.size()))))).left(10), 8);
        typeChain(slice(pool.at(int(rng.bounded(quint32(pool.size()))))).left(10), 200);
        compare(QString(), 8);
        compare("   ", 200);
        compare("no such text anywhere ☃", 8);
        compare("a", 8);
        compare("https://shared", 8);
        compare("shared", 200);
        mutate(mutations++);
    }
    check(mismatches == 0, QString("suggest and searchHistory return the v0.6.0 rows for %1 queries over %2 history "
                                   "changes, %3 differ").arg(compared).arg(mutations).arg(mismatches));
    check(compared >= 2000, QString("at least 2,000 queries were compared, got %1").arg(compared));

    b.clearHistory();
    b.flushHistory();
    for (const char *name : {"history.json", "bookmarks.json", ".bookmarks_unseeded"})
        QFile::remove(dataDir + "/" + QString::fromLatin1(name));
}

// suggest() keeps each bookmark's folded text between calls. Adding, removing and restoring a
// bookmark must show in the very next suggestion, with the same needle searched just before.
void bookmarkSuggestFreshnessChecks(const QString &dataDir) {
    Backend b;
    b.clearHistory();
    b.recordVisit("https://zebra-history.example/", "Zebra history");
    b.flushHistory();
    QVariantList marks;
    for (int i = 0; i < 5; ++i)
        marks.append(QVariantMap{{"url", QString("https://mark%1.example/").arg(i)}, {"title", QString("Mark %1").arg(i)}});
    b.addImportedBookmarks("F01", marks);

    int differ = 0;
    const auto same = [&](const QString &q, const char *step) {
        const QVariantList got = b.suggest(q, 8);
        if (got == referenceSuggest(b.bookmarks(), historyFromFile(dataDir), q, 8))
            return got;
        ++differ;
        std::fprintf(stderr, "FAIL suggest after %s differs for \"%s\"\n", step, qPrintable(q));
        return got;
    };
    const auto hasUrl = [](const QVariantList &rows, const QString &url) {
        for (const QVariant &row : rows)
            if (row.toMap()["url"].toString() == url)
                return true;
        return false;
    };

    same("zebra", "the first search");
    b.toggleBookmark("Zebra mark", "https://zebra-mark.example/");
    check(hasUrl(same("zebra", "adding a bookmark"), "https://zebra-mark.example/"),
          "suggest shows a bookmark added after the same search");
    b.removeBookmark("https://zebra-mark.example/");
    check(!hasUrl(same("zebra", "removing it"), "https://zebra-mark.example/"),
          "suggest drops a removed bookmark at once");
    b.undoRemoveBookmark();
    check(hasUrl(same("ZEBRA", "restoring it"), "https://zebra-mark.example/"),
          "suggest shows a restored bookmark at once");
    b.addImportedBookmarks("F01", QVariantList{QVariantMap{{"url", "https://imported.example/"}, {"title", "Zebra import"}}});
    check(hasUrl(same("zebra", "an import"), "https://imported.example/"), "suggest shows an imported bookmark at once");
    b.removeBookmark("https://mark0.example/");
    same("mark", "removing the first bookmark");
    // One removed and one added: the same number of bookmarks, other text.
    same("quagga", "the search before a swap");
    b.removeBookmark("https://mark1.example/");
    b.toggleBookmark("Quagga mark", "https://quagga.example/");
    check(hasUrl(same("quagga", "a swap"), "https://quagga.example/"),
          "suggest shows a bookmark swapped in, with as many bookmarks as before");
    check(differ == 0, QString("suggest matches the reference after every bookmark change, %1 differ").arg(differ));

    // Repeated bookmark-matching suggest() calls must not detach m_bookmarks (which would
    // invalidate m_bookmarksFoldedFor and rebuild the folded cache on every keystroke).
    {
        const QVariantList firstSnap = b.bookmarks();
        check(!b.suggest("quagga", 8).isEmpty(), "bookmark suggest hit (first)");
        check(b.bookmarks().constData() == firstSnap.constData(),
              "first bookmark-matching suggest() does not detach m_bookmarks");
        const QVariantList secondSnap = b.bookmarks();
        check(!b.suggest("quagga", 8).isEmpty(), "bookmark suggest hit (second)");
        check(b.bookmarks().constData() == secondSnap.constData(),
              "repeated bookmark-matching suggest() does not detach m_bookmarks");
        b.suggest(QString(QChar(0xD800)), 8);
        check(b.bookmarks().constData() == firstSnap.constData(),
              "non-folded suggest() does not detach m_bookmarks");
        b.removeBookmark("https://never-bookmarked.example/");
        check(b.bookmarks().constData() == firstSnap.constData(),
              "removeBookmark() miss does not detach m_bookmarks");
    }

    b.clearHistory();
    b.flushHistory();
    for (const char *name : {"history.json", "bookmarks.json", ".bookmarks_unseeded"})
        QFile::remove(dataDir + "/" + QString::fromLatin1(name));
}

// --- History writes off the GUI thread (F12) -------------------------------------------------

// What the writer thread reports through Backend's test hooks.
struct WriteLog {
    QMutex mutex;
    QList<quint64> versions;
    QList<int> entries;
    int starts = 0;
    int failures = 0;
    std::atomic<bool> slowFirst{false};
    QSemaphore gate;
    std::atomic<bool> holdFirst{false};

    Backend::HistoryWriteHooks hooks() {
        Backend::HistoryWriteHooks h;
        h.before = [this](quint64) {
            {
                QMutexLocker lock(&mutex);
                ++starts;
            }
            if (slowFirst.exchange(false))
                QThread::msleep(120);
            if (holdFirst.exchange(false))
                gate.acquire();
        };
        h.after = [this](quint64 version, int count, bool ok) {
            QMutexLocker lock(&mutex);
            versions << version;
            entries << count;
            failures += ok ? 0 : 1;
        };
        return h;
    }
};

void historyWriteChecks(const QString &dataDir) {
    const auto reset = [&]() {
        Backend::setHistoryWriteHooks({});
        QThreadPool::globalInstance()->waitForDone();
        QFile::remove(dataDir + "/history.json");
    };
    reset();

    // C04: a burst of visits with a write started after each one, the first write slow. The
    // slow write must finish before the next starts, or the 1-entry file would land last.
    {
        WriteLog log;
        log.slowFirst = true;
        Backend::setHistoryWriteHooks(log.hooks());
        {
            Backend b;
            for (int i = 0; i < 50; ++i) {
                b.recordVisit(QString("https://burst.example/%1").arg(i), QString("Burst %1").arg(i));
                b.saveHistoryAsync();
                if (i % 9 == 0)
                    QThread::msleep(15);
                QCoreApplication::processEvents();
            }
            b.flushHistory();
            const QVariantList onDisk = historyFromFile(dataDir);
            bool inOrder = onDisk.size() == 50;
            for (int i = 0; inOrder && i < 50; ++i)
                inOrder = onDisk[i].toMap()["url"].toString() == QString("https://burst.example/%1").arg(i);
            check(inOrder, QString("50 visits in a burst: the file holds all 50, in order (%1 entries)").arg(onDisk.size()));
        }
        // A write that was not ordered would land after this and shorten the file.
        QThread::msleep(250);
        QThreadPool::globalInstance()->waitForDone();
        QMutexLocker lock(&log.mutex);
        bool growing = !log.entries.isEmpty();
        for (int i = 1; i < log.entries.size(); ++i)
            growing = growing && log.entries[i] >= log.entries[i - 1] && log.versions[i] > log.versions[i - 1];
        check(growing, "every write of the burst held at least as many visits as the one before it, in start order");
        check(log.entries.size() >= 2 && log.entries.size() < 50,
              QString("the burst took %1 writes, fewer than one per visit").arg(log.entries.size()));
        check(!log.entries.isEmpty() && log.entries.last() == 50, "the last write held all 50 visits");
        check(log.failures == 0, "no write of the burst failed");
        check(historyFromFile(dataDir).size() == 50, "the file still holds 50 visits after every write has landed");
    }
    reset();

    // C05: a write is held in flight, more visits arrive, then the Backend is destroyed.
    {
        WriteLog log;
        Backend *b = new Backend;
        log.holdFirst = true;
        Backend::setHistoryWriteHooks(log.hooks());
        for (int i = 0; i < 3; ++i)
            b->recordVisit(QString("https://held.example/%1").arg(i), "Held");
        b->saveHistoryAsync();
        QThread::msleep(40);
        for (int i = 3; i < 5; ++i)
            b->recordVisit(QString("https://held.example/%1").arg(i), "Held");
        std::thread release([&log]() {
            QThread::msleep(200);
            log.gate.release();
        });
        QElapsedTimer elapsed;
        elapsed.start();
        delete b;
        const qint64 waited = elapsed.elapsed();
        release.join();
        QThreadPool::globalInstance()->waitForDone();
        check(waited >= 150, QString("the destructor waited for the write in flight (%1 ms)").arg(waited));
        QMutexLocker lock(&log.mutex);
        check(log.entries.size() == 2 && log.entries.last() == 5,
              QString("the held write finished and a final write of 5 visits followed (%1 writes)").arg(log.entries.size()));
        check(historyFromFile(dataDir).size() == 5, "the file holds the final state after the destructor returned");
    }
    reset();

    // A write that fails keeps the history dirty: the next flush writes it.
    {
        WriteLog log;
        Backend::setHistoryWriteHooks(log.hooks());
        Backend b;
        b.recordVisit("https://retry.example/", "Retry");
        // A folder where the file belongs: the temporary file is written, the rename fails.
        QDir().mkpath(dataDir + "/history.json");
        QFile keep(dataDir + "/history.json/keep");
        check(keep.open(QIODevice::WriteOnly), "the folder in the file's place is made");
        keep.close();
        b.saveHistoryAsync();
        b.flushHistory();
        check(log.failures >= 1, "a write that cannot replace the history file reports the failure");
        QDir(dataDir + "/history.json").removeRecursively();
        b.flushHistory();
        check(historyFromFile(dataDir).size() == 1, "a failed write is written by the next flush");
    }
    reset();

    // C08: a private window starts no write at all.
    {
        WriteLog log;
        Backend::setHistoryWriteHooks(log.hooks());
        {
            Backend b(true);
            b.recordVisit("https://private-write.example/", "Private");
            b.saveHistoryAsync();
            b.clearHistory();
            b.undoClearHistory();
            b.addImportedHistory({QVariantMap{{"url", "https://i.example/"}, {"title", "I"}, {"time", 1}}});
            b.flushHistory();
        }
        QThreadPool::globalInstance()->waitForDone();
        check(log.starts == 0, QString("a private window starts no history write, started %1").arg(log.starts));
        check(!QFileInfo::exists(dataDir + "/history.json"), "a private window leaves no history file");
    }
    reset();

}

// --- History Undo goes back more than one clear (F11) -----------------------------------------

void historyUndoChecks(const QString &dataDir) {
    const auto urls = [](const QVariantList &rows) {
        QStringList out;
        for (const QVariant &row : rows)
            out << row.toMap()["url"].toString();
        return out;
    };
    const auto allBytes = [&]() {
        QByteArray bytes;
        for (const QByteArray &content : snapshot(dataDir))
            bytes += content;
        return bytes;
    };
    {
        Backend b;
        b.clearHistory();
        b.flushHistory();
        check(!b.canUndoClearHistory(), "nothing to undo before a clear that removed something");
        b.undoClearHistory();
        check(b.searchHistory("", 10).isEmpty(), "undo with nothing cleared does nothing");

        b.recordVisit("https://first.example/", "First");
        b.recordVisit("https://second.example/", "Second");
        b.clearHistory();
        b.recordVisit("https://page.example/", "Page");
        b.clearHistory();
        b.flushHistory();
        check(b.searchHistory("", 10).isEmpty(), "two clears leave the history empty");
        check(!allBytes().contains("first.example") && !allBytes().contains("page.example"),
              "nothing cleared is on disk after the clears");

        check(b.canUndoClearHistory(), "the offer to undo is there after a clear");
        b.undoClearHistory();
        check(b.canUndoClearHistory(), "and after the first undo, with one clear left");
        QStringList got = urls(b.searchHistory("", 10));
        check(got == QStringList{"https://page.example/"}, "the first undo brings back the page cleared last: " + got.join(" "));
        b.undoClearHistory();
        got = urls(b.searchHistory("", 10));
        check(got == QStringList({"https://page.example/", "https://second.example/", "https://first.example/"}),
              "the second undo brings back the first clear's entries before the page: " + got.join(" "));
        check(!b.canUndoClearHistory(), "no offer once every clear is undone");
        b.undoClearHistory();
        check(urls(b.searchHistory("", 10)) == got, "a third undo does nothing");
        b.flushHistory();
        check(urls(historyFromFile(dataDir)) == QStringList({"https://first.example/", "https://second.example/",
                                                             "https://page.example/"}),
              "the file holds the restored history in order");

        // Clearing an empty history again adds no level; a level is added by each clear that removed something.
        b.clearHistory();
        b.clearHistory();
        b.recordVisit("https://later.example/", "Later");
        b.clearHistory();
        b.undoClearHistory();
        b.undoClearHistory();
        check(b.searchHistory("", 10).size() == 4,
              QString("clear, clear, visit, clear, undo, undo restores all four, got %1").arg(b.searchHistory("", 10).size()));
        b.undoClearHistory();
        check(b.searchHistory("", 10).size() == 4, "no level was added by the clear of an empty history");
        b.clearHistory();
        b.flushHistory();
    }
    QFile::remove(dataDir + "/history.json");

    {
        Backend b(true);
        b.recordVisit("https://private-undo.example/", "Private");
        b.clearHistory();
        b.undoClearHistory();
        check(b.searchHistory("", 10).isEmpty() && !b.canUndoClearHistory(), "a private window has nothing to undo");
    }
    QFile::remove(dataDir + "/history.json");
}

// --- Importer (CSV parsing + active SQLite WAL read) ---------------------------------

void importerChecks(const QString &dataDir) {
    // CSV parser edge cases: quotes, escaped quotes, commas inside quotes, CRLF, embedded newline.
    const QString csvText =
        "url,username,password\r\n"
        "https://a.example/login,alice,\"p,a\"\"ss\"\r\n"
        "\r\n"
        "\"http://[::1]:8080/\",\"bob\",\"line1\nline2\"\n";
    const QList<QStringList> parsed = Importer::parseCsv(csvText);
    check(parsed.size() == 3, QString("parseCsv parsed header + 2 rows, got %1").arg(parsed.size()));
    if (parsed.size() == 3) {
        checkEq(parsed[1][0], "https://a.example/login", "CSV row 1 url");
        checkEq(parsed[1][2], "p,a\"ss", "CSV quoted comma and escaped quote");
        checkEq(parsed[2][0], "http://[::1]:8080/", "CSV row 2 IPv6 url");
        checkEq(parsed[2][2], "line1\nline2", "CSV embedded newline inside quoted field");
    }

    // End-to-end CSV import into a direct-key Vault (UTF-8 BOM + dedup).
    const QString csvPath = dataDir + "/import-check.csv";
    const QString vaultPath = dataDir + "/import-check.vault";
    QFile::remove(csvPath);
    QFile::remove(vaultPath);
    {
        QFile f(csvPath);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write CSV fixture");
        f.write("\xEF\xBB\xBF"
                "url,username,password\r\n"
                "https://alpha.example/signin,alice,\"p,1\"\"x\"\r\n"
                "http://[::1]:8080/login,bob,loopbackPw\r\n");
    }
    {
        Backend backend(true);
        auto vault = Vault::openWithKey(vaultPath, QByteArray(32, '\x77'), false);
        Importer importer(&backend, vault.get());
        QVariantMap res;
        QEventLoop loop;
        QObject::connect(&importer, &Importer::importFinished, &loop, [&](const QVariantMap &r) {
            res = r;
            loop.quit();
        });
        importer.importPasswordsCsv(csvPath);
        loop.exec();
        check(res.value("ok").toBool(), "CSV import succeeded: " + res.value("message").toString());
        check(vault->list("").size() == 2, QString("CSV import added 2 logins, got %1").arg(vault->list("").size()));
        check(vault->accountsFor("http://[::1]:8080/").size() == 1, "CSV imported IPv6 login normalized cleanly");
    }
    QFile::remove(csvPath);
    QFile::remove(vaultPath);

    // Active SQLite WAL read: uncheckpointed write while writer connection holds DB open.
    QTemporaryDir walDir;
    check(walDir.isValid(), "create temp dir for WAL importer fixture");
    const QString walDb = walDir.filePath("places.sqlite");
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "nds-checks-wal-writer");
        db.setDatabaseName(walDb);
        check(db.open(), "open WAL writer fixture");
        QSqlQuery q(db);
        check(q.exec("PRAGMA journal_mode=WAL"), "enable WAL mode");
        check(q.exec("PRAGMA wal_autocheckpoint=0"), "disable autocheckpoint so write stays in -wal");
        check(q.exec("CREATE TABLE items(url TEXT, title TEXT)"), "create items table");
        check(q.exec("INSERT INTO items VALUES('https://one.example/','One')"), "insert row 1");
        check(q.exec("PRAGMA wal_checkpoint(TRUNCATE)"), "checkpoint row 1 to main db");
        check(q.exec("INSERT INTO items VALUES('https://two.example/','Two')"), "insert row 2 into live -wal");
        check(QFileInfo(walDb + "-wal").size() > 0, "live -wal file has uncheckpointed data");

        bool failed = false;
        const auto rows = Importer::readSqliteRows(walDb, "SELECT url, title FROM items ORDER BY url", 2, &failed);
        check(!failed, "readSqliteRows succeeded on active WAL database");
        check(rows.size() == 2, QString("readSqliteRows saw both main and -wal rows, got %1").arg(rows.size()));
        if (rows.size() == 2)
            checkEq(rows[1][0].toString(), "https://two.example/", "uncheckpointed WAL row recovered");
        db.close();
    }
    QSqlDatabase::removeDatabase("nds-checks-wal-writer");

    bool missingFailed = false;
    check(Importer::readSqliteRows(walDir.filePath("nope.sqlite"), "SELECT 1", 1, &missingFailed).isEmpty()
              && !missingFailed,
          "missing sqlite file returns empty without setting failed");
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
        need(t.red(), panel, 4.5, "red");
        need(t.green(), panel, 4.5, "green");
    }
    need(t.inputBorder(), surface, 3.0, "inputBorder");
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


// --- Opt-in list updates ---------------------------------------------------------------
// A local https server with a certificate made here, so every case runs against a real TLS
// handshake: one GET, no cookie, the size cap, a 500, a cut-off body, http refused, a 304.

struct ListRequest {
    QByteArray path;
    QMap<QByteArray, QByteArray> headers;  // lower-case names
};

QPair<QByteArray, QByteArray> makeTestCertificate() {
    EVP_PKEY *key = EVP_RSA_gen(2048);
    X509 *cert = X509_new();
    ASN1_INTEGER_set(X509_get_serialNumber(cert), 1);
    X509_gmtime_adj(X509_getm_notBefore(cert), -60);
    X509_gmtime_adj(X509_getm_notAfter(cert), 24 * 3600);
    X509_set_pubkey(cert, key);
    X509_NAME *name = X509_NAME_new();
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>("127.0.0.1"), -1, -1, 0);
    X509_set_subject_name(cert, name);
    X509_set_issuer_name(cert, name);
    X509_NAME_free(name);
    X509V3_CTX ctx;
    X509V3_set_ctx_nodb(&ctx);
    X509V3_set_ctx(&ctx, cert, cert, nullptr, nullptr, 0);
    X509_EXTENSION *san = X509V3_EXT_conf_nid(nullptr, &ctx, NID_subject_alt_name, "IP:127.0.0.1");
    X509_add_ext(cert, san, -1);
    X509_EXTENSION_free(san);
    X509_sign(cert, key, EVP_sha256());
    const auto toBytes = [](auto write) {
        BIO *bio = BIO_new(BIO_s_mem());
        write(bio);
        char *data = nullptr;
        const long size = BIO_get_mem_data(bio, &data);
        const QByteArray bytes(data, static_cast<qsizetype>(size));
        BIO_free(bio);
        return bytes;
    };
    const QByteArray certPem = toBytes([&](BIO *bio) { PEM_write_bio_X509(bio, cert); });
    const QByteArray keyPem = toBytes([&](BIO *bio) { PEM_write_bio_PrivateKey(bio, key, nullptr, nullptr, 0, nullptr, nullptr); });
    X509_free(cert);
    EVP_PKEY_free(key);
    return {certPem, keyPem};
}

class TlsServer : public QObject {
public:
    using Handler = std::function<void(QSslSocket *, const ListRequest &)>;

    TlsServer() {
        const auto [certPem, keyPem] = makeTestCertificate();
        m_certPem = certPem;
        QSslConfiguration config = QSslConfiguration::defaultConfiguration();
        config.setLocalCertificate(QSslCertificate(certPem));
        config.setPrivateKey(QSslKey(keyPem, QSsl::Rsa));
        m_server.setSslConfiguration(config);
        QObject::connect(&m_server, &QSslServer::pendingConnectionAvailable, this, [this] {
            while (auto *socket = qobject_cast<QSslSocket *>(m_server.nextPendingConnection()))
                accept(socket);
        });
        m_ok = m_server.listen(QHostAddress::LocalHost, 0);
    }

    bool ok() const { return m_ok; }
    QString url(const QString &path, const QString &scheme = QStringLiteral("https")) const {
        return scheme + "://127.0.0.1:" + QString::number(m_server.serverPort()) + path;
    }
    // What a client has to trust to reach this server: its own certificate, nothing else.
    QSslConfiguration clientConfig() const {
        QSslConfiguration config = QSslConfiguration::defaultConfiguration();
        config.setCaCertificates(QSslCertificate::fromData(m_certPem));
        return config;
    }
    int countFor(const QByteArray &path) const {
        int n = 0;
        for (const ListRequest &r : requests)
            n += r.path == path;
        return n;
    }

    static void respond(QSslSocket *socket, int status, const QByteArray &extra, const QByteArray &body) {
        socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\n" + extra + "Content-Length: "
                      + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    }
    // Sends rule lines until `total` bytes have gone or the client hangs up; no Content-Length.
    static void stream(QSslSocket *socket, qint64 total) {
        socket->write("HTTP/1.1 200 X\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\n");
        auto *timer = new QTimer(socket);
        auto sent = std::make_shared<qint64>(0);
        QObject::connect(timer, &QTimer::timeout, socket, [socket, timer, sent, total] {
            if (socket->state() != QAbstractSocket::ConnectedState) {
                timer->stop();
                return;
            }
            if (socket->bytesToWrite() > (4 << 20))
                return;
            static const QByteArray line = "||tracker-with-a-long-name.example^\n";
            const QByteArray chunk = line.repeated(32768);  // about 1.1 MB
            socket->write(chunk);
            *sent += chunk.size();
            if (*sent >= total) {
                timer->stop();
                socket->disconnectFromHost();
            }
        });
        timer->start(0);
    }

    QList<ListRequest> requests;
    Handler handler;

private:
    void accept(QSslSocket *socket) {
        auto buffer = std::make_shared<QByteArray>();
        QObject::connect(socket, &QSslSocket::readyRead, socket, [this, socket, buffer] {
            *buffer += socket->readAll();
            const qsizetype end = buffer->indexOf("\r\n\r\n");
            if (end < 0)
                return;
            ListRequest request;
            const QList<QByteArray> lines = buffer->left(end).split('\n');
            request.path = lines.value(0).split(' ').value(1);
            for (const QByteArray &line : lines.mid(1)) {
                const qsizetype colon = line.indexOf(':');
                if (colon > 0)
                    request.headers.insert(line.left(colon).toLower(), line.mid(colon + 1).trimmed());
            }
            buffer->clear();
            requests.append(request);
            if (handler)
                handler(socket, request);
        });
        QObject::connect(socket, &QSslSocket::disconnected, socket, &QObject::deleteLater);
    }

    QSslServer m_server;
    QByteArray m_certPem;
    bool m_ok = false;
};

bool waitFor(const std::function<bool()> &done, int ms = 20000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
    return done();
}

void settle(ListUpdater &updater) {
    waitFor([&] { return !updater.busy(); });
}

QVariantMap listRow(const ListUpdater &updater, const QString &id) {
    for (const QVariant &row : updater.lists())
        if (row.toMap().value("id").toString() == id)
            return row.toMap();
    return {};
}

QByteArray fileBytes(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
}

void notAFilterListChecks() {
    const auto refused = [](const QByteArray &body) { return !ListUpdater::notAFilterList(body).isEmpty(); };
    check(!refused("[Adblock Plus 2.0]\n! Title: X\n||ads.example^\n"), "a list with a header is accepted");
    check(!refused("! Title: X\n||ads.example^$third-party\n@@||a.example^\n"), "a list with network rules is accepted");
    check(!refused("0.0.0.0 ads.example\n127.0.0.1 t.example\n"), "a hosts file is accepted");
    check(!refused("ads.example\ntracker.example\n"), "a plain domain list is accepted");
    check(!refused("example.com##.banner\n"), "a cosmetic rule alone is accepted");
    check(!refused("\xEF\xBB\xBF[Adblock Plus 2.0]\n||a.example^\n"), "a byte order mark is accepted");
    check(refused(""), "an empty answer is refused");
    check(refused(QByteArray("\x7f" "ELF\0\1\1", 7)), "binary data is refused");
    check(refused("<!DOCTYPE html><html><body>Not found</body></html>"), "an HTML error page is refused");
    check(refused("  \n<html><head></head></html>"), "HTML after blank space is refused");
    check(refused("{\"error\":\"rate limited\"}"), "a JSON answer is refused");
    check(refused("Not Found"), "a plain error sentence is refused");
    check(refused("! only comments\n! nothing else\n"), "a list with no rule at all is refused");
    // A real list can open with a rule that has no dot: EasyList's first rules are URL parts.
    check(!refused("[Adblock Plus 2.0]\n! Title: X\n&ad_channel=\n||ads.example^\n"), "a list opening with &ad_channel= is accepted");
    check(!refused("-ad-manager/$~stylesheet\n"), "a list opening with a path part and options is accepted");
    check(!refused("! Title: X\nsomething odd\nads.example\n"), "one odd line before the rules does not refuse a list");
    check(refused("Forbidden"), "a one-word error is refused");
    check(refused("Error 503\nService unavailable\nTry again later\n"), "a few lines of error text are refused");
    check(ListUpdater::refusedAddress(QUrl("https://example.org/list.txt")).isEmpty(), "an https address is fine");
    check(!ListUpdater::refusedAddress(QUrl("http://example.org/list.txt")).isEmpty(), "an http address is refused");
    check(!ListUpdater::refusedAddress(QUrl("ftp://example.org/list.txt")).isEmpty(), "an ftp address is refused");
    check(!ListUpdater::refusedAddress(QUrl("https://user:pw@example.org/list.txt")).isEmpty(),
          "an address with a password is refused");
    check(!ListUpdater::refusedAddress(QUrl("/list.txt")).isEmpty(), "a relative address is refused");
}

void listUpdaterChecks(const QString &dataDir) {
    notAFilterListChecks();
    check(Preferences::cleanFilterLists({"easylist", "easylist", "Bad Id", "", "../x", "a-b"}) == QStringList({"easylist", "a-b"}),
          "stored list ids are cleaned: repeats and anything but short lower-case words dropped");

    TlsServer server;
    check(server.ok(), "the test list server listens");
    if (!server.ok())
        return;
    const QByteArray listA = "[Adblock Plus 2.0]\n! Title: A\n||a-tracker.example^\n";
    const QByteArray listB = "[Adblock Plus 2.0]\n! Title: B\n||b-tracker.example^\n";
    QByteArray current = listA;
    bool useTags = true;
    server.handler = [&](QSslSocket *socket, const ListRequest &r) {
        const QByteArray tag = "W/\"v1\"";
        if (r.path == "/a.txt") {
            if (useTags && r.headers.value("if-none-match") == tag) {
                TlsServer::respond(socket, 304, "ETag: " + tag + "\r\n", {});
                return;
            }
            TlsServer::respond(socket, 200, "Content-Type: text/plain\r\nETag: " + tag
                               + "\r\nLast-Modified: Mon, 07 Dec 2026 22:00:20 GMT\r\nSet-Cookie: sid=1\r\n", current);
        } else if (r.path == "/b.txt") {
            TlsServer::respond(socket, 200, "Content-Type: text/plain\r\n", listB);
        } else if (r.path == "/c.txt") {
            TlsServer::respond(socket, 200, "Content-Type: text/plain\r\n", listA + listB);
        } else if (r.path == "/err500") {
            TlsServer::respond(socket, 500, "Content-Type: text/plain\r\n", "||error-page.example^\n");
        } else if (r.path == "/err404") {
            TlsServer::respond(socket, 404, "Content-Type: text/html\r\n", "<html>no</html>");
        } else if (r.path == "/html") {
            TlsServer::respond(socket, 200, "Content-Type: text/html\r\n", "<!DOCTYPE html><html>sign in</html>");
        } else if (r.path == "/binary") {
            TlsServer::respond(socket, 200, "Content-Type: application/octet-stream\r\n", QByteArray("\0\1\2\3||x.example^\n", 18));
        } else if (r.path == "/big") {
            TlsServer::respond(socket, 200, "Content-Type: text/plain\r\n", QByteArray("||big-rule.example^\n").repeated(1000));
        } else if (r.path == "/stream") {
            TlsServer::stream(socket, 1 << 20);
        } else if (r.path == "/short") {
            socket->write("HTTP/1.1 200 X\r\nContent-Length: 3000\r\nConnection: close\r\n\r\n||cut-off.example^\n");
            socket->disconnectFromHost();
        } else if (r.path == "/chunked-cut") {
            socket->write("HTTP/1.1 200 X\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n20\r\n||cut-off.example^\n12345678901\r\n");
            socket->disconnectFromHost();
        } else if (r.path == "/to-http") {
            TlsServer::respond(socket, 302, "Location: " + server.url("/b.txt", "http").toUtf8() + "\r\n", {});
        } else if (r.path == "/to-https") {
            TlsServer::respond(socket, 301, "Location: /b.txt\r\n", {});
        } else if (r.path == "/loop") {
            TlsServer::respond(socket, 302, "Location: /loop\r\n", {});
        } else if (r.path == "/hang") {
            // never answers
        } else {
            TlsServer::respond(socket, 404, {}, {});
        }
    };

    const QString root = dataDir + "/list-updates";
    QDir(root).removeRecursively();
    const QString folder = root + "/blocklists";
    const QString statePath = root + "/list-updates.json";
    const auto make = [&](const QString &dir, Preferences *prefs, bool priv) {
        QList<ListUpdater::Catalog> catalog = {{"a", "List A", server.url("/a.txt")}, {"b", "List B", server.url("/b.txt")}};
        auto *updater = new ListUpdater(dir, statePath, prefs, priv, catalog);
        updater->setTlsConfiguration(server.clientConfig());
        return updater;
    };
    const auto writeSources = [&](const QString &text) {
        QDir().mkpath(folder);
        QFile f(folder + "/sources.txt");
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write sources.txt");
        f.write(text.toUtf8());
    };

    Preferences prefs(root + "/settings.json");
    std::unique_ptr<ListUpdater> updater(make(folder, &prefs, false));
    check(updater->available(), "a normal window can update lists");

    // Opt-in: a fresh profile makes no request and creates nothing.
    QCoreApplication::processEvents();
    waitFor([] { return false; }, 300);
    check(server.requests.isEmpty(), "a fresh profile makes no request");
    check(!QFileInfo::exists(folder) && !QFileInfo::exists(statePath), "a fresh profile creates no folder and no state file");
    check(updater->lists().size() == 2 && listRow(*updater, "a").value("state") == "never"
              && !listRow(*updater, "a").value("checked").toBool(),
          "named lists start unchecked and never fetched");
    check(!updater->busy(), "an idle updater is not busy");

    // Ticking fetches once, with nothing identifying.
    updater->setChecked("a", true);
    check(updater->busy() && listRow(*updater, "a").value("state") == "fetching", "ticking shows the fetch as running");
    settle(*updater);
    check(server.requests.size() == 1 && server.countFor("/a.txt") == 1, "ticking a list makes one GET");
    if (!server.requests.isEmpty()) {
        const auto &h = server.requests.first().headers;
        check(!h.contains("cookie") && !h.contains("referer") && !h.contains("authorization"), "no cookie, referer or login in the request");
        check(h.value("user-agent") == "filter-list-updater", "the user agent is generic: " + QString::fromLatin1(h.value("user-agent")));
        const QSet<QByteArray> allowed = {"host", "user-agent", "accept", "accept-language", "accept-encoding", "connection",
                                          "if-none-match", "if-modified-since", "cache-control", "pragma", "content-length"};
        QStringList extra;
        for (auto it = h.begin(); it != h.end(); ++it)
            if (!allowed.contains(it.key()))
                extra << QString::fromLatin1(it.key());
        check(extra.isEmpty(), "no header outside the generic set: " + extra.join(","));
    }
    check(fileBytes(folder + "/list-a.txt") == listA, "the list is saved in the filter list folder");
    check((QFileInfo(folder + "/list-a.txt").permissions() & (QFile::ReadGroup | QFile::ReadOther)) == 0, "the saved list is private");
    check(listRow(*updater, "a").value("state") == "updated" && listRow(*updater, "a").value("checked").toBool()
              && listRow(*updater, "a").value("status").toString().startsWith("Updated "),
          "the row says updated and when: " + listRow(*updater, "a").value("status").toString());
    check(prefs.filterLists() == QStringList({"a"}), "the ticked list is kept in the preferences");
    check(QFileInfo::exists(statePath), "the validators are kept outside the filter list folder");
    check(QDir(folder).entryList(QDir::Files) == QStringList({"list-a.txt"}),
          "nothing but the list is in the filter list folder: " + QDir(folder).entryList(QDir::Files).join(","));

    // The next fetch is conditional and carries no cookie the first answer tried to set.
    const QByteArray hashBefore = fileBytes(folder + "/list-a.txt");
    const QDateTime mtimeBefore = QFileInfo(folder + "/list-a.txt").lastModified();
    updater->updateNow();
    settle(*updater);
    check(server.countFor("/a.txt") == 2 && server.requests.last().headers.value("if-none-match") == "W/\"v1\"",
          "an update asks with the stored validator, a weak ETag sent as it came");
    check(server.requests.last().headers.value("if-modified-since") == "Mon, 07 Dec 2026 22:00:20 GMT", "and with If-Modified-Since");
    check(!server.requests.last().headers.contains("cookie"), "a cookie the server set is never sent back");
    check(listRow(*updater, "a").value("state") == "unchanged" && listRow(*updater, "a").value("status").toString().startsWith("Up to date"),
          "a 304 reads as unchanged: " + listRow(*updater, "a").value("status").toString());
    check(fileBytes(folder + "/list-a.txt") == hashBefore && QFileInfo(folder + "/list-a.txt").lastModified() == mtimeBefore,
          "an unchanged list is not rewritten");
    check(server.countFor("/b.txt") == 0, "an unticked list is never fetched, not even by Update now");

    // A new run keeps the validators and the state.
    updater.reset(make(folder, &prefs, false));
    check(listRow(*updater, "a").value("state") == "updated", "after a restart the saved list reads as updated");
    waitFor([] { return false; }, 200);
    check(server.countFor("/a.txt") == 2, "and nothing is fetched at start");
    updater->updateNow();
    settle(*updater);
    check(server.requests.last().headers.value("if-none-match") == "W/\"v1\"" && listRow(*updater, "a").value("state") == "unchanged",
          "validators survive a restart");

    // The list changed on the server: replaced whole.
    current = listA + "||a-new.example^\n";
    updater->updateNow();  // the server still answers 304 for the old tag
    settle(*updater);
    check(fileBytes(folder + "/list-a.txt") == listA, "a 304 keeps the file as it was");

    // A deleted file must not be answered with a 304: no validator without the file.
    QFile::remove(folder + "/list-a.txt");
    updater->updateNow();
    settle(*updater);
    check(!server.requests.last().headers.contains("if-none-match") && fileBytes(folder + "/list-a.txt") == current,
          "with the file gone the fetch is unconditional and the file comes back");
    current = listA;

    // Unticking removes the file and only the file this updater saved.
    {
        QFile mine(folder + "/list-b.txt");
        check(mine.open(QIODevice::WriteOnly), "write user list-b.txt");
        mine.write("||mine.example^\n");
    }
    updater->setChecked("b", true);
    updater->setChecked("b", false);  // before its fetch could be seen
    settle(*updater);
    check(prefs.filterLists() == QStringList({"a"}), "unticked again: the preference is gone");
    check(fileBytes(folder + "/list-b.txt") == "||mine.example^\n",
          "a file the person made by hand under the same name is not removed");
    QFile::remove(folder + "/list-b.txt");
    updater->setChecked("b", true);
    settle(*updater);
    check(fileBytes(folder + "/list-b.txt") == listB, "a second list is saved next to the first");
    updater->setChecked("a", false);
    check(!QFileInfo::exists(folder + "/list-a.txt") && QFileInfo::exists(folder + "/list-b.txt"), "unticking removes that list's file only");
    check(listRow(*updater, "a").value("state") == "never" && prefs.filterLists() == QStringList({"b"}), "and the row and the preference follow");
    prefs.flush();
    check(Preferences(root + "/settings.json").filterLists() == QStringList({"b"}), "the ticked lists survive a restart");

    // Failures keep the old file and say why.
    const QByteArray good = fileBytes(folder + "/list-b.txt");
    QStringList sourceLines;
    const QStringList paths = {"/err500", "/err404", "/html", "/binary", "/short", "/chunked-cut", "/to-http", "/loop", "/hang"};
    for (const QString &p : paths)
        sourceLines << server.url(p);
    sourceLines << server.url("/never-asked", "http") << "https://user:pw@127.0.0.1/x" << "not an address";
    sourceLines << server.url("/to-https") << server.url("/stream") << server.url("/big");
    writeSources("# my lists\n\n" + sourceLines.join("\n") + "\n" + server.url("/err500") + "\n");
    updater->refresh();
    ListUpdater::Limits limits;
    limits.maxBytes = 4096;
    limits.idleMs = 600;
    limits.totalMs = 900;
    limits.maxSources = 40;
    updater->setLimits(limits);
    updater->refresh();
    int sourceRows = 0;
    for (const QVariant &row : updater->lists())
        sourceRows += !row.toMap().value("named").toBool();
    check(sourceRows == int(sourceLines.size()), QString("sources.txt: comments, blanks and a repeated line skipped (%1 rows)").arg(sourceRows));
    const auto sourceStatus = [&](const QString &url) {
        for (const QVariant &row : updater->lists())
            if (row.toMap().value("name").toString() == QUrl(url).host() + QUrl(url).path())
                return row.toMap();
        return QVariantMap();
    };
    waitFor([] { return false; }, 100);
    const int before = server.requests.size();
    updater->updateNow();
    settle(*updater);
    check(server.countFor("/never-asked") == 0, "an http address is never requested");
    const auto why = [&](const QString &path) { return sourceStatus(server.url(path)).value("status").toString(); };
    check(why("/err500").startsWith("Failed: The server answered with error 500."), "a 500 is reported: " + why("/err500"));
    check(why("/err404").contains("error 404"), "a 404 is reported: " + why("/err404"));
    check(why("/html").contains("web page"), "an HTML answer is refused: " + why("/html"));
    check(why("/binary").contains("binary"), "binary data is refused: " + why("/binary"));
    check(why("/short").contains("closed before the whole list"), "a body shorter than promised is refused: " + why("/short"));
    check(why("/chunked-cut").contains("closed before the whole list"), "a chunked body cut off is refused: " + why("/chunked-cut"));
    check(why("/to-http").contains("not encrypted"), "a redirect to http is refused: " + why("/to-http"));
    check(why("/loop").contains("redirected too many"), "a redirect loop stops: " + why("/loop"));
    check(why("/hang").contains("did not finish in time"), "a server that never answers is given up on: " + why("/hang"));
    check(why("/big").contains("larger than 64 MiB"), "an answer over the cap is refused: " + why("/big"));
    check(why("/stream").contains("larger than 64 MiB"), "a stream with no length is cut at the cap: " + why("/stream"));
    check(why("/to-https").startsWith("Updated"), "a redirect to https is followed: " + why("/to-https"));
    int httpRow = 0, userRow = 0, junkRow = 0;
    for (const QVariant &row : updater->lists()) {
        const QVariantMap m = row.toMap();
        const QString status = m.value("status").toString();
        httpRow += !m.value("named").toBool() && status.contains("starts with http");
        userRow += !m.value("named").toBool() && status.contains("user name or password");
        junkRow += !m.value("named").toBool() && status.contains("not a web address");
    }
    check(httpRow == 1 && userRow == 1 && junkRow == 1, QString("unusable lines say why (%1 %2 %3)").arg(httpRow).arg(userRow).arg(junkRow));
    check(server.requests.size() > before && fileBytes(folder + "/list-b.txt") == good, "the ticked list is untouched by the failures of others");
    // None of the failed sources left a file; only the redirect that worked did.
    const QStringList files = QDir(folder).entryList({"source-*"}, QDir::Files);
    check(files.size() == 1 && fileBytes(folder + "/" + files.first()) == listB,
          "only the successful source left a file: " + files.join(","));
    check(updater->sourcesNote().isEmpty(), "no note while sources.txt is within bounds");

    // A failing fetch keeps what an earlier fetch saved.
    writeSources(server.url("/a.txt") + "\n");
    updater->refresh();
    updater->updateNow();
    settle(*updater);
    const QStringList afterRewrite = QDir(folder).entryList({"source-*"}, QDir::Files);
    check(afterRewrite.size() == 1 && fileBytes(folder + "/" + afterRewrite.first()) == listA,
          "a line that left sources.txt has its saved file removed at the next update: " + afterRewrite.join(","));
    const QString keptFile = folder + "/" + afterRewrite.value(0);
    const QByteArray keptBytes = fileBytes(keptFile);
    writeSources(server.url("/err500") + "\n");  // a different line: the old file goes
    updater->refresh();
    updater->updateNow();
    settle(*updater);
    check(QDir(folder).entryList({"source-*"}, QDir::Files).isEmpty(), "the removed source's file is gone, the failing one wrote nothing");
    // The same address failing later keeps the earlier file.
    writeSources(server.url("/a.txt") + "\n");
    updater->refresh();
    updater->updateNow();
    settle(*updater);
    const QStringList again = QDir(folder).entryList({"source-*"}, QDir::Files);
    check(again.size() == 1, "a source comes back");
    current = "<!DOCTYPE html><html>maintenance</html>";
    useTags = false;  // the server answers 200 with the page instead of 304
    updater->updateNow();
    settle(*updater);
    const QStringList stillThere = QDir(folder).entryList({"source-*"}, QDir::Files);
    check(stillThere == again && fileBytes(folder + "/" + stillThere.value(0)) == keptBytes,
          "an answer that is a web page keeps the old file");
    for (const QVariant &row : updater->lists()) {
        const QVariantMap m = row.toMap();
        if (!m.value("named").toBool())
            check(m.value("status").toString().contains("web page") && m.value("status").toString().contains("is kept."),
                  "and the row says the old list is kept: " + m.value("status").toString());
    }
    current = listA;
    useTags = true;

    // The size cap holds whether or not the server says how long the answer is. Sources are
    // rows of their own, so the named list is checked here with a server that grows.
    limits.maxSources = 3;
    updater->setLimits(limits);
    writeSources(server.url("/a.txt") + "\n" + server.url("/b.txt") + "\n" + server.url("/c.txt") + "\n" + server.url("/err500") + "\n");
    updater->refresh();
    check(updater->sourcesNote().contains("first 3"), "too many lines in sources.txt are said to be cut: " + updater->sourcesNote());

    // A certificate nobody vouches for is not accepted: no way around the check.
    {
        QDir(folder).removeRecursively();
        QDir().mkpath(folder);
        Preferences other(root + "/other-settings.json");
        QList<ListUpdater::Catalog> catalog = {{"a", "List A", server.url("/a.txt")}};
        ListUpdater untrusting(folder, root + "/other-state.json", &other, false, catalog);
        const int seen = server.requests.size();
        untrusting.setChecked("a", true);
        settle(untrusting);
        check(listRow(untrusting, "a").value("state") == "failed" && listRow(untrusting, "a").value("status").toString().contains("certificate")
                  && server.requests.size() == seen && QDir(folder).entryList(QDir::Files).isEmpty(),
              "a self-signed certificate is refused and nothing is saved: " + listRow(untrusting, "a").value("status").toString());
    }

    // A private window neither fetches nor writes, and creates nothing.
    {
        const QString privRoot = root + "/private";
        QDir().mkpath(privRoot + "/blocklists");
        QFile sources(privRoot + "/blocklists/sources.txt");
        check(sources.open(QIODevice::WriteOnly), "write private sources.txt");
        sources.write((server.url("/a.txt") + "\n").toUtf8());
        sources.close();
        QFile ticked(privRoot + "/settings.json");
        check(ticked.open(QIODevice::WriteOnly), "write private settings.json");
        ticked.write(R"({"filterLists":["a"]})");
        ticked.close();
        const auto snap = snapshot(privRoot);
        const int seen = server.requests.size();
        Preferences privPrefs(privRoot + "/settings.json", nullptr, true);
        ListUpdater priv(privRoot + "/blocklists", privRoot + "/list-updates.json", &privPrefs, true,
                         {{"a", "List A", server.url("/a.txt")}});
        priv.setTlsConfiguration(server.clientConfig());
        check(!priv.available(), "a private window's updater is not available");
        priv.setChecked("a", true);
        priv.updateNow();
        priv.refresh();
        waitFor([&] { return priv.busy(); }, 300);
        check(!priv.busy() && server.requests.size() == seen, "a private window makes no request");
        check(privPrefs.filterLists() == QStringList({"a"}), "and changes no tick");
        privPrefs.flush();
        check(snapshot(privRoot) == snap, "and changes no file");
        ListUpdater empty(privRoot + "/not-made/blocklists", privRoot + "/not-made/list-updates.json", &privPrefs, true);
        empty.updateNow();
        check(!QFileInfo::exists(privRoot + "/not-made"), "and creates no folder");
    }
    // A sources.txt line with the address of a ticked list is fetched once, under the list, and its
    // row says so instead of waiting for a download that never comes.
    {
        const QString twinRoot = dataDir + "/list-twins";
        QDir(twinRoot).removeRecursively();
        QDir().mkpath(twinRoot + "/blocklists");
        QFile sources(twinRoot + "/blocklists/sources.txt");
        check(sources.open(QIODevice::WriteOnly), "write twin sources.txt");
        sources.write((server.url("/a.txt") + "\n").toUtf8());
        sources.close();
        Preferences twinPrefs(twinRoot + "/settings.json");
        ListUpdater twins(twinRoot + "/blocklists", twinRoot + "/list-updates.json", &twinPrefs, false,
                          {{"a", "List A", server.url("/a.txt")}});
        twins.setTlsConfiguration(server.clientConfig());
        const int before = server.countFor("/a.txt");
        twins.setChecked("a", true);
        settle(twins);
        twins.updateNow();
        settle(twins);
        QVariantMap source;
        for (const QVariant &row : twins.lists())
            if (!row.toMap().value("named").toBool())
                source = row.toMap();
        check(server.countFor("/a.txt") - before == 2, QString("the shared address is fetched once per update: %1 GETs").arg(server.countFor("/a.txt") - before));
        check(source.value("state") != "fetching" && !source.value("status").toString().startsWith("Not downloaded")
                  && source.value("status").toString().contains("List A"),
              "the twin's row names the list that fetches its address: " + source.value("status").toString());
        check(!twins.busy(), "and nothing waits");
        const auto rowOf = [&twins](bool named) {
            for (const QVariant &row : twins.lists())
                if (row.toMap().value("named").toBool() == named)
                    return row.toMap();
            return QVariantMap();
        };
        twins.refresh();  // the Settings page does this each time it opens
        check(rowOf(false).value("status").toString().contains("List A"),
              "the twin's row still names List A after a refresh: " + rowOf(false).value("status").toString());
        const int beforeOff = server.countFor("/a.txt");
        twins.setChecked("a", false);
        settle(twins);
        check(server.countFor("/a.txt") - beforeOff == 1,
              QString("when List A is turned off, the twin fetches the address itself: %1 GETs").arg(server.countFor("/a.txt") - beforeOff));
        check(!rowOf(false).value("status").toString().contains("List A") && !rowOf(false).value("status").toString().startsWith("Not downloaded"),
              "and its row no longer points at List A: " + rowOf(false).value("status").toString());
        check(rowOf(true).value("status").toString() == "Not downloaded",
              "the row turned off says Not downloaded: " + rowOf(true).value("status").toString());
    }
    {
        // Two named lists at one address: the one turned off stops pointing at the other.
        const QString pairRoot = dataDir + "/list-twins-named";
        QDir(pairRoot).removeRecursively();
        QDir().mkpath(pairRoot + "/blocklists");
        Preferences pairPrefs(pairRoot + "/settings.json");
        ListUpdater pair(pairRoot + "/blocklists", pairRoot + "/list-updates.json", &pairPrefs, false,
                         {{"a", "List A", server.url("/a.txt")}, {"b", "List B", server.url("/a.txt")}});
        pair.setTlsConfiguration(server.clientConfig());
        const int before = server.countFor("/a.txt");
        pair.setChecked("a", true);
        settle(pair);
        pair.setChecked("b", true);
        settle(pair);
        const auto statusOf = [&pair](const QString &id) {
            for (const QVariant &row : pair.lists())
                if (row.toMap().value("id").toString() == id)
                    return row.toMap().value("status").toString();
            return QString();
        };
        check(server.countFor("/a.txt") - before == 1,
              QString("a second list at a fetched address is not fetched again: %1 GETs").arg(server.countFor("/a.txt") - before));
        check(statusOf("b").contains("List A"), "List B names List A: " + statusOf("b"));
        pair.setChecked("b", false);
        settle(pair);
        check(statusOf("b") == "Not downloaded", "List B turned off says Not downloaded: " + statusOf("b"));
    }
    // Enabling a built-in list while a matching sources.txt row is queued or in-flight removes
    // the twin from the queue / aborts the in-flight fetch, and hides any stale Failed status.
    {
        const auto savedHandler = server.handler;
        const QString raceRoot = dataDir + "/list-twin-race";
        QDir(raceRoot).removeRecursively();
        const QString raceFolder = raceRoot + "/blocklists";
        QDir().mkpath(raceFolder);

        // 1. Queued twin is removed from m_queue so /a.txt is fetched only once.
        {
            QFile s(raceFolder + "/sources.txt");
            check(s.open(QIODevice::WriteOnly | QIODevice::Truncate), "write queued twin sources.txt");
            s.write((server.url("/slow-gate") + "\n" + server.url("/a.txt") + "\n").toUtf8());
            s.close();
            QPointer<QSslSocket> heldSlow;
            server.handler = [&](QSslSocket *socket, const ListRequest &r) {
                if (r.path == "/slow-gate") {
                    heldSlow = socket;
                } else if (r.path == "/a.txt") {
                    TlsServer::respond(socket, 200, "Content-Type: text/plain\r\n", listA);
                } else {
                    TlsServer::respond(socket, 404, {}, {});
                }
            };
            Preferences racePrefs(raceRoot + "/settings-queued.json");
            ListUpdater race(raceFolder, raceRoot + "/state-queued.json", &racePrefs, false,
                             {{"a", "List A", server.url("/a.txt")}});
            race.setTlsConfiguration(server.clientConfig());
            const int beforeA = server.countFor("/a.txt");
            race.updateNow();
            check(waitFor([&] { return heldSlow != nullptr; }, 3000), "queued twin: slow-gate is in flight");
            race.setChecked("a", true);
            if (heldSlow)
                TlsServer::respond(heldSlow, 200, "Content-Type: text/plain\r\n", listB);
            settle(race);
            check(server.countFor("/a.txt") - beforeA == 1,
                  QString("queued twin: /a.txt fetched once, not twice (%1 GETs)").arg(server.countFor("/a.txt") - beforeA));
            QVariantMap srcA;
            for (const QVariant &row : race.lists())
                if (!row.toMap().value("named").toBool() && row.toMap().value("name").toString().endsWith("/a.txt"))
                    srcA = row.toMap();
            check(srcA.value("state") != "fetching" && srcA.value("status").toString().contains("List A"),
                  "queued twin: source row shows List A and is not fetching: " + srcA.value("status").toString());
        }

        // 2. In-flight twin is aborted immediately so it does not write source-*.txt or fetch twice.
        {
            QDir(raceFolder).removeRecursively();
            QDir().mkpath(raceFolder);
            QFile s(raceFolder + "/sources.txt");
            check(s.open(QIODevice::WriteOnly | QIODevice::Truncate), "write inflight twin sources.txt");
            s.write((server.url("/a.txt") + "\n").toUtf8());
            s.close();
            QPointer<QSslSocket> heldFirst;
            bool firstAnswered = false;
            bool firstAborted = false;
            int aCalls = 0;
            Preferences racePrefs(raceRoot + "/settings-inflight.json");
            ListUpdater race(raceFolder, raceRoot + "/state-inflight.json", &racePrefs, false,
                             {{"a", "List A", server.url("/a.txt")}});
            race.setTlsConfiguration(server.clientConfig());
            server.handler = [&](QSslSocket *socket, const ListRequest &r) {
                if (r.path == "/a.txt") {
                    if (++aCalls == 1) {
                        heldFirst = socket;
                        QObject::connect(socket, &QSslSocket::disconnected, &race, [&firstAborted, &firstAnswered] {
                            if (!firstAnswered)
                                firstAborted = true;
                        });
                    } else {
                        TlsServer::respond(socket, 200, "Content-Type: text/plain\r\n", listA);
                    }
                } else {
                    TlsServer::respond(socket, 404, {}, {});
                }
            };
            race.updateNow();
            check(waitFor([&] { return heldFirst != nullptr; }, 3000), "in-flight twin: source fetch is in flight");
            // If old code fails to abort heldFirst, release it after 200 ms so the check still terminates cleanly.
            QTimer::singleShot(200, &race, [&] {
                if (heldFirst && heldFirst->state() == QAbstractSocket::ConnectedState) {
                    firstAnswered = true;
                    TlsServer::respond(heldFirst, 200, "Content-Type: text/plain\r\n", listA);
                }
            });
            race.setChecked("a", true);
            settle(race);
            check(firstAborted, "in-flight twin: original source request was aborted when built-in list was ticked");
            check(QDir(raceFolder).entryList({"source-*"}, QDir::Files).isEmpty(),
                  "in-flight twin: aborted source wrote no source-*.txt file");
            check(fileBytes(raceFolder + "/list-a.txt") == listA, "in-flight twin: built-in list-a.txt was saved");
        }

        // 3. A failed source row that becomes a twin of an enabled list no longer shows stale Failed status.
        {
            QDir(raceFolder).removeRecursively();
            QDir().mkpath(raceFolder);
            QFile s(raceFolder + "/sources.txt");
            check(s.open(QIODevice::WriteOnly | QIODevice::Truncate), "write failed twin sources.txt");
            s.write((server.url("/a.txt") + "\n").toUtf8());
            s.close();
            bool failA = true;
            server.handler = [&](QSslSocket *socket, const ListRequest &r) {
                if (r.path == "/a.txt") {
                    if (failA)
                        TlsServer::respond(socket, 500, "Content-Type: text/plain\r\n", "error");
                    else
                        TlsServer::respond(socket, 200, "Content-Type: text/plain\r\n", listA);
                } else {
                    TlsServer::respond(socket, 404, {}, {});
                }
            };
            Preferences racePrefs(raceRoot + "/settings-failed.json");
            ListUpdater race(raceFolder, raceRoot + "/state-failed.json", &racePrefs, false,
                             {{"a", "List A", server.url("/a.txt")}});
            race.setTlsConfiguration(server.clientConfig());
            race.updateNow();
            settle(race);
            const auto sourceRow = [&race] {
                for (const QVariant &row : race.lists())
                    if (!row.toMap().value("named").toBool())
                        return row.toMap();
                return QVariantMap();
            };
            check(sourceRow().value("state") == "failed" && sourceRow().value("status").toString().startsWith("Failed:"),
                  "failed twin fixture: source starts failed: " + sourceRow().value("status").toString());
            failA = false;
            race.setChecked("a", true);
            settle(race);
            check(!sourceRow().value("status").toString().startsWith("Failed:")
                      && sourceRow().value("status").toString().contains("List A")
                      && sourceRow().value("state") != "failed",
                  "failed twin: enabling List A replaces stale Failed status: " + sourceRow().value("status").toString());
        }
        server.handler = savedHandler;
    }
    updater.reset();
}


void adblockBench(const QString &listDir) {
    QElapsedTimer parseTimer;
    parseTimer.start();
    const auto rules = BlockRules::load(listDir);
    const qint64 parseMs = parseTimer.elapsed();
    // 20,000 realistic mixed requests (ad/tracker + benign across types and parties).
    const std::uint32_t types[] = {adfilter::Script, adfilter::Image, adfilter::Xhr,
                                   adfilter::Stylesheet, adfilter::Subdocument, adfilter::Font, adfilter::Other};
    const char *pages[] = {"https://news.example/article/1", "https://shop.example/item/42",
                           "https://docs.example/ref", "https://video.example/watch?v=9"};
    const char *hosts[] = {"cdn.news.example", "static.shop.example", "pagead2.googlesyndication.com",
                           "doubleclick.net", "analytics.example", "ads.tracker.example",
                           "fonts.gstatic.com", "images.docs.example", "pixel.adservice.example", "api.shop.example"};
    const char *paths[] = {"/assets/app.js", "/ads/banner_300x250.js", "/img/hero.webp", "/track?id=1&v=2",
                           "/pagead/js/adsbygoogle.js", "/styles/main.css", "/beacon/collect", "/v2/products.json"};
    std::vector<adfilter::Request> reqs;
    reqs.reserve(20000);
    for (int i = 0; i < 20000; ++i) {
        const QUrl u(QString("https://%1%2?n=%3").arg(hosts[i % 10], paths[(i * 7) % 8]).arg(i));
        const QUrl p(QString::fromLatin1(pages[(i * 3) % 4]));
        reqs.push_back(adfilter::Request::make(u, p, types[i % 7]));
    }
    std::vector<qint64> ns;
    ns.reserve(reqs.size());
    int blockedCount = 0;
    QElapsedTimer t;
    for (const auto &r : reqs) {
        t.start();
        if (rules->decide(r))
            ++blockedCount;
        ns.push_back(t.nsecsElapsed());
    }
    std::sort(ns.begin(), ns.end());
    const double medUs = ns[ns.size() / 2] / 1000.0;
    const double p99Us = ns[(ns.size() * 99) / 100] / 1000.0;
    std::printf("bench-adblock: files=%d domains=%d network=%d cosmetic=%d skipped=%d parse=%lldms blocked=%d/20000 median=%.2fus p99=%.2fus\n",
                rules->listFiles, rules->listDomains, rules->networkRules, rules->cosmeticRules,
                rules->skippedRules, static_cast<long long>(parseMs), blockedCount, medUs, p99Us);
}

// --- Desktop notifications -----------------------------------------------------------
//
// These talk D-Bus, so they run on a bus this process starts itself, never on the owner's:
//  - the daemon gets a config with no service directories (nothing on that bus can be started
//    on demand, so no real notification daemon can be launched by a Notify call) and a
//    scrubbed environment (no display, no session bus address);
//  - main() points DBUS_SESSION_BUS_ADDRESS at a dead socket before Qt starts, so a stray
//    QDBusConnection::sessionBus() reaches nothing;
//  - the checks refuse to run unless the bus address is a socket inside the scratch folder,
//    differs from the owner's address and the runtime-dir bus, and nobody already owns
//    org.freedesktop.Notifications on it.

class PrivateBus {
public:
    ~PrivateBus() {
        daemon.kill();
        daemon.waitForFinished(2000);
    }

    // Returns an empty string and says why on stderr when the bus cannot be trusted.
    QString start(const QString &dir, const QByteArray &ownerAddress) {
        const QString socketPath = dir + "/nds-notify-bus";
        QFile conf(dir + "/nds-notify-bus.conf");
        if (!conf.open(QIODevice::WriteOnly))
            return {};
        conf.write("<!DOCTYPE busconfig PUBLIC \"-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN\" "
                   "\"http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd\">\n"
                   "<busconfig><type>session</type><listen>unix:path=" + socketPath.toUtf8() + "</listen>"
                   "<auth>EXTERNAL</auth>"
                   "<policy context=\"default\"><allow send_destination=\"*\" eavesdrop=\"true\"/>"
                   "<allow eavesdrop=\"true\"/><allow own=\"*\"/></policy></busconfig>\n");
        conf.close();

        QProcessEnvironment clean;
        clean.insert("PATH", "/usr/bin:/bin");
        clean.insert("HOME", dir);
        daemon.setProcessEnvironment(clean);
        daemon.setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGKILL); });
        daemon.start("dbus-daemon", {"--config-file=" + conf.fileName(), "--nofork", "--print-address=1"});
        if (!daemon.waitForStarted(3000) || !daemon.waitForReadyRead(5000)) {
            std::fprintf(stderr, "notification checks: dbus-daemon did not start\n");
            return {};
        }
        // The daemon prints "unix:path=...,guid=..."; the guid is not part of where it listens.
        const QString address = QString::fromUtf8(daemon.readLine()).trimmed().section(',', 0, 0);
        const QString runtimeBus = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/bus";
        if (address != "unix:path=" + socketPath || address.toUtf8() == ownerAddress || address.contains(runtimeBus)) {
            std::fprintf(stderr, "notification checks: refusing to run, bus %s is not the private one\n", qPrintable(address));
            return {};
        }
        return address;
    }

    QProcess daemon;
};

// The service side of org.freedesktop.Notifications, recording every call it is made.
class FakeNotifications : public QDBusVirtualObject {
public:
    enum class Mode { Answer, SilentCaps, SilentNotify, HoldNotify };
    struct Call {
        QString member;
        QVariantList args;
    };
    struct Notify {
        QString app, icon, summary, body;
        uint replaces = 0;
        QStringList actions;
        QVariantMap hints;
        int expire = 0;
    };

    explicit FakeNotifications(const QDBusConnection &c) : QDBusVirtualObject(nullptr), conn(c) {}

    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &m, const QDBusConnection &c) override {
        if (m.interface() != Notifier::service)
            return false;
        calls.append({m.member(), m.arguments()});
        if (m.member() == "GetCapabilities") {
            if (mode != Mode::SilentCaps)
                c.send(m.createReply(QVariant::fromValue(caps)));
        } else if (m.member() == "Notify") {
            if (mode == Mode::SilentNotify)
                return true;
            if (mode == Mode::HoldNotify) {
                held.append(m);
                return true;
            }
            const uint replaces = m.arguments().value(1).toUInt();
            const uint id = replaces != 0 ? replaces : nextId++;
            c.send(m.createReply(QVariant::fromValue(id)));
        } else if (m.member() == "CloseNotification") {
            c.send(m.createReply());
        }
        return true;
    }

    bool open() {
        return conn.registerService(Notifier::service) && conn.registerVirtualObject(Notifier::path, this, QDBusConnection::SingleNode);
    }
    void close() {
        conn.unregisterObject(Notifier::path);
        conn.unregisterService(Notifier::service);
    }
    void emitSignal(const QString &name, uint id, const QVariant &second) {
        QDBusMessage m = QDBusMessage::createSignal(Notifier::path, Notifier::service, name);
        m << id << second;
        conn.send(m);
    }
    void clearCalls() { calls.clear(); }
    // Answers the Notify calls held back, in the order they came.
    void releaseHeld() {
        const QList<QDBusMessage> waiting = held;
        held.clear();
        for (const QDBusMessage &m : waiting) {
            const uint replaces = m.arguments().value(1).toUInt();
            conn.send(m.createReply(QVariant::fromValue(replaces != 0 ? replaces : nextId++)));
        }
    }
    void failHeld(QDBusError::ErrorType err = QDBusError::Failed) {
        const QList<QDBusMessage> waiting = held;
        held.clear();
        for (const QDBusMessage &m : waiting)
            conn.send(m.createErrorReply(err, QStringLiteral("rejected")));
    }
    QList<Call> callsTo(const QString &member) const {
        QList<Call> out;
        for (const Call &c : calls)
            if (c.member == member)
                out.append(c);
        return out;
    }
    static Notify parse(const Call &c) {
        Notify n;
        n.app = c.args.value(0).toString();
        n.replaces = c.args.value(1).toUInt();
        n.icon = c.args.value(2).toString();
        n.summary = c.args.value(3).toString();
        n.body = c.args.value(4).toString();
        n.actions = qdbus_cast<QStringList>(c.args.value(5));
        n.hints = qdbus_cast<QVariantMap>(c.args.value(6));
        n.expire = c.args.value(7).toInt();
        return n;
    }

    QDBusConnection conn;
    QStringList caps{"body", "body-markup", "actions"};
    Mode mode = Mode::Answer;
    uint nextId = 41;
    QList<Call> calls;
    QList<QDBusMessage> held;
};

bool waitNotify(const std::function<bool()> &done, int milliseconds = 4000) {
    QEventLoop loop;
    QTimer poll;
    QTimer limit;
    limit.setSingleShot(true);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] { if (done()) loop.quit(); });
    QObject::connect(&limit, &QTimer::timeout, &loop, &QEventLoop::quit);
    poll.start(5);
    limit.start(milliseconds);
    if (!done())
        loop.exec();
    return done();
}

// A short wait for something that must NOT happen.
void settle(int milliseconds = 150) {
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

struct Probe {
    int shown = 0, clicked = 0, closed = 0, released = 0;
    Notifier::Hooks hooks() {
        Notifier::Hooks h;
        h.shown = [this] { ++shown; };
        h.clicked = [this] { ++clicked; };
        h.closed = [this] { ++closed; };
        h.released = [this] { ++released; };
        return h;
    }
};

QImage solidIcon(int width, int height) {
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(QColor(255, 0, 0, 255));
    return image;
}

void notifierTextChecks() {
    checkEq(Notifier::plainText("a\nb\tc", 100, false), "a b c", "newline and tab become spaces in a title");
    checkEq(Notifier::plainText(QString("x") + QChar(0x202E) + QString("y") + QChar(0x07) + "z", 100, false), "xy z", "bidi override dropped, control char a space");
    checkEq(Notifier::plainText("a\r\nb\n\n\n\nc", 100, true), "a\nb\n\nc", "body keeps line breaks, blank runs capped");
    checkEq(Notifier::plainText("  padded  ", 100, false), "padded", "trimmed");
    checkEq(Notifier::plainText(QString(300, 'a'), 100, false), QString(100, 'a') + QString::fromUtf8("…"), "cut with an ellipsis");
    // A surrogate pair is never cut in half.
    const QString emoji = QString::fromUtf8("\U0001F600");
    const QString cut = Notifier::plainText(QString("ab") + emoji + emoji, 3, false);
    check(!cut.isEmpty() && !cut.at(cut.size() - 1).isHighSurrogate() && QString::fromUtf8(cut.toUtf8()) == cut, "no split surrogate: " + cut);

    // A page's title or body can be any length: the cut stops reading once the kept part is known,
    // and gives what reading it all and cutting afterwards gave.
    {
        const auto reference = [](const QString &text, int maxChars, bool keepNewlines) {
            QString out;
            for (qsizetype i = 0; i < text.size(); ++i) {
                QChar ch = text.at(i);
                const ushort u = ch.unicode();
                if ((u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069) || u == 0x200E || u == 0x200F || u == 0x061C)
                    continue;
                if (u == '\r') {
                    if (i + 1 < text.size() && text.at(i + 1) == '\n')
                        continue;
                    ch = QLatin1Char('\n');
                } else if (u == 0x2028 || u == 0x2029) {
                    ch = QLatin1Char('\n');
                }
                if (ch == QLatin1Char('\n')) {
                    if (!keepNewlines)
                        out += QLatin1Char(' ');
                    else if (!out.endsWith(QStringLiteral("\n\n")))
                        out += ch;
                } else if (ch.category() == QChar::Other_Control) {
                    out += QLatin1Char(' ');
                } else {
                    out += ch;
                }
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
        };
        const QStringList pieces{"a", "b", " ", "\n", "\r", "\r\n", "\t", QString(QChar(0x07)), QString(QChar(0x202E)),
                                 QString(QChar(0x2028)), QString(QChar(0x00A0)), QString(QChar(0x2003)), QString::fromUtf8("\U0001F600"),
                                 QString::fromUtf8("é")};
        quint32 seed = 0x5eed;
        const auto next = [&seed](quint32 bound) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % bound; };
        int differ = 0;
        QString firstDiffer;
        for (int round = 0; round < 20000; ++round) {
            QString text;
            const quint32 length = next(40);
            for (quint32 k = 0; k < length; ++k)
                text += pieces.at(int(next(quint32(pieces.size()))));
            const int maxChars = int(next(12)) + 1;
            const bool keep = next(2) == 1;
            if (Notifier::plainText(text, maxChars, keep) != reference(text, maxChars, keep)) {
                if (differ++ == 0)
                    firstDiffer = QString("%1 chars, max %2, keep %3").arg(text.size()).arg(maxChars).arg(keep);
            }
        }
        check(differ == 0, QString("plainText gives what the full read gave on 20000 random inputs (%1 differ; first: %2)").arg(differ).arg(firstDiffer));

        const QString huge(32 * 1024 * 1024, QLatin1Char('a'));
        QElapsedTimer timer;
        timer.start();
        const QString title = Notifier::plainText(huge, 100, false);
        const qint64 ms = timer.elapsed();
        check(title.size() == 101 && ms < 20,
              QString("a 32M-character title is cut without reading it all: %1 ms, %2 chars").arg(ms).arg(title.size()));
        // Spaces after the cut cannot be skipped unread: only a later visible character decides the
        // ellipsis. They are passed over without copying.
        const QString spaces = QString(100, QLatin1Char('a')) + QString(32 * 1024 * 1024, QLatin1Char(' '));
        timer.restart();
        const QString spaced = Notifier::plainText(spaces, 100, false);
        const qint64 spacedMs = timer.elapsed();
        check(spaced == QString(100, QLatin1Char('a')) && spacedMs < 200,
              QString("100 letters and 32M spaces: no ellipsis, %1 ms").arg(spacedMs));
    }

    checkEq(Notifier::hostLine(QUrl("https://example.com")), "example.com", "plain host");
    checkEq(Notifier::hostLine(QUrl("https://example.com:443/x")), "example.com", "default https port not shown");
    checkEq(Notifier::hostLine(QUrl("http://example.com:80")), "example.com", "default http port not shown");
    checkEq(Notifier::hostLine(QUrl("https://example.com:8443")), "example.com:8443", "other port shown");
    checkEq(Notifier::hostLine(QUrl("https://bücher.example")), "xn--bcher-kva.example", "an IDN host is shown as punycode");
    checkEq(Notifier::hostLine(QUrl("http://[::1]:3000")), "[::1]:3000", "IPv6 literal bracketed");
    const QString longHost = QString(60, 'a') + "." + QString(60, 'b') + ".example.com";
    const QString shown = Notifier::hostLine(QUrl("https://" + longHost));
    check(shown.size() <= 82 && shown.endsWith(".example.com") && shown.startsWith(QString::fromUtf8("…")),
          "a long host keeps its end, which decides the site: " + shown);

    const QImage big = Notifier::boundedIcon(solidIcon(500, 300));
    check(big.width() <= 128 && big.height() <= 128 && big.width() == 128 && big.height() > 0, "big icon is bounded");
    check(Notifier::boundedIcon(QImage()).isNull(), "no icon stays none");
    check(Notifier::boundedIcon(solidIcon(16, 16)).width() == 16, "small icon is kept");
}

void notifierChecks(const QString &scratch, const QByteArray &ownerBus) {
    notifierTextChecks();
    const int failuresBefore = failures;

    PrivateBus bus;
    const QString address = bus.start(scratch, ownerBus);
    check(!address.isEmpty(), "a private bus started");
    if (address.isEmpty())
        return;
    QDBusConnection notifyConn = QDBusConnection::connectToBus(address, "nds-notifier");
    QDBusConnection serviceConn = QDBusConnection::connectToBus(address, "nds-fake-service");
    check(notifyConn.isConnected() && serviceConn.isConnected(), "both test connections reached the private bus");
    if (!notifyConn.isConnected() || !serviceConn.isConnected())
        return;
    // Nothing may own the name before the fake does, and nothing on this bus may be startable.
    check(!notifyConn.interface()->isServiceRegistered(Notifier::service), "no one owns the notification name on the private bus");
    check(!notifyConn.interface()->activatableServiceNames().value().contains(Notifier::service),
          "the notification service is not startable on the private bus");
    if (failures != failuresBefore)
        return;

    const QUrl origin("https://xn--bcher-kva.example:8443");
    const QString host = "xn--bcher-kva.example:8443";
    const auto content = [&](const QString &title, const QString &message, const QString &tag = QString(),
                             const QUrl &from = QUrl("https://xn--bcher-kva.example:8443")) {
        return Notifier::Content{from, title, message, tag, QImage()};
    };

    // ---- C04 first half: no service on the bus. The call fails, the window shows a toast.
    {
        Notifier notifier(notifyConn, false);
        notifier.setTimeout(400);
        QStringList toasts;
        QObject::connect(&notifier, &Notifier::fallback, &notifier, [&](const QString &title, const QString &from) { toasts << title + "|" + from; });
        Probe probe;
        QElapsedTimer elapsed;
        elapsed.start();
        notifier.present(content("Hello", "World"), probe.hooks());
        const qint64 blocked = elapsed.elapsed();
        check(blocked < 50, QString("present() with no service returned in %1 ms").arg(blocked));
        check(waitNotify([&] { return !toasts.isEmpty(); }), "no service: the fallback fired");
        checkEq(toasts.value(0), "Hello|" + host, "fallback carries the title and the host");
        check(probe.shown == 1 && probe.released == 1 && probe.clicked == 0, "no service: shown once, then released");
    }

    FakeNotifications fake(serviceConn);
    const bool opened = fake.open();
    check(opened, "the fake service took the name (no queueing, nobody else owned it)");
    if (!opened)
        return;

    // ---- C02: what goes on the wire.
    {
        Notifier notifier(notifyConn, false);
        Probe probe;
        const QString title = QString("Build <ok>\n") + QChar(0x202E) + QString("failed") + QChar(0x07);
        const quint64 token = notifier.present({origin, title, "<b>bold</b> & more\nsecond", "t1", solidIcon(2, 2)}, probe.hooks());
        check(token != 0, "present returns a token");
        check(waitNotify([&] { return probe.shown == 1; }), "markup service: the page's notification was shown");
        const auto notifies = fake.callsTo("Notify");
        check(notifies.size() == 1, QString("one Notify call, got %1").arg(notifies.size()));
        if (notifies.size() == 1) {
            const auto n = FakeNotifications::parse(notifies.first());
            checkEq(n.app, "nodaysidle", "app name is the browser's, not the page's");
            checkEq(n.icon, "nodaysidle-browser", "icon name is the browser's");
            checkEq(n.summary, "Build <ok> failed", "summary is the page's title as plain text, controls dropped");
            check(n.replaces == 0, "first notification replaces nothing");
            check(n.expire == -1, "server's own timeout");
            checkEq(n.actions.join(","), "default,Open", "one constant default action");
            const QStringList lines = n.body.split('\n');
            checkEq(lines.value(0), host, "body line 1 is the host the browser took from the origin");
            check(lines.value(0) != n.summary, "the host line is not the page's title");
            checkEq(lines.mid(1).join("\n"), "&lt;b&gt;bold&lt;/b&gt; &amp; more\nsecond", "body is escaped when the service renders markup");
            checkEq(n.hints.value("desktop-entry").toString(), "com.nodaysidle.Browser", "desktop entry hint");
            check(!n.hints.contains("transient"), "a normal window's notification is not transient");
            const QVariant image = n.hints.value("image-data");
            check(image.canConvert<QDBusArgument>(), "image-data hint present");
            if (image.canConvert<QDBusArgument>()) {
                const QDBusArgument arg = image.value<QDBusArgument>();
                checkEq(arg.currentSignature(), "(iiibiiay)", "image-data has the specified signature");
                int w = 0, h = 0, stride = 0, bits = 0, channels = 0;
                bool alpha = false;
                QByteArray data;
                arg.beginStructure();
                arg >> w >> h >> stride >> alpha >> bits >> channels >> data;
                arg.endStructure();
                check(w == 2 && h == 2 && stride == 8 && alpha && bits == 8 && channels == 4 && data.size() == 16,
                      QString("image-data fields %1x%2 stride %3 alpha %4 bits %5 ch %6 bytes %7").arg(w).arg(h).arg(stride).arg(alpha).arg(bits).arg(channels).arg(data.size()));
                check(data.left(4) == QByteArray("\xff\x00\x00\xff", 4), "pixels are RGBA, red");
            }
        }
        check(probe.released == 0, "a shown notification is not released yet");
    }
    fake.clearCalls();

    // The same content on a service without markup: nothing is escaped, so nothing shows "&amp;".
    {
        fake.caps = {"body", "actions"};
        Notifier notifier(notifyConn, false);
        Probe probe;
        notifier.present({origin, "T", "<b>bold</b> & more", QString(), QImage()}, probe.hooks());
        check(waitNotify([&] { return probe.shown == 1; }), "plain service: shown");
        const auto n = FakeNotifications::parse(fake.callsTo("Notify").value(0));
        checkEq(n.body, host + "\n<b>bold</b> & more", "no markup capability: the body stays raw text");
        check(!n.hints.contains("image-data"), "no icon: no image-data hint");
    }
    fake.clearCalls();

    // A service with no body at all: the host moves into the summary, still first.
    {
        fake.caps = {"actions"};
        Notifier notifier(notifyConn, false);
        Probe probe;
        notifier.present({origin, "T", "message", QString(), QImage()}, probe.hooks());
        check(waitNotify([&] { return probe.shown == 1; }), "body-less service: shown");
        const auto n = FakeNotifications::parse(fake.callsTo("Notify").value(0));
        checkEq(n.summary, host + ": T", "no body capability: the host leads the summary");
        checkEq(n.body, "", "no body capability: no body sent");
    }
    fake.clearCalls();
    fake.caps = {"body", "body-markup", "actions"};

    // A service without actions gets no action list; a private window's notification is transient;
    // a page cannot make the lengths unbounded; a huge icon is scaled down.
    {
        fake.caps = {"body"};
        Notifier notifier(notifyConn, true);
        Probe probe;
        notifier.present({origin, QString(500, 't'), QString(5000, 'm'), QString(), solidIcon(900, 450)}, probe.hooks());
        check(waitNotify([&] { return probe.shown == 1; }), "private window: shown");
        const auto n = FakeNotifications::parse(fake.callsTo("Notify").value(0));
        check(n.actions.isEmpty(), "no actions capability: no actions sent");
        check(n.hints.value("transient").toBool(), "a private window's notification is transient, so no history keeps it");
        check(n.summary.size() <= 101, QString("summary bounded: %1").arg(n.summary.size()));
        check(n.body.size() <= 700, QString("body bounded: %1").arg(n.body.size()));
        const QDBusArgument arg = n.hints.value("image-data").value<QDBusArgument>();
        int w = 0, h = 0;
        arg.beginStructure();
        arg >> w >> h;
        check(w == 128 && h == 64, QString("icon scaled to fit 128: %1x%2").arg(w).arg(h));
    }
    fake.clearCalls();
    fake.caps = {"body", "body-markup", "actions"};

    // ---- C03: the desktop answers, the page closes, tags replace.
    {
        Notifier notifier(notifyConn, false);
        QStringList activations;
        QObject::connect(&notifier, &Notifier::activated, &notifier, [&](const QString &o) { activations << o; });
        Probe probe;
        const quint64 token = notifier.present(content("A", "a"), probe.hooks());
        check(waitNotify([&] { return probe.shown == 1; }), "C03: shown");
        const uint id = fake.nextId - 1;

        fake.emitSignal("ActionInvoked", id + 1000, "default");
        fake.emitSignal("ActionInvoked", id, "not-the-default");
        settle();
        check(probe.clicked == 0 && activations.isEmpty(), "another notification's id and another action key do nothing");
        fake.emitSignal("ActionInvoked", id, "default");
        check(waitNotify([&] { return probe.clicked == 1; }), "the default action is forwarded as a click");
        check(activations.size() == 1 && QUrl(activations.value(0)).host() == origin.host(), "activation names the origin: " + activations.value(0));
        check(probe.closed == 0, "a click alone does not close");

        fake.emitSignal("NotificationClosed", id, QVariant::fromValue<uint>(2));
        check(waitNotify([&] { return probe.closed == 1; }), "the desktop closing it reaches the page as close");
        check(waitNotify([&] { return probe.released == 1; }), "and the page's object is released");
        fake.emitSignal("NotificationClosed", id, QVariant::fromValue<uint>(2));
        settle();
        check(probe.closed == 1, "a second close signal for the same id is ignored");
        notifier.pageClosed(token);
        settle();
        check(fake.callsTo("CloseNotification").isEmpty(), "closing something already closed sends nothing");
    }
    fake.clearCalls();

    {
        Notifier notifier(notifyConn, false);
        Probe probe;
        const quint64 token = notifier.present(content("B", "b"), probe.hooks());
        check(waitNotify([&] { return probe.shown == 1; }), "page close: shown");
        const uint id = fake.nextId - 1;
        notifier.pageClosed(token);
        check(waitNotify([&] { return !fake.callsTo("CloseNotification").isEmpty(); }), "the page closing it closes the desktop one");
        check(fake.callsTo("CloseNotification").value(0).args.value(0).toUInt() == id, "with the id the service gave");
        fake.emitSignal("NotificationClosed", id, QVariant::fromValue<uint>(3));
        settle();
        check(probe.closed == 0 && probe.released == 1, "the echo of our own close is not told to the page again");
    }
    fake.clearCalls();

    // Page closes before anything was sent (the capabilities are still being asked): nothing is sent at all.
    {
        Notifier notifier(notifyConn, false);
        Probe probe;
        const quint64 token = notifier.present(content("C", "c"), probe.hooks());
        notifier.pageClosed(token);
        check(probe.released == 1 && probe.shown == 0, "closed while queued: released, never shown");
        settle();
        check(fake.callsTo("Notify").isEmpty() && fake.callsTo("CloseNotification").isEmpty(), "closed while queued: nothing reaches the service");
    }
    fake.clearCalls();

    // Page closes after the call went out but before the service answered: closed on the answer.
    {
        Notifier notifier(notifyConn, false);
        Probe warm;
        notifier.present(content("warm", "w"), warm.hooks());
        check(waitNotify([&] { return warm.shown == 1; }), "capabilities cached by a first notification");
        fake.clearCalls();
        Probe probe;
        const quint64 token = notifier.present(content("C", "c"), probe.hooks());
        notifier.pageClosed(token);
        check(waitNotify([&] { return !fake.callsTo("CloseNotification").isEmpty(); }), "closed before the reply: closed on the reply");
        check(fake.callsTo("CloseNotification").value(0).args.value(0).toUInt() == fake.nextId - 1, "with the id the reply gave");
        check(probe.shown == 0 && probe.released == 1, "and never reported as shown");
    }
    fake.clearCalls();

    // Replacement: same origin and a non-empty tag reuse the id; anything else does not.
    {
        Notifier notifier(notifyConn, false);
        Probe first, second, other, plain1, plain2;
        notifier.present(content("one", "1", "tag"), first.hooks());
        check(waitNotify([&] { return first.shown == 1; }), "tag: first shown");
        const uint firstId = fake.nextId - 1;
        notifier.present(content("two", "2", "tag"), second.hooks());
        check(waitNotify([&] { return second.shown == 1; }), "tag: second shown");
        const auto notifies = fake.callsTo("Notify");
        check(notifies.size() == 2 && FakeNotifications::parse(notifies.value(1)).replaces == firstId,
              "same origin and tag: the second Notify replaces the first id");
        check(first.released == 1 && first.closed == 0, "the replaced page object is released without a close");
        fake.emitSignal("ActionInvoked", firstId, "default");
        check(waitNotify([&] { return second.clicked == 1; }), "the id now belongs to the replacement");
        check(first.clicked == 0, "and not to the replaced one");

        fake.clearCalls();
        notifier.present(content("x", "x", "tag", QUrl("https://other.example")), other.hooks());
        notifier.present(content("p", "p"), plain1.hooks());
        notifier.present(content("q", "q"), plain2.hooks());
        check(waitNotify([&] { return other.shown == 1 && plain1.shown == 1 && plain2.shown == 1; }), "other origin and untagged: all shown");
        for (const auto &call : fake.callsTo("Notify"))
            check(FakeNotifications::parse(call).replaces == 0, "a different origin, or no tag, never replaces");
        check(fake.callsTo("Notify").size() == 3, "three separate notifications");
    }
    fake.clearCalls();

    // A replacement the page closes before it was sent: what it would have replaced is still on
    // the desktop, and closes with it. The shown one is closed at once; one still on its way is
    // closed when its answer comes.
    {
        Notifier notifier(notifyConn, false);
        Probe first, blocker, second;
        notifier.present(content("one", "1", "kept"), first.hooks());
        check(waitNotify([&] { return first.shown == 1; }), "closed replacement: the first is shown");
        const uint firstId = fake.nextId - 1;
        fake.clearCalls();
        fake.mode = FakeNotifications::Mode::HoldNotify;
        notifier.present(content("busy", "b"), blocker.hooks());
        check(waitNotify([&] { return fake.held.size() == 1; }), "closed replacement: another one is on its way");
        const quint64 token = notifier.present(content("two", "2", "kept"), second.hooks());
        notifier.pageClosed(token);
        check(waitNotify([&] { return !fake.callsTo("CloseNotification").isEmpty(); }, 1500),
              "closed replacement: the shown one it would have replaced is closed on the desktop");
        check(fake.callsTo("CloseNotification").value(0).args.value(0).toUInt() == firstId, "with the shown one's id");
        check(second.released == 1 && second.shown == 0, "closed replacement: released, never shown");
        fake.mode = FakeNotifications::Mode::Answer;
        fake.releaseHeld();
        check(waitNotify([&] { return blocker.shown == 1; }), "closed replacement: the other one still shows");
        check(fake.callsTo("Notify").size() == 1, QString("closed replacement: nothing more was sent, %1 Notify calls").arg(fake.callsTo("Notify").size()));
    }
    fake.clearCalls();
    {
        Notifier notifier(notifyConn, false);
        Probe warm, first, second;
        notifier.present(content("warm", "w"), warm.hooks());
        check(waitNotify([&] { return warm.shown == 1; }), "closed replacement in flight: capabilities cached");
        fake.clearCalls();
        fake.mode = FakeNotifications::Mode::HoldNotify;
        notifier.present(content("one", "1", "late"), first.hooks());
        check(waitNotify([&] { return fake.held.size() == 1; }), "closed replacement in flight: the first is on its way");
        const quint64 token = notifier.present(content("two", "2", "late"), second.hooks());
        notifier.pageClosed(token);
        fake.mode = FakeNotifications::Mode::Answer;
        const uint firstId = fake.nextId;
        fake.releaseHeld();
        check(waitNotify([&] { return !fake.callsTo("CloseNotification").isEmpty(); }, 1500),
              "closed replacement in flight: the first is closed when its answer comes");
        check(fake.callsTo("CloseNotification").value(0).args.value(0).toUInt() == firstId, "with the id its answer gave");
        check(first.shown == 0 && second.shown == 0 && first.released == 1 && second.released == 1, "closed replacement in flight: neither shown, both released");
        check(fake.callsTo("Notify").size() == 1, "closed replacement in flight: the closed one was never sent");
    }
    fake.clearCalls();

    // Page closes a Sending replacement, and Notify then fails with a non-unreachable D-Bus error:
    // the superseded Live notification must still be closed on the desktop instead of stranded open.
    {
        Notifier notifier(notifyConn, false);
        QStringList toasts;
        QObject::connect(&notifier, &Notifier::fallback, &notifier, [&](const QString &title, const QString &from) { toasts << title + "|" + from; });
        Probe first, second;
        notifier.present(content("one", "1", "err-close"), first.hooks());
        check(waitNotify([&] { return first.shown == 1; }), "failed closed replacement: first is shown");
        const uint firstId = fake.nextId - 1;
        fake.clearCalls();
        fake.mode = FakeNotifications::Mode::HoldNotify;
        const quint64 token2 = notifier.present(content("two", "2", "err-close"), second.hooks());
        check(waitNotify([&] { return fake.held.size() == 1; }), "failed closed replacement: replacement is in flight");
        notifier.pageClosed(token2);
        fake.mode = FakeNotifications::Mode::Answer;
        fake.failHeld(QDBusError::Failed);
        check(waitNotify([&] { return !fake.callsTo("CloseNotification").isEmpty(); }, 1500),
              "failed closed replacement: superseded live notification is closed on the desktop");
        check(fake.callsTo("CloseNotification").value(0).args.value(0).toUInt() == firstId,
              "failed closed replacement: closed with the superseded notification's id");
        check(first.released == 1 && second.released == 1 && second.shown == 0 && toasts.isEmpty(),
              "failed closed replacement: both released, replacement never shown or toasted");
    }
    fake.clearCalls();

    // A burst with one tag before the first answer: the ones not yet sent are dropped for the last,
    // and one that is already on its way is replaced by it. Only the last is ever reported.
    {
        Notifier notifier(notifyConn, false);
        Probe a, b, c;
        notifier.present(content("a", "a", "burst"), a.hooks());
        notifier.present(content("b", "b", "burst"), b.hooks());
        notifier.present(content("c", "c", "burst"), c.hooks());
        check(waitNotify([&] { return c.shown == 1; }), "cold burst: the last one is shown");
        check(fake.callsTo("Notify").size() == 1, QString("cold burst: %1 Notify calls").arg(fake.callsTo("Notify").size()));
        check(a.shown == 0 && b.shown == 0 && a.released == 1 && b.released == 1, "cold burst: the dropped ones were never shown and were released");
    }
    fake.clearCalls();
    {
        Notifier notifier(notifyConn, false);
        Probe warm;
        notifier.present(content("warm", "w"), warm.hooks());
        check(waitNotify([&] { return warm.shown == 1; }), "warm burst: capabilities cached");
        fake.clearCalls();
        Probe a, b, c;
        notifier.present(content("a", "a", "burst"), a.hooks());
        notifier.present(content("b", "b", "burst"), b.hooks());
        notifier.present(content("c", "c", "burst"), c.hooks());
        check(waitNotify([&] { return c.shown == 1; }), "warm burst: the last one is shown");
        const auto notifies = fake.callsTo("Notify");
        check(notifies.size() == 2, QString("warm burst: %1 Notify calls").arg(notifies.size()));
        const uint firstId = fake.nextId - 1;
        check(notifies.size() == 2 && FakeNotifications::parse(notifies.value(1)).replaces == firstId,
              "warm burst: the last replaces the one that was in flight");
        check(a.shown == 0 && b.shown == 0 && a.released == 1 && b.released == 1, "warm burst: replaced ones never shown, released");
        fake.emitSignal("ActionInvoked", firstId, "default");
        check(waitNotify([&] { return c.clicked == 1; }), "warm burst: a click goes to the last one");
        check(a.clicked == 0 && b.clicked == 0, "and to no other");
    }
    fake.clearCalls();

    // Quit: what is still on the desktop is closed.
    {
        Notifier notifier(notifyConn, false);
        Probe a, b;
        notifier.present(content("a", "a"), a.hooks());
        notifier.present(content("b", "b"), b.hooks());
        check(waitNotify([&] { return a.shown == 1 && b.shown == 1; }), "quit: both shown");
        fake.clearCalls();
        notifier.closeAll();
        check(waitNotify([&] { return fake.callsTo("CloseNotification").size() == 2; }), "closeAll closes each live notification");
    }
    fake.clearCalls();

    // The service goes away and comes back (a restarted daemon): what it showed is gone, and
    // its capabilities are asked for again.
    {
        Notifier notifier(notifyConn, false);
        Probe probe;
        notifier.present(content("a", "a"), probe.hooks());
        check(waitNotify([&] { return probe.shown == 1; }), "restart: shown");
        fake.close();
        check(waitNotify([&] { return probe.closed == 1; }), "the service going away closes the page's notification");
        fake.clearCalls();
        fake.caps = {"body", "actions"};
        check(fake.open(), "the fake came back");
        Probe again;
        notifier.present(content("b", "b"), again.hooks());
        check(waitNotify([&] { return again.shown == 1; }), "restart: shown again");
        check(fake.callsTo("GetCapabilities").size() == 1, QString("capabilities were asked for again, %1 times").arg(fake.callsTo("GetCapabilities").size()));
        checkEq(FakeNotifications::parse(fake.callsTo("Notify").value(0)).body, host + "\nb", "with the new capabilities (no markup)");
    }
    fake.clearCalls();
    fake.caps = {"body", "body-markup", "actions"};

    // ---- C04 second half: a service that never answers. Never blocks; falls back after the timeout.
    for (const auto mode : {FakeNotifications::Mode::SilentCaps, FakeNotifications::Mode::SilentNotify}) {
        fake.mode = mode;
        Notifier notifier(notifyConn, false);
        notifier.setTimeout(300);
        QStringList toasts;
        QObject::connect(&notifier, &Notifier::fallback, &notifier, [&](const QString &title, const QString &from) { toasts << title + "|" + from; });
        Probe probe;
        QElapsedTimer elapsed;
        elapsed.start();
        notifier.present(content("Slow", "x"), probe.hooks());
        const qint64 blocked = elapsed.elapsed();
        check(blocked < 50, QString("present() against a silent service returned in %1 ms").arg(blocked));
        check(toasts.isEmpty(), "no fallback before the timeout");
        check(waitNotify([&] { return !toasts.isEmpty(); }, 3000), "a silent service: the fallback fired after the timeout");
        checkEq(toasts.value(0), "Slow|" + host, "silent service: fallback has the title and host");
        check(probe.shown == 1 && probe.released == 1, "silent service: shown as a toast, then released");
        // And it recovers when the service answers again.
        fake.mode = FakeNotifications::Mode::Answer;
        fake.clearCalls();
        Probe later;
        notifier.present(content("Later", "y"), later.hooks());
        check(waitNotify([&] { return later.shown == 1; }), "after a silent spell the next notification goes through");
        check(!fake.callsTo("Notify").isEmpty(), "and reached the service");
    }
    fake.mode = FakeNotifications::Mode::Answer;
    fake.close();
    QDBusConnection::disconnectFromBus("nds-notifier");
    QDBusConnection::disconnectFromBus("nds-fake-service");
}

void sessionChecks() {
    // F15 C08: v2 multi-window round-trip, downgrade top-level copy, v0.6.0 v1 fallback,
    // damaged entries skipped, 0 windows -> start page.
    Session::State st;
    st.windows.append({{"https://a.example/", "https://b.example/"}, 1, 1280, 800});
    st.windows.append({{"https://c.example/"}, 0, 900, 700});
    st.windows[0].pinned = 2;
    st.active = 1;
    const QByteArray encoded = Session::encode(st);
    const Session::State decoded = Session::decode(encoded, "qrc:/home.html");
    check(decoded.windows.size() == 2 && decoded.active == 1, "F15 C08 v2 round-trip window count and active");
    check(decoded.windows[0].urls.size() == 2 && decoded.windows[0].index == 1 && decoded.windows[0].width == 1280,
          "F15 C08 v2 window 0 preserved");
    check(decoded.windows[1].urls == QStringList{"https://c.example/"} && decoded.windows[1].height == 700,
          "F15 C08 v2 window 1 preserved");
    check(decoded.windows[0].pinned == 2 && decoded.windows[1].pinned == 0, "pins round trip per window");
    const auto damagedPins = Session::decode(R"({"version":2,"windows":[{"urls":["a",null,"b"],"pinned":2,"index":2}]})");
    check(damagedPins.windows.size() == 1 && damagedPins.windows[0].pinned == 1 && damagedPins.windows[0].index == 1,
          "dropping a damaged pin does not pin an ordinary tab");
    // Downgrade copy: top-level urls/index matches active window.
    const QJsonObject raw = QJsonDocument::fromJson(encoded).object();
    check(raw.value("urls").toArray().size() == 1 && raw.value("urls").toArray().at(0).toString() == "https://c.example/",
          "F15 C08 v2 keeps top-level downgrade copy of active window");

    // v0.6.0 v1 session file restores as one window.
    const Session::State v1 = Session::decode(R"({"urls":["https://one.example/","https://two.example/"],"index":1})",
                                              "qrc:/home.html");
    check(v1.windows.size() == 1 && v1.active == 0 && v1.windows[0].urls.size() == 2 && v1.windows[0].index == 1,
          "F15 C08 v0.6.0 session restores as one window");

    // Damaged window entry skipped; valid sibling preserved.
    const Session::State damaged = Session::decode(
        R"({"version":2,"windows":[{"urls":[]},"not-an-object",{"urls":[123,"https://ok.example/"],"index":99}],"active":5})",
        "qrc:/home.html");
    check(damaged.windows.size() == 1 && damaged.active == 0 && damaged.windows[0].urls == QStringList{"https://ok.example/"}
              && damaged.windows[0].index == 0,
          "F15 C08 damaged window entries skipped and index clamped");

    // 0 valid windows -> start page.
    const Session::State empty = Session::decode(R"({"version":2,"windows":[]})", "qrc:/home.html");
    check(empty.windows.size() == 1 && empty.windows[0].urls == QStringList{"qrc:/home.html"},
          "F15 C08 zero windows falls back to start page");
    const Session::State garbage = Session::decode("not json", "qrc:/home.html");
    check(garbage.windows.size() == 1 && garbage.windows[0].urls == QStringList{"qrc:/home.html"},
          "F15 C08 corrupt JSON falls back to start page");

    const auto appMode = Launch::parseArguments({"--app=https://a.example/?id=42"});
    check(appMode.webApp && appMode.addresses == QStringList{"https://a.example/?id=42"}, "web app URL parsed");
    check(!Launch::parseArguments({"--app=file:///tmp/local"}).webApp &&
          !Launch::parseArguments({"--", "--app=https://a.example/"}).webApp &&
          !Launch::parseArguments({"--app=https://a.example/", "b"}).webApp, "only single web URLs enter app mode");
    check(Handoff::payload({"https://a.example/"}, false, true, true) == "nodaysidle:app-window\nhttps://a.example/\n",
          "web app handoff preserves window type");
    // --new-window argument parsing.
    const auto nw = Launch::parseArguments({"--new-window", "https://a.example/"});
    check(nw.newWindow && nw.addresses == QStringList{"https://a.example/"}, "F15 --new-window parsed");
    check(Launch::usage().contains("--new-window"), "F15 --new-window documented in usage");
}

#include "regress_cpp.inc"
#include "perf.inc"
#include "regress_qml.inc"
#include "rules.inc"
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
    const QByteArray ownerBus = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    qputenv("DBUS_SESSION_BUS_ADDRESS", ("unix:path=" + scratch.path() + "/no-session-bus").toUtf8());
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
    perfBenches(dataDir);  // first, so its fixture does not depend on what other checks leave
    if (qEnvironmentVariableIsSet("NDS_PERF_ONLY"))
        return failures == 0 ? 0 : 1;

    const QString fixtures = QString::fromUtf8(NDS_TESTS_DIR) + "/themes";

    {
        Backend b;
        urlChecks(b);
        historyChecks(b);
        clipboardChecks(b);
        downloadOpenChecks(b);
    }
    launchChecks();
    argumentChecks();
    handoffChecks();
    corruptFileCheck(dataDir);
    privateSessionChecks(dataDir);
    unreadableFileCheck(dataDir);
    prefsChecks(dataDir);
    searchChecks(dataDir);
    adblockChecks();
    ruleSwapChecks();
    httpsOnlyChecks();
    siteDataChecks();
    vaultChecks(dataDir);
    importerChecks(dataDir);
    vaultStoreChecks(dataDir);
    importedHistoryChecks(dataDir);
    historySearchEquivalenceChecks(dataDir);
    bookmarkSuggestFreshnessChecks(dataDir);
    historyWriteChecks(dataDir);
    historyUndoChecks(dataDir);
    listUpdaterChecks(dataDir);
    notifierChecks(scratch.path(), ownerBus);
    sessionChecks();
    regressionCppChecks(dataDir);
    regressionQmlChecks();
    ruleChecks(dataDir);
    if (!qEnvironmentVariableIsEmpty("NDS_BENCH_ADBLOCK"))
        adblockBench(qEnvironmentVariable("NDS_BENCH_ADBLOCK"));

    const QStringList dirs = themeDirs(fixtures);
    for (const QString &dir : dirs)
        themeChecks(dir);
    check(dirs.size() >= 3, "at least the fixture themes were found");

    std::printf("checks: %d passed, %d failed (%lld themes, %d contrast pairs)\n", passes, failures,
                static_cast<long long>(dirs.size()), themePairsChecked);
    return failures == 0 ? 0 : 1;
}
