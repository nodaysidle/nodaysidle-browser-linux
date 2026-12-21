#include "importer.h"

#include "backend.h"
#include "vault.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtConcurrent/QtConcurrentRun>
#include <QUrl>
#include <memory>
#include <openssl/crypto.h>
#include <openssl/evp.h>

namespace {

struct BrowserKind {
    QString key;
    QString name;
    QString root;         // relative to the home folder
    bool firefox;
    QString keyringApp;   // the "application" attribute of the Chromium "Safe Storage" keyring item
};

const QList<BrowserKind> &kinds() {
    static const QList<BrowserKind> list{
        {"chrome", "Chrome", ".config/google-chrome", false, "chrome"},
        {"chromium", "Chromium", ".config/chromium", false, "chromium"},
        {"brave", "Brave", ".config/BraveSoftware/Brave-Browser", false, "brave"},
        {"helium", "Helium", ".config/net.imput.helium", false, {}},
        {"edge", "Edge", ".config/microsoft-edge", false, "microsoft-edge"},
        {"vivaldi", "Vivaldi", ".config/vivaldi", false, "vivaldi"},
        {"opera", "Opera", ".config/opera", false, "opera"},
        {"firefox", "Firefox", ".mozilla/firefox", true, {}},
        {"zen", "Zen", ".zen", true, {}},
        {"zen2", "Zen", ".config/zen", true, {}},
        {"librewolf", "LibreWolf", ".librewolf", true, {}},
        {"floorp", "Floorp", ".floorp", true, {}},
        {"waterfox", "Waterfox", ".waterfox", true, {}},
    };
    return list;
}

constexpr int maxHistory = 5000;

struct Profile {
    QString dir;
    QString name;
};

QList<Profile> chromiumProfiles(const QString &root) {
    QJsonObject cache;
    QFile state(root + "/Local State");
    if (state.open(QIODevice::ReadOnly))
        cache = QJsonDocument::fromJson(state.readAll()).object().value("profile").toObject().value("info_cache").toObject();
    QList<Profile> profiles;
    static const QRegularExpression profileDir("^(Default|Profile \\d+)$");
    for (const QString &name : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (!profileDir.match(name).hasMatch())
            continue;
        const QString dir = root + "/" + name;
        if (!QFileInfo::exists(dir + "/Bookmarks") && !QFileInfo::exists(dir + "/History") && !QFileInfo::exists(dir + "/Login Data"))
            continue;
        const QString shown = cache.value(name).toObject().value("name").toString();
        profiles.append({dir, shown.isEmpty() ? name : shown});
    }
    return profiles;
}

QList<Profile> firefoxProfiles(const QString &root) {
    QList<Profile> profiles;
    QSettings ini(root + "/profiles.ini", QSettings::IniFormat);
    QSet<QString> seen;
    for (const QString &group : ini.childGroups()) {
        if (!group.startsWith("Profile"))
            continue;
        ini.beginGroup(group);
        const QString path = ini.value("Path").toString();
        const bool relative = ini.value("IsRelative", 1).toInt() == 1;
        const QString name = ini.value("Name", path).toString();
        ini.endGroup();
        const QString dir = QDir::cleanPath(relative ? root + "/" + path : path);
        if (!path.isEmpty() && !seen.contains(dir) && QFileInfo::exists(dir + "/places.sqlite")) {
            seen.insert(dir);
            profiles.append({dir, name});
        }
    }
    return profiles;
}

// Browsers keep their databases locked while they run, so read a private copy (with its journal).
// A profile without the file has nothing of that kind, which is not a failure; a file that is
// there but cannot be copied, opened or queried sets *failed, so "0 found" is never reported
// for data that was not read.
QList<QVariantList> readRows(const QString &dbFile, const QString &sql, int columns, bool *failed) {
    return Importer::readSqliteRows(dbFile, sql, columns, failed);
}

void cleanse(QByteArray &bytes) {
    if (!bytes.isEmpty())
        OPENSSL_cleanse(bytes.data(), static_cast<size_t>(bytes.size()));
}

void collectChromiumBookmarks(const QJsonObject &node, QVariantList *out) {
    if (node.value("type").toString() == "url") {
        out->append(QVariantMap{{"title", node.value("name").toString()}, {"url", node.value("url").toString()}});
        return;
    }
    for (const auto &child : node.value("children").toArray())
        collectChromiumBookmarks(child.toObject(), out);
}

QByteArray pbkdf2(const QByteArray &password) {
    QByteArray key(16, 0);
    PKCS5_PBKDF2_HMAC(password.constData(), password.size(), reinterpret_cast<const unsigned char *>("saltysalt"), 9, 1,
                      EVP_sha1(), key.size(), reinterpret_cast<unsigned char *>(key.data()));
    return key;
}

bool decryptChromium(const QByteArray &key, const QByteArray &cipher, QString *plain) {
    const QByteArray iv(16, ' ');
    QByteArray out(cipher.size() + 16, 0);
    int len = 0;
    int total = 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
        return false;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_128_cbc(), nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                                 reinterpret_cast<const unsigned char *>(iv.constData())) == 1
        && EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char *>(out.data()), &len,
                             reinterpret_cast<const unsigned char *>(cipher.constData()), cipher.size()) == 1;
    total = len;
    ok = ok && EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(out.data()) + total, &len) == 1;
    total += len;
    EVP_CIPHER_CTX_free(ctx);
    // A wrong key still ends in valid padding about once in 256 tries. What comes out then is
    // noise, not text, and must not be stored as a password.
    ok = ok && QByteArrayView(out.constData(), total).isValidUtf8();
    if (ok)
        *plain = QString::fromUtf8(out.constData(), total);
    cleanse(out);
    return ok;
}

QByteArray keyringPassword(const QString &application) {
    QProcess process;
    process.start("secret-tool", {"lookup", "application", application});
    if (!process.waitForStarted(2000) || !process.waitForFinished(30000) || process.exitCode() != 0)
        return {};
    return process.readAllStandardOutput();
}

QList<QStringList> parseCsvImpl(const QString &text) {
    QList<QStringList> rows;
    QStringList row;
    QString field;
    bool quoted = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (quoted) {
            if (c == '"' && i + 1 < text.size() && text[i + 1] == '"') {
                field += '"';
                ++i;
            } else if (c == '"') {
                quoted = false;
            } else {
                field += c;
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            row.append(field);
            field.clear();
        } else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
                ++i;
            row.append(field);
            field.clear();
            if (!(row.size() == 1 && row.first().isEmpty()))
                rows.append(row);
            row.clear();
        } else {
            field += c;
        }
    }
    if (!field.isEmpty() || !row.isEmpty()) {
        row.append(field);
        rows.append(row);
    }
    return rows;
}

int columnOf(const QStringList &header, const QStringList &names) {
    for (const QString &name : names) {
        const int index = header.indexOf(name);
        if (index >= 0)
            return index;
    }
    return -1;
}

QString count(int n, const QString &singular, const QString &plural) {
    return QLocale(QLocale::English).toString(n) + " " + (n == 1 ? singular : plural);
}

// Everything the worker produces. Nothing here touches Backend or Vault: those are
// GUI-thread objects, so the results are applied after the future finishes.
struct Gathered {
    bool ok = true;
    QString error;
    QString name;
    QVariantList bookmarks;
    QVariantList history;
    QList<Vault::Login> logins;
    int undecryptable = 0;
    bool firefox = false;
    // Kinds of data ("bookmarks", "history", "passwords") that were there but could not be read.
    QStringList unreadable;
};

// "history", "bookmarks and history", "bookmarks, history and passwords".
QString listWords(const QStringList &words) {
    if (words.size() < 2)
        return words.join(QString());
    return words.mid(0, words.size() - 1).join(", ") + " and " + words.last();
}

Gathered gatherSource(const BrowserKind &kind, const QString &dir, bool includeLogins) {
    Gathered g;
    g.name = kind.name;
    g.firefox = kind.firefox;

    bool failed = false;
    if (kind.firefox) {
        for (const auto &row : readRows(dir + "/places.sqlite",
                 "SELECT p.url, b.title FROM moz_bookmarks b JOIN moz_places p ON p.id = b.fk "
                 "WHERE b.type = 1 AND (p.url LIKE 'http://%' OR p.url LIKE 'https://%')", 2, &failed))
            g.bookmarks.append(QVariantMap{{"url", row[0].toString()}, {"title", row[1].toString()}});
        if (failed)
            g.unreadable.append("bookmarks");
        failed = false;
        for (const auto &row : readRows(dir + "/places.sqlite",
                 QString("SELECT url, title, last_visit_date FROM moz_places WHERE last_visit_date IS NOT NULL "
                         "AND (url LIKE 'http://%' OR url LIKE 'https://%') ORDER BY last_visit_date DESC LIMIT %1").arg(maxHistory), 3, &failed))
            g.history.append(QVariantMap{{"url", row[0].toString()}, {"title", row[1].toString()},
                                         {"time", row[2].toLongLong() / 1000000}});
        if (failed)
            g.unreadable.append("history");
        return g;
    }

    QFile file(dir + "/Bookmarks");
    if (file.exists()) {
        const QJsonDocument doc = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll())
                                                                 : QJsonDocument();
        if (doc.isObject()) {
            const QJsonObject roots = doc.object().value("roots").toObject();
            for (const auto &root : roots)
                if (root.isObject())
                    collectChromiumBookmarks(root.toObject(), &g.bookmarks);
        } else {
            g.unreadable.append("bookmarks");
        }
    }
    // Chromium counts microseconds from 1601-01-01.
    for (const auto &row : readRows(dir + "/History",
             QString("SELECT url, title, last_visit_time FROM urls WHERE last_visit_time > 0 "
                     "AND (url LIKE 'http://%' OR url LIKE 'https://%') ORDER BY last_visit_time DESC LIMIT %1").arg(maxHistory), 3, &failed))
        g.history.append(QVariantMap{{"url", row[0].toString()}, {"title", row[1].toString()},
                                     {"time", row[2].toLongLong() / 1000000 - 11644473600LL}});
    if (failed)
        g.unreadable.append("history");

    // Browsing-data-only imports never open a login database or query a keyring.
    if (!includeLogins || kind.keyringApp.isEmpty())
        return g;

    failed = false;
    const auto rows = readRows(dir + "/Login Data",
        "SELECT origin_url, username_value, password_value FROM logins "
        "WHERE blacklisted_by_user = 0 AND length(password_value) > 0", 3, &failed);
    if (failed)
        g.unreadable.append("passwords");
    QByteArray keyringKey;
    QByteArray v10Key;
    QByteArray v11Key;
    bool keyringTried = false;
    for (const auto &row : rows) {
        const QByteArray blob = row[2].toByteArray();
        const bool v11 = blob.startsWith("v11");
        if (!blob.startsWith("v10") && !v11) {
            ++g.undecryptable;
            continue;
        }
        if (v11 && !keyringTried) {
            keyringKey = keyringPassword(kind.keyringApp);
            keyringTried = true;
            if (!keyringKey.isEmpty()) {
                v11Key = pbkdf2(keyringKey);
                cleanse(keyringKey);
                keyringKey.clear();
            }
        }
        if (v11 && v11Key.isEmpty()) {
            ++g.undecryptable;
            continue;
        }
        if (!v11 && v10Key.isEmpty())
            v10Key = pbkdf2(QByteArray("peanuts"));
        QString password;
        if (decryptChromium(v11 ? v11Key : v10Key, blob.mid(3), &password))
            g.logins.append({row[0].toString(), row[1].toString(), password});
        else
            ++g.undecryptable;
    }
    cleanse(keyringKey);
    cleanse(v10Key);
    cleanse(v11Key);
    return g;
}

Gathered gatherCsv(const QString &path) {
    Gathered g;
    // Only a regular file: a FIFO would block this thread for good, and /dev/zero reports
    // a size of 0 and never ends.
    if (!QFileInfo(path).isFile()) {
        g.ok = false;
        g.error = "That is not a file that can be imported.";
        return g;
    }
    constexpr qint64 maxCsv = 20 * 1024 * 1024;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        g.ok = false;
        g.error = "That file could not be opened.";
        return g;
    }
    const QByteArray bytes = file.read(maxCsv + 1);
    if (bytes.size() > maxCsv) {
        g.ok = false;
        g.error = "That CSV file is too large to import.";
        return g;
    }
    QString content = QString::fromUtf8(bytes);
    if (content.startsWith(QChar(0xFEFF)))
        content.remove(0, 1);
    const QList<QStringList> rows = Importer::parseCsv(content);
    if (rows.size() < 2) {
        g.ok = false;
        g.error = "That file has no passwords in it.";
        return g;
    }

    QStringList header;
    for (const QString &name : rows.first())
        header.append(name.trimmed().toLower());
    const int url = columnOf(header, {"url", "login_uri", "origin", "website", "web site", "site"});
    const int user = columnOf(header, {"username", "login_username", "user", "login", "email"});
    const int pass = columnOf(header, {"password", "login_password"});
    if (url < 0 || pass < 0) {
        g.ok = false;
        g.error = "That does not look like a passwords export. It needs url and password columns.";
        return g;
    }

    for (int i = 1; i < rows.size(); ++i) {
        const QStringList &row = rows[i];
        if (row.size() <= std::max(url, pass))
            continue;
        g.logins.append({row[url].trimmed(), user >= 0 && user < row.size() ? row[user] : QString(), row[pass]});
    }
    return g;
}

}  // namespace

Importer::Importer(Backend *backend, Vault *vault, QObject *parent) : QObject(parent), m_backend(backend), m_vault(vault) {}

Importer::~Importer() {
    m_running.waitForFinished();
}

QList<QStringList> Importer::parseCsv(const QString &text) {
    return parseCsvImpl(text);
}

QList<QVariantList> Importer::readSqliteRows(const QString &dbFile, const QString &sql, int columns, bool *failed) {
    QList<QVariantList> rows;
    if (!QFileInfo::exists(dbFile))
        return rows;
    if (failed)
        *failed = true;
    QTemporaryDir temp;
    if (!temp.isValid())
        return rows;
    const QString copy = temp.filePath(QStringLiteral("db.sqlite"));
    if (!QFile::copy(dbFile, copy))
        return rows;
    bool needsWritableCopy = false;
    for (const char *suffix : {"-journal", "-wal", "-shm"}) {
        const QFileInfo sidecar(dbFile + QLatin1String(suffix));
        if (!sidecar.exists())
            continue;
        // Skip an empty rollback journal left after a clean shutdown.
        if (QLatin1String(suffix) == QLatin1String("-journal") && sidecar.size() == 0)
            continue;
        const QString dest = copy + QLatin1String(suffix);
        if (QFile::copy(sidecar.filePath(), dest)) {
            if (QLatin1String(suffix) == QLatin1String("-wal")
                || (sidecar.size() > 0 && QLatin1String(suffix) != QLatin1String("-shm")))
                needsWritableCopy = true;
        }
    }
    if (needsWritableCopy) {
        const auto rw = QFile::ReadOwner | QFile::WriteOwner;
        QFile::setPermissions(copy, rw);
        for (const char *suffix : {"-journal", "-wal", "-shm"}) {
            const QString dest = copy + QLatin1String(suffix);
            if (QFileInfo::exists(dest))
                QFile::setPermissions(dest, rw);
        }
    }

    const QString connection = QStringLiteral("nodaysidle-import-%1").arg(reinterpret_cast<quintptr>(&rows));
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        db.setDatabaseName(copy);
        if (!needsWritableCopy)
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (db.open()) {
            QSqlQuery query(db);
            if (query.exec(sql)) {
                while (query.next()) {
                    QVariantList row;
                    for (int i = 0; i < columns; ++i)
                        row.append(query.value(i));
                    rows.append(row);
                }
                if (failed)
                    *failed = false;
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connection);
    return rows;
}

QVariantList Importer::sources() const {
    QVariantList result;
    for (const BrowserKind &kind : kinds()) {
        const QString root = QDir::homePath() + "/" + kind.root;
        if (!QFileInfo(root).isDir())
            continue;
        const QList<Profile> profiles = kind.firefox ? firefoxProfiles(root) : chromiumProfiles(root);
        for (const Profile &profile : profiles) {
            const QString label = profiles.size() > 1 || profile.name != "Default" ? kind.name + " (" + profile.name + ")" : kind.name;
            result.append(QVariantMap{{"id", kind.key + "|" + profile.dir}, {"label", label},
                                      {"includesLogins", !kind.keyringApp.isEmpty()}});
        }
    }
    return result;
}

void Importer::setImporting(bool importing) {
    if (m_importing == importing)
        return;
    m_importing = importing;
    emit importingChanged();
}

void Importer::finish(const QVariantMap &result) {
    setImporting(false);
    emit importFinished(result);
}

void Importer::importSource(const QString &id, bool includeLogins) {
    if (m_importing)
        return;
    const int bar = id.indexOf('|');
    const QString key = id.left(bar);
    const QString dir = id.mid(bar + 1);
    const BrowserKind *kind = nullptr;
    for (const BrowserKind &candidate : kinds())
        if (candidate.key == key)
            kind = &candidate;
    if (!kind || bar < 0 || !QFileInfo(dir).isDir()) {
        finish({{"ok", false}, {"message", "That browser profile is no longer there."}});
        return;
    }

    const BrowserKind chosen = *kind;
    auto gathered = std::make_shared<Gathered>();
    setImporting(true);
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher, gathered]() {
        watcher->deleteLater();
        const Gathered &g = *gathered;
        if (!g.ok) {
            finish({{"ok", false}, {"message", g.error}});
            return;
        }
        if (!g.unreadable.isEmpty() && g.bookmarks.isEmpty() && g.history.isEmpty() && g.logins.isEmpty()
            && g.undecryptable == 0) {
            finish({{"ok", false}, {"message", "Nothing was imported from " + g.name + ": its "
                                                   + listWords(g.unreadable) + " could not be read."}});
            return;
        }
        const int bookmarkCount = m_backend->addImportedBookmarks("Imported from " + g.name, g.bookmarks);
        const int historyCount = m_backend->addImportedHistory(g.history);
        const int passwordCount = m_vault->addImported(g.logins);
        const bool vaultWriteFailed = passwordCount < 0;

        // A count is only given for what was read: "0 history entries" would be untrue for a
        // history file that could not be opened.
        QStringList parts;
        if (!g.unreadable.contains("bookmarks"))
            parts.append(count(bookmarkCount, "bookmark", "bookmarks"));
        if (!g.unreadable.contains("history"))
            parts.append(count(historyCount, "history entry", "history entries"));
        if (!g.logins.isEmpty() || g.undecryptable > 0)
            parts.append(count(std::max(passwordCount, 0), "password", "passwords"));
        QString message = "Imported from " + g.name + (parts.isEmpty() ? QString() : ": " + parts.join(", ")) + ".";
        if (!g.unreadable.isEmpty())
            message += " Its " + listWords(g.unreadable) + " could not be read.";
        if (vaultWriteFailed)
            message += " Passwords were not saved: the vault file could not be written.";
        if (!g.logins.isEmpty() && !m_vault->available())
            message += " Passwords were skipped: " + m_vault->problem();
        if (g.undecryptable > 0)
            message += " " + count(g.undecryptable, "password", "passwords") + " could not be decrypted.";
        if (g.firefox)
            message += " For passwords, export them from " + g.name + " as CSV and use Import CSV.";
        finish({{"ok", true}, {"message", message}});
    });
    m_running = QtConcurrent::run([gathered, chosen, dir, includeLogins]() {
        *gathered = gatherSource(chosen, dir, includeLogins);
    });
    watcher->setFuture(m_running);
}

void Importer::importPasswordsCsv(const QString &fileOrUrl) {
    if (m_importing)
        return;
    if (!m_vault->available()) {
        finish({{"ok", false}, {"message", m_vault->problem()}});
        return;
    }
    const QString path = fileOrUrl.startsWith("file:") ? QUrl(fileOrUrl).toLocalFile() : fileOrUrl;
    auto gathered = std::make_shared<Gathered>();
    setImporting(true);
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher, gathered]() {
        watcher->deleteLater();
        if (!gathered->ok) {
            finish({{"ok", false}, {"message", gathered->error}});
            return;
        }
        const int added = m_vault->addImported(gathered->logins);
        if (added < 0) {
            finish({{"ok", false}, {"message", "Nothing was imported: the password vault could not be written."}});
            return;
        }
        finish({{"ok", true}, {"message", "Imported " + count(added, "password", "passwords") + " (" +
                                                 QString::number(gathered->logins.size() - added) +
                                                 " already saved or skipped)."}});
    });
    m_running = QtConcurrent::run([gathered, path]() { *gathered = gatherCsv(path); });
    watcher->setFuture(m_running);
}
