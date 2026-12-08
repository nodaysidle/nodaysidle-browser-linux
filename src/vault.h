#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <memory>

// Saved logins, encrypted at rest with AES-256-GCM. The 32-byte key lives in the
// desktop keyring (Secret Service) and never touches the disk; without a keyring
// the vault reports why and stays off rather than storing anything in the clear.
class Vault : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString nonce READ nonce CONSTANT)
    Q_PROPERTY(QString maskKey READ maskKey CONSTANT)

public:
    struct Login {
        QString origin;
        QString username;
        QString password;
    };

    // path: the vault file. keyKind: the value of the keyring "kind" attribute,
    // so tests can use a throwaway key instead of the real one.
    // privateSession: saved logins can be filled, but nothing is saved, stamped as used or
    // deleted, and no keyring key is created.
    explicit Vault(const QString &path, const QString &keyKind = "vault-key", QObject *parent = nullptr,
                   bool privateSession = false);
    ~Vault() override;

    bool available() const { return m_available; }
    QString problem() const { return m_problem; }
    // Starts every console line login.js sends, so the window knows the line came from it.
    // It is in clear on every one of those lines.
    QString nonce() const { return m_nonce; }
    // Keys the mask on a submitted login. Injected into login.js's isolated world beside the
    // nonce and never written to a console line, so one captured line cannot be unmasked.
    QString maskKey() const { return m_maskKey; }

    // scheme://host[:port] for http(s) URLs, empty for anything else.
    static QString originOf(const QString &url);
    // True when a stored password may be filled into this normalized origin (https, or loopback http).
    static bool passwordFillAllowed(const QString &origin);
    // AES-256-GCM authenticated encryption for vault blobs (exposed for direct unit testing).
    static QByteArray seal(const QByteArray &key, const QByteArray &plain);
    static bool unseal(const QByteArray &key, const QByteArray &blob, QByteArray *plain);
    // Opens a vault directly with a 32-byte key without touching the desktop keyring (for tests).
    static std::unique_ptr<Vault> openWithKey(const QString &path, const QByteArray &key,
                                              bool privateSession = false, QObject *parent = nullptr);

    // True when both are http(s) URLs or origins with the same scheme, host and port.
    Q_INVOKABLE bool sameOrigin(const QString &a, const QString &b) const;
    // Unmasks a save-masked payload sent by login.js: SHA-256(maskKey:saltHex:counter) keystream.
    Q_INVOKABLE QString unmaskPayload(const QString &saltHex, const QString &b64) const;
    // Generates a cryptographically strong random password (clamped to 12..64 chars) with at least
    // one uppercase letter, lowercase letter, digit and symbol.
    Q_INVOKABLE QString generatePassword(int length = 20) const;
    // Manually adds or updates a login after normalizing origin via originOf().
    Q_INVOKABLE bool upsertLogin(const QString &origin, const QString &user, const QString &pass);

    // JavaScript that fills the page's login form, or empty when nothing matches.
    // documentOrigin is the asking document's own location.origin. The script compares it
    // again where it runs, so a fill cannot land in whatever the tab has loaded since.
    // fillUsernameOnly is for identifier-first pages that have no password field yet.
    Q_INVOKABLE QString fillScript(const QString &documentOrigin, const QString &typedUsername, bool fillUsernameOnly);
    Q_INVOKABLE QVariantList accountsFor(const QString &pageUrl) const;
    Q_INVOKABLE QString fillScriptForId(int id, const QString &documentOrigin, bool fillUsernameOnly);
    // "new", "update", "same", "never" or "off" for a login the page just submitted.
    Q_INVOKABLE QString offerState(const QString &pageUrl, const QString &username, const QString &password) const;
    // False when the vault is off or could not be written.
    Q_INVOKABLE bool save(const QString &pageUrl, const QString &username, const QString &password);
    Q_INVOKABLE void never(const QString &pageUrl);
    Q_INVOKABLE QStringList neverList() const;
    Q_INVOKABLE void removeNever(const QString &origin);
    Q_INVOKABLE QVariantList list(const QString &query) const;
    Q_INVOKABLE QString reveal(int id) const;
    Q_INVOKABLE void remove(int id);

    // Adds logins that are not already stored (same origin and username). Returns how many were added.
    // -1 when the vault could not be written (nothing is added then).
    int addImported(const QList<Login> &logins);
    // Writes a pending "last used" update now (called at quit).
    void flushPending();

signals:
    void changed();

private:
    struct DirectKeyTag {};
    Vault(DirectKeyTag, const QString &path, const QByteArray &key, QObject *parent, bool privateSession);

    struct Entry {
        int id = 0;
        Login login;
        qint64 used = 0;
    };

    void unlock();
    void createKey(const QStringList &attributes);
    void finishUnlock();
    bool load();
    bool persist();
    int find(const QString &origin, const QString &username) const;
    int nextId() const;

    QString m_path;
    QString m_keyKind;
    QByteArray m_key;
    QString m_nonce;
    QString m_maskKey;
    QString m_problem;
    bool m_privateSession = false;
    bool m_available = false;
    QList<Entry> m_logins;
    QStringList m_never;
    // "Last used" only orders the account list: written a few seconds later, not on every fill.
    QTimer m_usedFlush;
    bool m_usedDirty = false;
    QPointer<QProcess> m_keyring;
    void watchKeyring(QProcess *process);
};
