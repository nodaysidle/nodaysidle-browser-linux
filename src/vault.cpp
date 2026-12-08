#include "vault.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace {

const QByteArray magic = "NDV1";
constexpr int ivSize = 12;
constexpr int tagSize = 16;

QByteArray randomBytes(int count) {
    QByteArray bytes(count, 0);
    // A zero key, IV or nonce would silently break the vault and the login message check.
    if (RAND_bytes(reinterpret_cast<unsigned char *>(bytes.data()), count) != 1)
        qFatal("OpenSSL could not produce random bytes");
    return bytes;
}

void cleanse(QByteArray &bytes) {
    if (!bytes.isEmpty())
        OPENSSL_cleanse(bytes.data(), static_cast<size_t>(bytes.size()));
}

// The script checks the origin of the document it runs in. A tab can start loading
// another site between the request and this answer, and the login must not reach that one.
QString makeFillScript(const Vault::Login &login, bool fillUsernameOnly, const QString &documentOrigin) {
    const QJsonArray args{documentOrigin, login.username,
                          fillUsernameOnly ? QJsonValue(QJsonValue::Null) : QJsonValue(login.password)};
    return "(function (origin, user, pass) { if (location.origin === origin) __ndFill(user, pass); }).apply(null, "
           + QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)).replace("</", "<\\/") + ")";
}

}  // namespace

// A password filled into a plain-http page travels in clear text to anyone on the path,
// so only loopback is allowed there. Everything else needs https.
bool Vault::passwordFillAllowed(const QString &origin) {
    const int separator = origin.indexOf("://");
    const QString scheme = separator > 0 ? origin.left(separator) : QString();
    if (scheme == "https")
        return true;
    if (scheme != "http")
        return false;
    static const QRegularExpression loopback(R"(^http://(localhost|127\.0\.0\.1|\[::1\])(:\d+)?$)");
    return loopback.match(origin).hasMatch();
}

// File layout: magic, 12-byte IV, 16-byte GCM tag, ciphertext. The magic is authenticated too.
QByteArray Vault::seal(const QByteArray &key, const QByteArray &plain) {
    if (key.size() != 32)
        return QByteArray();
    const QByteArray iv = randomBytes(ivSize);
    QByteArray cipher(plain.size(), 0);
    QByteArray tag(tagSize, 0);
    int len = 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
        return QByteArray();
    bool ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                                 reinterpret_cast<const unsigned char *>(iv.constData())) == 1
        && EVP_EncryptUpdate(ctx, nullptr, &len, reinterpret_cast<const unsigned char *>(magic.constData()), magic.size()) == 1
        && EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char *>(cipher.data()), &len,
                             reinterpret_cast<const unsigned char *>(plain.constData()), plain.size()) == 1
        && EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(cipher.data()) + len, &len) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, tagSize, tag.data()) == 1;
    EVP_CIPHER_CTX_free(ctx);
    return ok ? magic + iv + tag + cipher : QByteArray();
}

bool Vault::unseal(const QByteArray &key, const QByteArray &blob, QByteArray *plain) {
    if (!plain || key.size() != 32 || blob.size() < magic.size() + ivSize + tagSize || !blob.startsWith(magic))
        return false;
    const QByteArray iv = blob.mid(magic.size(), ivSize);
    QByteArray tag = blob.mid(magic.size() + ivSize, tagSize);
    const QByteArray cipher = blob.mid(magic.size() + ivSize + tagSize);
    plain->resize(cipher.size());
    int len = 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
        return false;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                                 reinterpret_cast<const unsigned char *>(iv.constData())) == 1
        && EVP_DecryptUpdate(ctx, nullptr, &len, reinterpret_cast<const unsigned char *>(magic.constData()), magic.size()) == 1
        && EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char *>(plain->data()), &len,
                             reinterpret_cast<const unsigned char *>(cipher.constData()), cipher.size()) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, tagSize, tag.data()) == 1
        && EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(plain->data()) + len, &len) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        cleanse(*plain);
        plain->clear();
    }
    return ok;
}

Vault::Vault(DirectKeyTag, const QString &path, const QByteArray &key, QObject *parent, bool privateSession)
    : QObject(parent), m_path(path), m_keyKind(QStringLiteral("direct")),
      m_nonce(QString::fromLatin1(randomBytes(16).toHex())), m_maskKey(QString::fromLatin1(randomBytes(32).toHex())),
      m_privateSession(privateSession) {
    m_usedFlush.setSingleShot(true);
    m_usedFlush.setInterval(5000);
    connect(&m_usedFlush, &QTimer::timeout, this, &Vault::flushPending);
    if (key.size() != 32) {
        m_problem = "The vault key has an invalid length.";
        return;
    }
    m_key = key;
    finishUnlock();
}

std::unique_ptr<Vault> Vault::openWithKey(const QString &path, const QByteArray &key,
                                          bool privateSession, QObject *parent) {
    return std::unique_ptr<Vault>(new Vault(DirectKeyTag{}, path, key, parent, privateSession));
}

Vault::Vault(const QString &path, const QString &keyKind, QObject *parent, bool privateSession)
    : QObject(parent), m_path(path), m_keyKind(keyKind), m_nonce(QString::fromLatin1(randomBytes(16).toHex())),
      m_maskKey(QString::fromLatin1(randomBytes(32).toHex())), m_privateSession(privateSession) {
    // The keyring can sit locked behind its own password prompt, so it is opened
    // from the event loop: the window is on screen before secret-tool is even started.
    m_problem = "Unlocking the keyring…";
    m_usedFlush.setSingleShot(true);
    m_usedFlush.setInterval(5000);
    connect(&m_usedFlush, &QTimer::timeout, this, &Vault::flushPending);
    QTimer::singleShot(0, this, &Vault::unlock);
}

Vault::~Vault() {
    flushPending();
    if (m_keyring && m_keyring->state() != QProcess::NotRunning) {
        m_keyring->kill();
        m_keyring->waitForFinished(1000);
    }
    cleanse(m_key);
}

// A keyring that never answers (no Secret Service on D-Bus, a prompt nobody sees) would
// leave "Unlocking the keyring…" up for good. Two minutes leaves time to type a keyring
// password at its prompt; after that the vault says it is off instead of waiting forever.
void Vault::watchKeyring(QProcess *process) {
    m_keyring = process;
    QTimer::singleShot(120000, process, [process]() {
        if (process->state() != QProcess::NotRunning)
            process->kill();
    });
}

void Vault::flushPending() {
    m_usedFlush.stop();
    if (m_available && m_usedDirty)
        persist();
}

void Vault::unlock() {
    const QStringList attributes{"service", "nodaysidle-browser", "kind", m_keyKind};
    auto *lookup = new QProcess(this);
    watchKeyring(lookup);
    connect(lookup, &QProcess::errorOccurred, this, [this, lookup](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        lookup->deleteLater();
        m_problem = "Saved passwords need the secret-tool command (package libsecret) and a keyring such as gnome-keyring.";
        emit changed();
    });
    connect(lookup, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, lookup, attributes](int code, QProcess::ExitStatus status) {
        QByteArray out = lookup->readAllStandardOutput();
        const QString err = QString::fromUtf8(lookup->readAllStandardError()).trimmed();
        lookup->deleteLater();
        if (status != QProcess::NormalExit) {
            m_problem = "The keyring did not answer, so saved passwords are off. Unlock it and restart.";
            emit changed();
            return;
        }
        const QByteArray stored = QByteArray::fromHex(out.trimmed());
        cleanse(out);
        if (code == 0 && stored.size() == 32) {
            m_key = stored;
            finishUnlock();
            return;
        }
        if (code != 0 && !err.isEmpty()) {
            m_problem = "The keyring is not reachable (" + err + "), so saved passwords are off.";
            emit changed();
            return;
        }
        if (QFileInfo::exists(m_path)) {
            m_problem = "The vault key is missing from the keyring, so the saved passwords cannot be opened.";
            emit changed();
            return;
        }
        if (m_privateSession) {
            m_problem = "No passwords are saved yet. Save them from a normal window.";
            emit changed();
            return;
        }
        createKey(attributes);
    });
    lookup->start("secret-tool", QStringList{"lookup"} + attributes);
}

void Vault::createKey(const QStringList &attributes) {
    const QByteArray fresh = randomBytes(32);
    auto *store = new QProcess(this);
    watchKeyring(store);
    connect(store, &QProcess::errorOccurred, this, [this, store](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        store->deleteLater();
        m_problem = "Saved passwords need the secret-tool command (package libsecret) and a keyring such as gnome-keyring.";
        emit changed();
    });
    connect(store, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, store, fresh](int code, QProcess::ExitStatus status) {
        const QString err = QString::fromUtf8(store->readAllStandardError()).trimmed();
        store->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            m_problem = "The keyring refused to store the vault key" + (err.isEmpty() ? QString() : " (" + err + ")") + ".";
            emit changed();
            return;
        }
        m_key = fresh;
        finishUnlock();
    });
    store->start("secret-tool", QStringList{"store", "--label", "nodaysidle vault key"} + attributes);
    QByteArray hex = fresh.toHex();
    store->write(hex);
    cleanse(hex);
    store->closeWriteChannel();
}

void Vault::finishUnlock() {
    m_available = load();
    if (m_available)
        m_problem.clear();
    emit changed();
}

QString Vault::originOf(const QString &url) {
    const QUrl parsed(url);
    const QString scheme = parsed.scheme().toLower();
    if ((scheme != "http" && scheme != "https") || parsed.host().isEmpty())
        return QString();
    const QString host = parsed.host().toLower();
    const QString hostPart = host.contains(QLatin1Char(':'))
        ? (QLatin1Char('[') + host + QLatin1Char(']'))
        : host;
    QString origin = scheme + "://" + hostPart;
    const int port = parsed.port();
    if (port > 0 && !(scheme == "http" && port == 80) && !(scheme == "https" && port == 443))
        origin += ":" + QString::number(port);
    return origin;
}

bool Vault::load() {
    QFile file(m_path);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        m_problem = "The password vault file cannot be read.";
        return false;
    }
    QByteArray plain;
    if (!unseal(m_key, file.readAll(), &plain)) {
        cleanse(plain);
        m_problem = "The password vault is damaged or was made with another key, so it was left untouched.";
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(plain).object();
    cleanse(plain);
    for (const auto &value : root.value("logins").toArray()) {
        const QJsonObject o = value.toObject();
        Entry entry;
        entry.id = o.value("id").toInt();
        entry.login = {o.value("origin").toString(), o.value("user").toString(), o.value("pass").toString()};
        entry.used = static_cast<qint64>(o.value("used").toDouble());
        m_logins.append(entry);
    }
    for (const auto &value : root.value("never").toArray())
        m_never.append(value.toString());
    return true;
}

bool Vault::persist() {
    if (m_privateSession) {
        m_usedDirty = false;
        return false;
    }
    QJsonArray logins;
    for (const Entry &e : m_logins)
        logins.append(QJsonObject{{"id", e.id}, {"origin", e.login.origin}, {"user", e.login.username},
                                  {"pass", e.login.password}, {"used", static_cast<double>(e.used)}});
    QByteArray plain = QJsonDocument(QJsonObject{{"logins", logins}, {"never", QJsonArray::fromStringList(m_never)}})
                           .toJson(QJsonDocument::Compact);
    const QByteArray blob = seal(m_key, plain);
    cleanse(plain);
    if (blob.isEmpty())
        return false;
    const QString dir = QFileInfo(m_path).absolutePath();
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    if (file.write(blob) != blob.size() || !file.commit())
        return false;
    QFile::setPermissions(m_path, QFile::ReadOwner | QFile::WriteOwner);
    m_usedDirty = false;
    m_usedFlush.stop();
    return true;
}

int Vault::find(const QString &origin, const QString &username) const {
    for (int i = 0; i < m_logins.size(); ++i)
        if (m_logins[i].login.origin == origin && m_logins[i].login.username == username)
            return i;
    return -1;
}

int Vault::nextId() const {
    int id = 0;
    for (const Entry &e : m_logins)
        id = std::max(id, e.id);
    return id + 1;
}

bool Vault::sameOrigin(const QString &a, const QString &b) const {
    const QString origin = originOf(a);
    return !origin.isEmpty() && origin == originOf(b);
}

QString Vault::unmaskPayload(const QString &saltHex, const QString &b64) const {
    if (m_maskKey.isEmpty() || saltHex.isEmpty() || saltHex.size() > 128 || b64.isEmpty())
        return QString();
    const auto decoded = QByteArray::fromBase64Encoding(b64.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded)
        return QString();
    QByteArray plain = decoded.decoded;
    if (plain.isEmpty() || plain.size() > 65536) {
        cleanse(plain);
        return QString();
    }
    // Keyed by the mask key, never by the nonce: the nonce is in clear on the same line.
    QByteArray prefix = m_maskKey.toUtf8() + ':' + saltHex.toUtf8() + ':';
    for (qsizetype offset = 0, counter = 0; offset < plain.size(); offset += 32, ++counter) {
        QByteArray input = prefix + QByteArray::number(counter);
        QByteArray block = QCryptographicHash::hash(input, QCryptographicHash::Sha256);
        cleanse(input);
        const qsizetype n = std::min<qsizetype>(32, plain.size() - offset);
        for (qsizetype i = 0; i < n; ++i)
            plain[offset + i] = static_cast<char>(plain[offset + i] ^ block[i]);
        cleanse(block);
    }
    cleanse(prefix);
    const QString result = QString::fromUtf8(plain);
    cleanse(plain);
    return result;
}

QString Vault::generatePassword(int length) const {
    const int count = std::clamp(length, 12, 64);
    static constexpr QByteArrayView upper("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    static constexpr QByteArrayView lower("abcdefghijklmnopqrstuvwxyz");
    static constexpr QByteArrayView digits("0123456789");
    static constexpr QByteArrayView symbols("!@#$%^&*()-_=+[]{}:;,.?");
    static const QByteArray all = QByteArray(upper.data(), upper.size())
        + QByteArray(lower.data(), lower.size())
        + QByteArray(digits.data(), digits.size())
        + QByteArray(symbols.data(), symbols.size());

    unsigned char pool[64];
    int poolPos = static_cast<int>(sizeof(pool));
    auto nextByte = [&]() -> unsigned char {
        if (poolPos >= static_cast<int>(sizeof(pool))) {
            if (RAND_bytes(pool, static_cast<int>(sizeof(pool))) != 1)
                qFatal("OpenSSL could not produce random bytes");
            poolPos = 0;
        }
        return pool[poolPos++];
    };
    auto uniformIndex = [&](int bound) -> int {
        const unsigned int ubound = static_cast<unsigned int>(bound);
        const unsigned int limit = 256u - (256u % ubound);
        unsigned char b = 0;
        do {
            b = nextByte();
        } while (static_cast<unsigned int>(b) >= limit);
        return static_cast<int>(b % ubound);
    };

    QByteArray buf(count, 0);
    buf[0] = upper[uniformIndex(static_cast<int>(upper.size()))];
    buf[1] = lower[uniformIndex(static_cast<int>(lower.size()))];
    buf[2] = digits[uniformIndex(static_cast<int>(digits.size()))];
    buf[3] = symbols[uniformIndex(static_cast<int>(symbols.size()))];
    for (int i = 4; i < count; ++i)
        buf[i] = all[uniformIndex(static_cast<int>(all.size()))];
    for (int i = count - 1; i > 0; --i) {
        const int j = uniformIndex(i + 1);
        std::swap(buf[i], buf[j]);
    }

    const QString result = QString::fromLatin1(buf);
    cleanse(buf);
    OPENSSL_cleanse(pool, sizeof(pool));
    return result;
}

bool Vault::upsertLogin(const QString &origin, const QString &user, const QString &pass) {
    if (m_privateSession)
        return false;
    const QString normalized = originOf(origin.trimmed());
    if (normalized.isEmpty())
        return false;
    return save(normalized, user, pass);
}

QString Vault::fillScript(const QString &documentOrigin, const QString &typedUsername, bool fillUsernameOnly) {
    const QString origin = originOf(documentOrigin);
    if (!m_available || origin.isEmpty())
        return QString();
    // Nothing secret goes into a page QtWebEngine would not call secure.
    if (!fillUsernameOnly && !passwordFillAllowed(origin))
        return QString();
    QList<int> matches;
    for (int i = 0; i < m_logins.size(); ++i)
        if (m_logins[i].login.origin == origin)
            matches.append(i);
    if (matches.isEmpty())
        return QString();

    int chosen = -1;
    if (!typedUsername.isEmpty())
        chosen = find(origin, typedUsername);
    if (chosen < 0 && fillUsernameOnly && matches.size() == 1)
        chosen = matches.first();
    if (chosen < 0 && !fillUsernameOnly)
        chosen = *std::max_element(matches.begin(), matches.end(), [this](int a, int b) {
            return m_logins[a].used != m_logins[b].used ? m_logins[a].used < m_logins[b].used : m_logins[a].id < m_logins[b].id;
        });
    if (chosen < 0)
        return QString();

    Entry &entry = m_logins[chosen];
    if (!fillUsernameOnly) {
        entry.used = QDateTime::currentSecsSinceEpoch();
        m_usedDirty = true;
        m_usedFlush.start();
    }
    return makeFillScript(entry.login, fillUsernameOnly, documentOrigin);
}

QVariantList Vault::accountsFor(const QString &pageUrl) const {
    const QString origin = originOf(pageUrl);
    if (!m_available || origin.isEmpty())
        return {};
    QList<Entry> matches;
    for (const Entry &e : m_logins)
        if (e.login.origin == origin)
            matches.append(e);
    std::sort(matches.begin(), matches.end(), [](const Entry &a, const Entry &b) {
        return a.used != b.used ? a.used > b.used : a.id > b.id;
    });
    QVariantList result;
    for (const Entry &e : matches)
        result.append(QVariantMap{{"id", e.id}, {"origin", e.login.origin}, {"username", e.login.username}});
    return result;
}

QString Vault::fillScriptForId(int id, const QString &documentOrigin, bool fillUsernameOnly) {
    const QString origin = originOf(documentOrigin);
    if (!m_available || origin.isEmpty())
        return QString();
    if (!fillUsernameOnly && !passwordFillAllowed(origin))
        return QString();
    for (Entry &entry : m_logins) {
        if (entry.id != id)
            continue;
        if (entry.login.origin != origin)
            return QString();
        if (!fillUsernameOnly) {
            entry.used = QDateTime::currentSecsSinceEpoch();
            m_usedDirty = true;
            m_usedFlush.start();
        }
        return makeFillScript(entry.login, fillUsernameOnly, documentOrigin);
    }
    return QString();
}

QString Vault::offerState(const QString &pageUrl, const QString &username, const QString &password) const {
    const QString origin = originOf(pageUrl);
    if (!m_available || origin.isEmpty() || password.isEmpty())
        return "off";
    if (m_never.contains(origin))
        return "never";
    if (username.isEmpty()) {
        for (const Entry &e : m_logins)
            if (e.login.origin == origin && e.login.password == password)
                return "same";
        return "new";
    }
    const int index = find(origin, username);
    if (index < 0)
        return "new";
    return m_logins[index].login.password == password ? "same" : "update";
}

bool Vault::save(const QString &pageUrl, const QString &username, const QString &password) {
    const QString origin = originOf(pageUrl);
    if (!m_available || origin.isEmpty() || password.isEmpty())
        return false;
    const QList<Entry> snapshot = m_logins;
    const int index = find(origin, username);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (index >= 0) {
        m_logins[index].login.password = password;
        m_logins[index].used = now;
    } else {
        m_logins.append({nextId(), {origin, username, password}, now});
    }
    if (!persist()) {
        m_logins = snapshot;
        return false;
    }
    emit changed();
    return true;
}

void Vault::never(const QString &pageUrl) {
    const QString origin = originOf(pageUrl);
    if (!m_available || origin.isEmpty() || m_never.contains(origin))
        return;
    const QStringList snapshot = m_never;
    m_never.append(origin);
    if (!persist()) {
        m_never = snapshot;
        return;
    }
    emit changed();
}

QStringList Vault::neverList() const {
    if (!m_available)
        return {};
    QStringList sorted = m_never;
    sorted.sort();
    return sorted;
}

void Vault::removeNever(const QString &origin) {
    if (!m_available || !m_never.contains(origin))
        return;
    const QStringList snapshot = m_never;
    m_never.removeAll(origin);
    if (!persist()) {
        m_never = snapshot;
        return;
    }
    emit changed();
}

QVariantList Vault::list(const QString &query) const {
    QList<Entry> sorted;
    const QString needle = query.trimmed().toLower();
    for (const Entry &e : m_logins)
        if (needle.isEmpty() || e.login.origin.contains(needle) || e.login.username.toLower().contains(needle))
            sorted.append(e);
    std::sort(sorted.begin(), sorted.end(), [](const Entry &a, const Entry &b) {
        return a.login.origin != b.login.origin ? a.login.origin < b.login.origin : a.login.username < b.login.username;
    });
    QVariantList result;
    for (const Entry &e : sorted)
        result.append(QVariantMap{{"id", e.id}, {"origin", e.login.origin}, {"username", e.login.username}});
    return result;
}

QString Vault::reveal(int id) const {
    for (const Entry &e : m_logins)
        if (e.id == id)
            return e.login.password;
    return QString();
}

void Vault::remove(int id) {
    for (int i = 0; i < m_logins.size(); ++i) {
        if (m_logins[i].id == id) {
            const QList<Entry> snapshot = m_logins;
            m_logins.removeAt(i);
            if (!persist()) {
                m_logins = snapshot;
                return;
            }
            emit changed();
            return;
        }
    }
}

int Vault::addImported(const QList<Login> &logins) {
    if (!m_available)
        return 0;
    const QList<Entry> snapshot = m_logins;
    // A set and a running id: a CSV of thousands of rows must not be quadratic on the GUI thread.
    QSet<QString> known;
    for (const Entry &e : m_logins)
        known.insert(e.login.origin + QChar(0) + e.login.username);
    int id = nextId();
    int added = 0;
    for (const Login &login : logins) {
        const QString origin = originOf(login.origin);
        const QString key = origin + QChar(0) + login.username;
        if (origin.isEmpty() || login.password.isEmpty() || known.contains(key))
            continue;
        known.insert(key);
        m_logins.append({id++, {origin, login.username, login.password}, 0});
        ++added;
    }
    if (added == 0)
        return 0;
    if (!persist()) {
        m_logins = snapshot;
        return -1;
    }
    emit changed();
    return added;
}
