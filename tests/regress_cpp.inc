// Regression checks for fixed bugs (plan 09): each check names the fix commit it guards and
// fails on the code before that fix. Included into checks.cpp's anonymous namespace.

}  // namespace

// Needed only here: the click checks build a QQuickWindow that is never shown.
#include <QQuickItem>
#include <QQuickWindow>

namespace {

// An empty profile for one check. writableLocation() reads XDG_DATA_HOME on every call, so
// the Backend under test sees only what the check put there.
struct RcProfile {
    QTemporaryDir root;
    QByteArray previous = qgetenv("XDG_DATA_HOME");
    QString data;
    RcProfile() {
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(data);
    }
    ~RcProfile() { qputenv("XDG_DATA_HOME", previous); }
    void put(const QString &name, const QByteArray &bytes) const {
        QFile f(data + "/" + name);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write fixture " + name);
        f.write(bytes);
    }
    QByteArray read(const QString &name) const {
        QFile f(data + "/" + name);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
};

// HOME for one check: the fish key lookup and the importer's profile search read it.
struct RcHome {
    QByteArray previous = qgetenv("HOME");
    explicit RcHome(const QString &path) { qputenv("HOME", path.toUtf8()); }
    ~RcHome() { qputenv("HOME", previous); }
};

void rcWrite(const QString &path, const QByteArray &bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "write fixture " + QFileInfo(path).fileName());
    f.write(bytes);
}

bool rcPrivateFile(const QString &path) {
    return QFileInfo::exists(path)
        && (QFile::permissions(path) & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)) == 0;
}

// --- Keys from fish config ---------------------------------------------------------------

bool rcFishKey(const QByteArray &secrets, const QByteArray &variables) {
    QTemporaryDir home;
    if (!secrets.isNull())
        rcWrite(home.path() + "/.config/fish/secrets.fish", secrets);
    if (!variables.isNull())
        rcWrite(home.path() + "/.config/fish/fish_variables", variables);
    RcHome fakeHome(home.path());
    Backend b(true);
    return b.hasJevKey();
}

void rcFishChecks() {
    check(!rcFishKey(QByteArray(), QByteArray()), "no fish config, no key (baseline)");
    check(rcFishKey("set -gx TYPESAFE_API_KEY abc123\n", QByteArray()), "set -gx key is read (baseline)");
    check(rcFishKey("set -x TYPESAFE_API_KEY abc123\n", QByteArray()), "48c5c52: a set -x key in secrets.fish is read");
    check(rcFishKey("set -Ux TYPESAFE_API_KEY abc123\n", QByteArray()), "48c5c52: a set -Ux key in secrets.fish is read");
    check(!rcFishKey("set -gx TYPESAFE_API_KEY '' # none yet\n", QByteArray()),
          "c963f13: an empty quoted key followed by a comment is no key");
    check(!rcFishKey("set -gx TYPESAFE_API_KEY # filled in later\n", QByteArray()),
          "a key set to nothing but a comment is no key");
    check(!rcFishKey("set -gx TYPESAFE_API_KEY  #later\n", QByteArray()),
          "a key set to nothing but a comment, no space after #, is no key");
    check(rcFishKey("set -gx TYPESAFE_API_KEY abc#123\n", QByteArray()),
          "a # inside a word is part of the key, as in fish");
    check(!rcFishKey(QByteArray(), "# This file contains fish universal variable definitions.\n"
                                   "# TYPESAFE_API_KEY:stale\nSETUVAR __fish_initialized:3800\n"),
          "c963f13: a comment line in fish_variables is not a key");
    check(rcFishKey(QByteArray(), "SETUVAR --export TYPESAFE_API_KEY:abc\\x2d123\n"),
          "a SETUVAR --export key in fish_variables is read (baseline)");
}

// --- Bookmarks, session and history files --------------------------------------------------

void rcBookmarkChecks() {
    {
        // b69a220: the star asks isBookmarked on every binding update; it must not walk the list.
        RcProfile p;
        QJsonArray many;
        for (int i = 0; i < 5000; ++i)
            many.append(QJsonObject{{"title", QString("B%1").arg(i)}, {"url", QString("https://bm-%1.example/").arg(i)}});
        p.put("bookmarks.json", QJsonDocument(many).toJson(QJsonDocument::Compact));
        p.put(".bookmarks_unseeded", "");
        Backend b;
        check(b.isBookmarked("  HTTPS://BM-4999.EXAMPLE/ "), "b69a220: isBookmarked ignores case and spaces");
        QElapsedTimer timer;
        timer.start();
        int found = 0;
        for (int i = 0; i < 2000; ++i)
            found += b.isBookmarked(QString("https://missing-%1.example/").arg(i)) ? 1 : 0;
        const qint64 ms = timer.elapsed();
        check(found == 0 && ms < 250, QString("b69a220: 2000 isBookmarked lookups in 5000 bookmarks take %1 ms, need < 250").arg(ms));
        b.toggleBookmark("New", "https://new-star.example/");
        check(b.isBookmarked("https://new-star.example/"), "b69a220: a new bookmark is starred at once");
        b.toggleBookmark("New", "https://new-star.example/");
        check(!b.isBookmarked("https://new-star.example/"), "b69a220: a removed bookmark is unstarred at once");
    }
    {
        // 0c9b35c: the toast's Undo puts a deleted bookmark back, on disk too.
        RcProfile p;
        {
            Backend b;
            b.toggleBookmark("Undo me", "https://undo-bookmark.example/");
            b.removeBookmark("https://undo-bookmark.example/");
            check(!b.isBookmarked("https://undo-bookmark.example/"), "0c9b35c: removeBookmark removes (baseline)");
            b.undoRemoveBookmark();
            check(b.isBookmarked("https://undo-bookmark.example/"), "0c9b35c: undoRemoveBookmark puts the bookmark back");
        }
        Backend again;
        check(again.isBookmarked("https://undo-bookmark.example/"), "0c9b35c: the restored bookmark is saved");
    }
    {
        // c963f13: the old seeded four are stripped once; one the user stars again stays.
        RcProfile p;
        p.put("bookmarks.json", R"([{"title":"Google","url":"https://google.com"}])");
        {
            Backend b;
            check(!b.isBookmarked("https://google.com"), "an old seeded bookmark is stripped (baseline)");
            b.toggleBookmark("Google", "https://google.com");
        }
        Backend again;
        check(again.isBookmarked("https://google.com"), "c963f13: a starred google.com survives the next start");
    }
    {
        // 77c6954 and c963f13: bookmarks.json and the data folder are the owner's only.
        RcProfile p;
        QFile::setPermissions(p.data, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup
                                          | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
        Backend b;
        b.toggleBookmark("Private", "https://private-file.example/");
        check(rcPrivateFile(p.data + "/bookmarks.json"), "77c6954: bookmarks.json is 0600 after a save");
        check((QFile::permissions(p.data) & (QFile::ReadOther | QFile::ExeOther | QFile::ReadGroup | QFile::ExeGroup)) == 0,
              "c963f13: the data folder is 0700 after a save");
    }
    {
        // 3a48a1b: a bookmarks.json that is not a list is kept aside, not overwritten.
        RcProfile p;
        p.put("bookmarks.json", "{damaged");
        {
            Backend b;
            b.toggleBookmark("After", "https://after-damage.example/");
        }
        const QStringList kept = QDir(p.data).entryList({"bookmarks.json.corrupt-*"}, QDir::Files);
        check(kept.size() == 1 && p.read(kept.value(0)) == "{damaged",
              "3a48a1b: a damaged bookmarks.json is kept as bookmarks.json.corrupt-*");
    }
    {
        // Unbookmarkable internal URLs are ignored; openPath checks existence cleanly without creating files.
        RcProfile p;
        Backend b;
        b.toggleBookmark("Empty", "");
        b.toggleBookmark("Blank", "about:blank");
        b.toggleBookmark("Srcdoc", "about:srcdoc");
        b.toggleBookmark("Home", "qrc:/home.html");
        check(!b.isBookmarked("") && !b.isBookmarked("about:blank") && !b.isBookmarked("about:srcdoc")
                  && !b.isBookmarked("qrc:/home.html"),
              "toggleBookmark ignores empty, about:* and qrc:* URLs");

        QStringList normalNotices;
        QObject::connect(&b, &Backend::notice, [&](const QString &msg) { normalNotices << msg; });
        const QString missingDir = p.data + "/missing-blocklists";
        check(!b.openPath(missingDir), "openPath returns false for missing directory");
        check(!QFileInfo::exists(missingDir), "openPath does not create missing directory");
        check(normalNotices == QStringList{"Folder does not exist yet"},
              "openPath emits honest notice for missing directory in normal mode");

        Backend priv(true);
        QStringList privNotices;
        QObject::connect(&priv, &Backend::notice, [&](const QString &msg) { privNotices << msg; });
        check(!priv.openPath(missingDir), "private openPath returns false for missing directory");
        check(!QFileInfo::exists(missingDir), "private openPath never creates files or directories");
        check(privNotices == QStringList{"Folder does not exist yet (not created in a private window)"},
              "private openPath emits honest private-mode notice");
    }
}

// A file replaced by rename leaves a reader that opened the old one with the old bytes; a file
// truncated and rewritten in place does not, and a crash mid-write would leave it cut short.
void rcAtomicChecks() {
    RcProfile p;
    Backend b;
    b.recordVisit("https://first-visit.example/", "First");
    b.flushHistory();
    b.toggleBookmark("First", "https://first-bookmark.example/");
    QFile history(p.data + "/history.json");
    QFile bookmarks(p.data + "/bookmarks.json");
    check(history.open(QIODevice::ReadOnly) && bookmarks.open(QIODevice::ReadOnly), "open the saved files");
    const QByteArray historyBefore = history.readAll();
    const QByteArray bookmarksBefore = bookmarks.readAll();
    b.recordVisit("https://second-visit.example/", "Second");
    b.flushHistory();
    b.toggleBookmark("Second", "https://second-bookmark.example/");
    history.seek(0);
    bookmarks.seek(0);
    check(historyBefore.contains("first-visit") && history.readAll() == historyBefore,
          "a23b2ab: history.json is replaced whole (rename), not rewritten in place");
    check(bookmarksBefore.contains("first-bookmark") && bookmarks.readAll() == bookmarksBefore,
          "a23b2ab: bookmarks.json is replaced whole (rename), not rewritten in place");
    check(p.read("history.json").contains("second-visit") && p.read("bookmarks.json").contains("second-bookmark"),
          "the new contents are on disk (baseline)");
}

void rcSessionChecks() {
    // The tabs are saved by Windows::save through Session::save, and read back at the next
    // start by Session::decode (the old Backend::saveSession path is gone).
    RcProfile p;
    Session::State st;
    st.windows.append({{"https://tab-one.example/", "https://tab-two.example/"}, 1, 0, 0});
    check(Session::save(p.data + "/session.json", st), "42a170d: the session file is written");
    QFile saved(p.data + "/session.json");
    const Session::State again = Session::decode(saved.open(QIODevice::ReadOnly) ? saved.readAll() : QByteArray(),
                                                 "qrc:/home.html");
    check(again.windows.size() == 1
              && again.windows[0].urls == QStringList{"https://tab-one.example/", "https://tab-two.example/"}
              && again.windows[0].index == 1,
          "42a170d: the open tabs and the current one come back at the next start");
    check(rcPrivateFile(p.data + "/session.json"), "42a170d: session.json is 0600");
}

void rcResourceChecks() {
    Backend b(true);
    check(b.readResource(":/home.html").contains("<"), "readResource reads the app's own files (baseline)");
    // A file outside the app that surely exists and has content, so an empty answer means refused.
    QTemporaryDir dir;
    const QString outside = dir.path() + "/outside.txt";
    QFile f(outside);
    const bool made = dir.isValid() && f.open(QIODevice::WriteOnly) && f.write("outside the app\n") > 0;
    f.close();
    check(made && QFile(outside).size() > 0, "77c6954: the outside file exists (baseline)");
    check(b.readResource(outside).isEmpty() && b.readResource(QUrl::fromLocalFile(outside).toString()).isEmpty()
              && b.readResource("qrc:/../.." + outside).isEmpty(),
          "77c6954: readResource does not read files outside the app");
}

void rcAddressChecks() {
    Backend b(true);
    for (const QString &typed : {QStringLiteral("3.14"), QStringLiteral("v1.2"), QStringLiteral("foo..bar")})
        check(b.normalizeUrl(typed).startsWith("https://duckduckgo.com/?q="),
              "c963f13: \"" + typed + "\" is searched, not opened: " + b.normalizeUrl(typed));
}

// --- Clicks for link hints -----------------------------------------------------------------

// Records the presses that reach it: stands in for anything the browser draws over a page.
class RcProbe : public QQuickItem {
public:
    int presses = 0;
    RcProbe() { setAcceptedMouseButtons(Qt::LeftButton); }

protected:
    void mousePressEvent(QMouseEvent *event) override {
        ++presses;
        event->accept();
    }
};

void rcClickChecks() {
    Backend b(true);
    QQuickWindow window;  // never shown: the offscreen platform, no surface
    window.resize(300, 300);
    QQuickItem view(window.contentItem());  // a view with no WebEngine input item in it
    view.setSize(QSizeF(300, 300));
    RcProbe overlay;
    overlay.setParentItem(window.contentItem());
    overlay.setSize(QSizeF(300, 300));
    overlay.setZ(10);
    checkEq(b.clickAt(&view, 50, 50), "noinput", "013a0a3: a view without an input item says noinput, not refused");
    check(overlay.presses == 0, "8bc12b6: a hint click never reaches an item drawn over the page");
    checkEq(b.clickAt(&view, 500, 50), "refused", "013a0a3: a point outside the view is refused");
    checkEq(b.clickAt(nullptr, 1, 1), "refused", "013a0a3: no view is refused");
    view.setVisible(false);
    checkEq(b.clickAt(&view, 50, 50), "refused", "013a0a3: a hidden view is refused");
}

// --- Vault ---------------------------------------------------------------------------------

QString rcRunFill(const QString &script, const QString &documentOrigin) {
    QJSEngine js;
    js.evaluate("var filled = ''; var location = {origin: " + QString::fromUtf8(QJsonDocument(QJsonArray{documentOrigin}).toJson(QJsonDocument::Compact)).mid(1).chopped(1)
                + "}; function __ndFill(user, pass) { filled = user + '/' + pass; }");
    const QJSValue result = js.evaluate(script);
    if (result.isError())
        return "error: " + result.toString();
    return js.globalObject().property("filled").toString();
}

void rcVaultChecks() {
    QTemporaryDir dir;
    const QByteArray key(32, '\x42');
    {
        auto v = Vault::openWithKey(dir.path() + "/fill.vault", key, false);
        check(v->upsertLogin("https://a.example", "alice", "pw1"), "store a login (baseline)");
        const QString script = v->fillScript("https://a.example", "", false);
        check(!script.isEmpty(), "a fill script for the login's own origin (baseline)");
        checkEq(rcRunFill(script, "https://a.example"), "alice/pw1", "the fill script fills on its own origin (baseline)");
        checkEq(rcRunFill(script, "https://evil.example"), "",
                "7d0ef5e: the fill script does not fill a document that moved to another origin");
        check(v->sameOrigin("https://a.example/login", "https://a.example/x?y")
                  && !v->sameOrigin("https://a.example/", "https://evil.example/")
                  && !v->sameOrigin("about:blank", "about:blank"),
              "7d0ef5e: sameOrigin compares origins and refuses opaque ones");
    }
    {
        // c963f13: a save that cannot be written leaves the list as it was.
        const QString path = dir.path() + "/rollback.vault";
        auto v = Vault::openWithKey(path, key, false);
        check(v->available(), "an empty vault opens (baseline)");
        QDir().mkpath(path);  // the vault file can no longer be written
        const bool saved = v->save("https://roll.example/login", "bob", "pw2");
        check(!saved && v->list("").isEmpty(), QString("c963f13: a failed vault write is rolled back (saved=%1, entries=%2)")
                                               .arg(saved).arg(v->list("").size()));
    }
}

// --- Importer ------------------------------------------------------------------------------

QVariantMap rcImport(Importer &importer, const std::function<void()> &start) {
    QVariantMap res;
    QEventLoop loop;
    const auto connection = QObject::connect(&importer, &Importer::importFinished, &loop, [&](const QVariantMap &r) {
        res = r;
        loop.quit();
    });
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    start();
    loop.exec();
    QObject::disconnect(connection);
    return res;
}

QByteArray rcChromiumV10(const QByteArray &plain) {
    unsigned char keyBytes[16];
    PKCS5_PBKDF2_HMAC("peanuts", 7, reinterpret_cast<const unsigned char *>("saltysalt"), 9, 1, EVP_sha1(), 16, keyBytes);
    const QByteArray iv(16, ' ');
    QByteArray out(plain.size() + 32, 0);
    int len = 0, total = 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    EVP_EncryptInit_ex(ctx, EVP_aes_128_cbc(), nullptr, keyBytes, reinterpret_cast<const unsigned char *>(iv.constData()));
    EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char *>(out.data()), &len,
                      reinterpret_cast<const unsigned char *>(plain.constData()), int(plain.size()));
    total = len;
    EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(out.data()) + total, &len);
    total += len;
    EVP_CIPHER_CTX_free(ctx);
    return "v10" + out.left(total);
}

void rcImporterChecks() {
    QTemporaryDir dir;
    auto vault = Vault::openWithKey(dir.path() + "/import.vault", QByteArray(32, '\x24'), false);
    {
        // 3a48a1b: a Bookmarks file that is there but damaged is reported, not counted as 0.
        const QString profile = dir.path() + "/damaged-profile";
        rcWrite(profile + "/Bookmarks", "{damaged");
        Backend backend(true);
        Importer importer(&backend, vault.get());
        const QVariantMap res = rcImport(importer, [&] { importer.importSource("chromium|" + profile, false); });
        check(!res.value("ok").toBool() && res.value("message").toString().contains("bookmarks could not be read"),
              "3a48a1b: a damaged Chromium Bookmarks file is reported as unreadable: " + res.value("message").toString());
    }
    {
        // 3a48a1b: a v10 password that decrypts to bytes that are not UTF-8 is not stored.
        const QString profile = dir.path() + "/v10-profile";
        QDir().mkpath(profile);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "rc-login-data");
            db.setDatabaseName(profile + "/Login Data");
            check(db.open(), "create Login Data fixture");
            QSqlQuery q(db);
            q.exec("CREATE TABLE logins (origin_url TEXT, username_value TEXT, password_value BLOB, blacklisted_by_user INTEGER)");
            const auto add = [&](const QString &origin, const QString &user, const QByteArray &blob) {
                q.prepare("INSERT INTO logins VALUES (?, ?, ?, 0)");
                q.addBindValue(origin);
                q.addBindValue(user);
                q.addBindValue(blob);
                check(q.exec(), "insert login fixture");
            };
            add("https://good-v10.example/", "gina", rcChromiumV10("goodpass"));
            add("https://bad-v10.example/", "bert", rcChromiumV10(QByteArray("\xff\xfe\xfd\xc3", 4)));
            db.close();
        }
        QSqlDatabase::removeDatabase("rc-login-data");
        Backend backend(true);
        Importer importer(&backend, vault.get());
        rcImport(importer, [&] { importer.importSource("brave|" + profile, false); });
        check(vault->list("").isEmpty(), "a browsing data import leaves logins alone");
        rcImport(importer, [&] { importer.importSource("helium|" + profile, true); });
        check(vault->list("").isEmpty(), "Helium only imports bookmarks and history");
        const QVariantMap res = rcImport(importer, [&] { importer.importSource("chromium|" + profile, true); });
        const QString message = res.value("message").toString();
        check(vault->list("good-v10").size() == 1, "a valid v10 password is imported (baseline): " + message);
        check(vault->list("bad-v10").isEmpty() && message.contains("1 password could not be decrypted"),
              "3a48a1b: a v10 password that is not UTF-8 counts as not decrypted: " + message);
    }
    {
        // c963f13: a CSV over 20 MiB is refused before it is read.
        const QString csv = dir.path() + "/huge.csv";
        {
            QFile f(csv);
            check(f.open(QIODevice::WriteOnly), "write large CSV fixture");
            f.write("url,username,password\n");
            const QByteArray row = "https://big.example/,user,pass\n";
            for (qint64 written = 0; written <= 20 * 1024 * 1024; written += row.size())
                f.write(row);
        }
        Backend backend(true);
        Importer importer(&backend, vault.get());
        const QVariantMap res = rcImport(importer, [&] { importer.importPasswordsCsv(csv); });
        check(!res.value("ok").toBool() && res.value("message").toString().contains("too large"),
              "c963f13: a CSV over 20 MiB is refused: " + res.value("message").toString());
        QFile::remove(csv);
    }
}

// --- Ad blocker ----------------------------------------------------------------------------

void rcAdblockChecks() {
    BlockRules rules;
    rules.parseList("hotjar.com\n");
    check(!blocks(rules, "https://static.hotjar.com/c.js", "https://insights.hotjar.com/", adfilter::Script),
          "3a48a1b: insights.hotjar.com may load static.hotjar.com (the listed domain's own site)");
    check(blocks(rules, "https://static.hotjar.com/c.js", "https://news.example/", adfilter::Script),
          "static.hotjar.com is still blocked on another site (baseline)");
}

// --- Theme ---------------------------------------------------------------------------------

void rcThemeChecks() {
    QTemporaryDir dir;
    {
        // 4d9d153: a theme package keeps colors.toml at the top level and may use the *_bg names.
        const QString flat = dir.path() + "/flat-package";
        rcWrite(flat + "/colors.toml", "background = \"#123456\"\nforeground = \"#f0f0f0\"\nlighter_bg = \"#234567\"\n");
        Theme t(flat);
        checkEq(t.background(), "#123456", "4d9d153: colors.toml at a theme package's top level is read");
        checkEq(t.surface(), "#234567", "4d9d153: lighter_bg names the surface");
    }
    {
        // c963f13: a mid-grey background without a mode line is light (WCAG .179, not .5).
        const QString grey = dir.path() + "/grey";
        rcWrite(grey + "/theme/colors.toml", "background = \"#8a8a8a\"\nforeground = \"#101010\"\n");
        Theme t(grey);
        check(!t.dark(), "c963f13: a #8a8a8a background without a mode line is a light theme");
    }
    {
        // 7925183: hyprctl runs once at start (and on a theme change), not every second.
        const QString themeDir = dir.path() + "/hypr-theme";
        rcWrite(themeDir + "/theme/colors.toml", "background = \"#101010\"\nforeground = \"#f0f0f0\"\n");
        // Outside the theme's parent folder, which the theme watches: a write there is a reload.
        QTemporaryDir bin;
        const QString stub = bin.path() + "/hyprctl";
        const QString count = bin.path() + "/hyprctl-runs";
        rcWrite(stub, ("#!/bin/sh\necho run >> '" + count + "'\necho '{\"int\": 7}'\n").toUtf8());
        QFile::setPermissions(stub, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Theme t(themeDir, nullptr, stub);
        QEventLoop loop;
        QTimer::singleShot(2300, &loop, &QEventLoop::quit);
        loop.exec();
        QFile runs(count);
        const int calls = runs.open(QIODevice::ReadOnly) ? int(runs.readAll().count('\n')) : 0;
        check(t.radius() == 7, QString("hyprctl's rounding is read at start (baseline), got %1").arg(t.radius()));
        check(calls == 1, QString("7925183: hyprctl ran %1 times in 2.3 s, once is right").arg(calls));
    }
}

void regressionCppChecks(const QString &dataDir) {
    Q_UNUSED(dataDir);  // every check here makes its own empty profile
    rcFishChecks();
    rcBookmarkChecks();
    rcAtomicChecks();
    rcSessionChecks();
    rcResourceChecks();
    rcAddressChecks();
    rcClickChecks();
    rcVaultChecks();
    rcImporterChecks();
    rcAdblockChecks();
    rcThemeChecks();
}
