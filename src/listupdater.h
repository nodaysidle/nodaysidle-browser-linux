#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QSslConfiguration>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

class Preferences;

// Opt-in downloads of public filter lists into the blocker's folder. Nothing here runs on its
// own: no request is made until a list is ticked or "Update lists now" is pressed, and a
// private window never fetches or writes (it builds no network object and creates nothing).
//
// Every fetch is https only, read into memory up to a size cap, refused unless it looks like a
// filter list, and only then written with one atomic save, so a failed, cut-off or oversized
// answer leaves the file that was there. The requests carry no cookie, no Referer and no
// identifying header, and go through a network object of their own: never the page profile,
// and nothing a page can reach.
class ListUpdater : public QObject {
    Q_OBJECT
    // One map per list: id, name, named (a built-in choice, else a line of sources.txt),
    // checked, state (never, fetching, updated, unchanged, failed) and status (plain words).
    Q_PROPERTY(QVariantList lists READ lists NOTIFY listsChanged)
    // The ids of the named lists, fixed for the run, so Settings keeps its rows (and the focus
    // on one) while their state changes.
    Q_PROPERTY(QStringList namedIds READ namedIds CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // False in a private window: the controls are shown but do nothing.
    Q_PROPERTY(bool available READ available CONSTANT)
    // A word about sources.txt when it cannot be used as written (too many lines), or empty.
    Q_PROPERTY(QString sourcesNote READ sourcesNote NOTIFY listsChanged)
    Q_PROPERTY(QString sourcesPath READ sourcesPath CONSTANT)

public:
    struct Catalog {
        QString id;    // lower-case word, kept in the preferences
        QString name;  // as shown
        QString url;
    };
    struct Limits {
        qint64 maxBytes = 64 * 1024 * 1024;
        int idleMs = 20000;    // no byte for this long
        int totalMs = 120000;  // one list, however it trickles
        int maxRedirects = 5;
        int maxSources = 20;
    };
    enum class State { Never, Fetching, Updated, Unchanged, Failed };

    // directory: the filter-list folder; statePath: where the validators of what was fetched
    // are kept (outside that folder, which the blocker reads whole). privateSession: no
    // fetching, no writing.
    ListUpdater(const QString &directory, const QString &statePath, Preferences *prefs, bool privateSession,
                QList<Catalog> catalog = builtinCatalog(), QObject *parent = nullptr);

    static QList<Catalog> builtinCatalog();

    bool available() const { return !m_privateSession; }
    bool busy() const { return m_busy; }
    QStringList namedIds() const;
    QVariantList lists() const;
    QString sourcesNote() const { return m_sourcesNote; }
    QString sourcesPath() const { return m_directory + QStringLiteral("/sources.txt"); }

    // Ticks or unticks a named list. Ticking fetches it once; unticking stops a fetch in
    // progress and removes the file this updater saved, so its rules stop applying.
    Q_INVOKABLE void setChecked(const QString &id, bool on);
    // Fetches the ticked lists and every address in sources.txt again.
    Q_INVOKABLE void updateNow();
    // Reads sources.txt again (Settings does this when it opens). Fetches nothing.
    Q_INVOKABLE void refresh();

    // For tests and the test build only: nothing in the shipped program calls these.
    void setLimits(const Limits &limits) { m_limits = limits; }
    void setTlsConfiguration(const QSslConfiguration &configuration) { m_tls = configuration; m_hasTls = true; }

    // The reason a body is not a filter list, or empty when it looks like one.
    static QString notAFilterList(const QByteArray &body);
    // The reason an address cannot be fetched (not https, user name, no host), or empty.
    static QString refusedAddress(const QUrl &url);
    // File names the updater saves under: "list-<id>.txt" and "source-<10 hex>.txt".
    static QString fileForNamed(const QString &id);
    static QString idForSource(const QUrl &url);

signals:
    void listsChanged();
    void busyChanged();

private:
    struct Entry {
        QString id;
        QString name;
        QUrl url;
        QString file;
        bool named = true;
        State state = State::Never;
        QString problem;  // set while parsing sources.txt: this line can never be fetched
        QString failure;
        QDateTime updated;  // when the saved file was last replaced
        QDateTime checked;  // when a fetch last got an answer for it
        QByteArray etag;
        QByteArray lastModified;
        bool saved = false;  // this updater wrote `file`
        QString sameAs;  // the name of the row that fetches this address, when another one does
    };

    Entry *find(const QString &id);
    bool isChecked(const Entry &entry) const;
    QString statusText(const Entry &entry) const;
    // Marks each ticked row whose address an earlier ticked row fetches; returns the rows that fetch.
    QStringList linkTwins();
    void loadState();
    void saveState() const;
    void readSources();
    void removeFile(Entry &entry);
    void enqueue(const QString &id);
    void startNext();
    void send(const QUrl &url);
    void onMetaData();
    void onReadyRead();
    void onFinished();
    void fail(const QString &why);
    // Stops the request in flight without reading its end; no state is changed.
    void dropReply();
    void stopWith(const QString &why);
    void saveBody(const QNetworkReply &reply);
    bool exceedsCap(qint64 bytes) const;
    QNetworkAccessManager *network();
    void setBusy(bool on);
    void changed();

    QString m_directory;
    QString m_statePath;
    Preferences *m_prefs;
    bool m_privateSession;
    QList<Catalog> m_catalog;
    QList<Entry> m_entries;
    // What the state file says about each id, and the records of sources.txt lines that are
    // gone: their saved files are removed at the next update.
    QHash<QString, Entry> m_records;
    QList<Entry> m_stale;
    QString m_sourcesNote;
    Limits m_limits;
    QSslConfiguration m_tls;
    bool m_hasTls = false;

    QNetworkAccessManager *m_nam = nullptr;
    QStringList m_queue;
    QString m_current;
    QPointer<QNetworkReply> m_reply;
    QByteArray m_body;
    QUrl m_target;
    int m_redirects = 0;
    bool m_conditional = false;
    bool m_busy = false;
    QTimer m_deadline;
};
