#pragma once

#include <QFuture>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <functional>

class QQuickItem;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    Q_PROPERTY(bool hasJevKey READ hasJevKey CONSTANT)
    Q_PROPERTY(bool hasDeepSeekKey READ hasDeepSeekKey CONSTANT)
    Q_PROPERTY(QString homeUrl READ homeUrl CONSTANT)
    Q_PROPERTY(QStringList initialUrls READ initialUrls CONSTANT)
    Q_PROPERTY(QVariantList sessionTabs READ sessionTabs CONSTANT)
    Q_PROPERTY(bool privateSession READ privateSession CONSTANT)
    Q_PROPERTY(int sessionIndex READ sessionIndex CONSTANT)
    // True while at least one clear of the history can be undone.
    Q_PROPERTY(bool canUndoClearHistory READ canUndoClearHistory NOTIFY historyUndoChanged)

public:
    // privateSession: a private window's process. It reads bookmarks, settings and keys but
    // writes nothing: no history (not even in memory), no session, no bookmark changes, and a
    // damaged file is left where it is.
    explicit Backend(bool privateSession = false, QObject *parent = nullptr);
    bool privateSession() const { return m_privateSession; }
    // Starts a private window: a new process of this program with --private, writing nothing.
    Q_INVOKABLE bool openPrivateWindow(const QString &url = QString());
    // Waits for a history write in flight and writes the final state before the object goes.
    ~Backend() override;

    QVariantList bookmarks() const { return m_bookmarks; }
    bool hasJevKey() const { return !m_jevKey.isEmpty(); }
    bool hasDeepSeekKey() const { return !m_deepseekKey.isEmpty(); }
    QString homeUrl() const;
    QStringList initialUrls() const { return m_initialUrls; }
    void setInitialUrls(const QStringList &urls) { m_initialUrls = urls; }
    QVariantList sessionTabs() const { return m_sessionTabs; }
    int sessionIndex() const { return m_sessionIndex; }

    // The open tabs from the last run, so a quit does not throw them away.
    Q_INVOKABLE void saveSession(const QVariantList &urls, int current);

    Q_INVOKABLE QString normalizeUrl(const QString &input) { return normalizeAddress(input, m_searchTemplate); }
    // The same, without an instance: a second launch forwards its URLs before any is built.
    // Text that is no address becomes a search with searchTemplate (empty: the default engine).
    // allowRelativePaths: "./x" and "../x" may name a file (false for addresses another launch
    // forwarded: those were resolved in the launcher's own working directory).
    static QString normalizeAddress(const QString &input, const QString &searchTemplate = QString(),
                                    bool allowRelativePaths = true);
    // What the typed or passed text opens when it is an address; empty when it is a search.
    static QString addressFor(const QString &input, bool allowRelativePaths = true);
    // The text without line breaks or surrounding space.
    static QString cleanInput(const QString &input);
    // The search engine's address, with %s for the query (from the settings).
    void setSearchTemplate(const QString &searchTemplate) { m_searchTemplate = searchTemplate; }
    QString searchTemplate() const { return m_searchTemplate; }
    static QString startPage() { return QStringLiteral("qrc:/home.html"); }
    // Strips known tracking parameters from a URL without touching non-tracking params or fragments.
    Q_INVOKABLE QString cleanUrl(const QString &url) const;
    Q_INVOKABLE QVariantMap splitUrl(const QString &url) const;
    Q_INVOKABLE bool isBookmarked(const QString &url);
    // A real left click at (x, y) in a WebEngineView's coordinates (link hints), delivered to
    // the page's input item itself, so nothing drawn over the page can receive it. Returns
    // "clicked", "noinput" when the view has no input item (the only case a caller may fall back
    // to a script click), or "refused" when the view is hidden or the point is outside it.
    Q_INVOKABLE QString clickAt(QQuickItem *item, qreal x, qreal y);
    // Delivers a key press and release directly to a WebEngineView's own input item
    // (used to replay keys typed during link-hint key-release drain).
    Q_INVOKABLE bool sendKey(QObject *webView, int key, int modifiers, const QString &text);
    Q_INVOKABLE void toggleBookmark(const QString &title, const QString &url);
    Q_INVOKABLE void removeBookmark(const QString &url);
    Q_INVOKABLE void copyText(const QString &text);
    // A password: marked so clipboard managers skip it, and cleared after
    // secretClipboardMs unless something else was copied since.
    Q_INVOKABLE void copySecret(const QString &text);
    static constexpr int secretClipboardMs = 30000;
    // History
    Q_INVOKABLE void recordVisit(const QString &url, const QString &title);
    // Every http(s) origin in history or visited this run (also in a private window, in
    // memory only): the origins that may hold site storage when a site's data is cleared.
    Q_INVOKABLE QStringList visitedOrigins() const;
    Q_INVOKABLE QVariantList searchHistory(const QString &query, int limit);
    Q_INVOKABLE QVariantList suggest(const QString &query, int limit);
    Q_INVOKABLE void clearHistory();
    // Puts back what the most recent clear removed, then the one before it, and so on. The
    // cleared entries are kept in memory only: never written, gone when the program ends.
    Q_INVOKABLE void undoClearHistory();
    bool canUndoClearHistory() const { return !m_historyUndo.isEmpty(); }
    // Puts the last deleted bookmark back (F18).
    Q_INVOKABLE void undoRemoveBookmark();
    // Writes history.json off the GUI thread. One write runs at a time, each from a snapshot
    // taken when it starts, so the file is never older than an earlier write; a request that
    // arrives meanwhile starts one more write when the running one is done.
    void saveHistoryAsync();
    // The barrier for quitting and for tests: waits for a write in flight, then writes what
    // has changed since and waits for that. Returns once the file holds the current history.
    void flushHistory();
    // Called on the writer thread around every history write, so a test can hold one write
    // in flight and record the order they land in. Never set outside the tests.
    struct HistoryWriteHooks {
        std::function<void(quint64 version)> before;
        std::function<void(quint64 version, int entries, bool ok)> after;
    };
    static void setHistoryWriteHooks(const HistoryWriteHooks &hooks);
    // Removes a password this app put on the clipboard, if it is still there.
    void clearSecretClipboard();
    // Used by the importer; both skip what is already stored and return how many were added.
    int addImportedBookmarks(const QString &folder, const QVariantList &items);
    int addImportedHistory(const QVariantList &items);

    Q_INVOKABLE QString pdfPath(const QString &title) const;
    Q_INVOKABLE QString readResource(const QString &path) const;
    Q_INVOKABLE QString downloadDir() const;
    // Opens a folder or file with the desktop's handler (xdg-open).
    Q_INVOKABLE void openPath(const QString &path) const;
    // A finished download may be opened only if the saved file cannot run code or launch
    // anything (no exec bit; not a program, script, desktop entry, AppImage or installer by
    // its name or its content). openDownload checks again and returns false when it refuses.
    Q_INVOKABLE bool canOpenDownload(const QString &path) const;
    Q_INVOKABLE bool openDownload(const QString &path) const;
    // Deletes the partial file a failed download leaves behind: partialFileName is its real temp
    // name ("<name>.download", or the renamed "<name> (N).download"), as partialDownloadFor found
    // it. QtWebEngine removes it only when a running download is cancelled. Only a regular file
    // directly in dir whose name ends in ".download" is removed, never a link, directory or the
    // finished file itself.
    Q_INVOKABLE bool removePartialDownload(const QString &dir, const QString &partialFileName) const;
    // The actual partial of a failed download, chosen without trusting a derived name: a regular
    // "<downloadFileName>.download" or "<downloadFileName> (N).download" in dir whose size equals
    // the bytes received, so two downloads of one name never remove each other's file. When only
    // one candidate has that stem its size need not match. Empty if none qualifies.
    Q_INVOKABLE QString partialDownloadFor(const QString &dir, const QString &downloadFileName,
                                           qint64 receivedBytes) const;

    // TypeSafe Jev scam check and DeepSeek page assistant.
    Q_INVOKABLE void checkScam(const QString &title, const QString &url, const QString &text);
    Q_INVOKABLE void cancelScam();
    Q_INVOKABLE void askPage(const QString &title, const QString &url, const QString &text, const QVariantList &messages);
    Q_INVOKABLE void cancelAsk();

signals:
    void openRequested(const QString &url);
    void notice(const QString &text);
    void bookmarksChanged();
    void historyUndoChanged();
    void assistantError(const QString &error);
    void scamResult(const QString &verdict, int impersonation, int credentials, int pressure, const QString &host);
    void askChunk(const QString &text);
    void askDone();
    void askError(const QString &error);

private:
    QString m_searchTemplate;
    void loadKeys();
    void loadBookmarks();
    void loadHistory();
    void loadSession();
    void reindexBookmarks();
    void saveBookmarks();
    void markHistoryChanged();
    void waitForHistoryWrite();
    void historyWriteFinished();
    // Search state kept beside m_history: every change to the list goes through one of these.
    void historyReplaced();
    void historyAppended();
    void historyLastEdited();
    // Rows of m_history, newest first, that match; at least `want` of them unless complete.
    struct HistoryMatches {
        QList<int> rows;
        bool complete = true;
    };
    HistoryMatches historyMatches(const QString &needle, qsizetype want);
    bool foldedSearchable(const QString &needle) const;
    void appendHistoryMatches(const QString &needle, int limit, QSet<QString> &seen, QVariantList &result);
    void abortAskInternal();
    void abortScamInternal();
    QString findKeyInFish(const QString &target);

    QVariantList m_bookmarks;
    QVariantList m_history;
    QSet<QString> m_visitedOrigins;
    // One list per clear that removed something, the most recent last.
    QList<QVariantList> m_historyUndo;
    // Case-folded "url NUL title" of every history entry, in m_history's order, so a keystroke
    // in the address bar is one substring search per entry and no QVariant conversion. Built
    // when first needed after a wholesale change.
    QStringList m_historyFolded;
    bool m_historyFoldedValid = false;
    // Rows of m_history (newest first) that match m_matchNeedle, valid while m_matchGen equals
    // m_historyGen. A longer needle that contains it can only match among these rows.
    quint64 m_historyGen = 1;
    quint64 m_matchGen = 0;
    QString m_matchNeedle;
    QList<int> m_matchRows;
    // The next row (counting down) that the search for m_matchNeedle has not looked at; below 0
    // once every row was looked at. The rows above it that are not in m_matchRows do not match.
    int m_matchNext = -1;
    // Folded "url NUL title" of each bookmark, built for m_bookmarksFoldedFor. That copy shares
    // m_bookmarks' data, so any change to m_bookmarks detaches it and the pointers differ.
    QVariantList m_bookmarksFoldedFor;
    QStringList m_bookmarksFolded;
    // Names of damaged data files that were moved aside while loading.
    QStringList m_setAside;
    // Files that are there but could not be read: never saved over this run, or a passing
    // permission or mount error would replace the whole list with an empty one.
    QStringList m_unreadable;
    bool m_privateSession = false;
    bool m_historyReadOnly = false;
    bool m_bookmarksReadOnly = false;
    // History that no successful or running write holds yet.
    bool m_historyDirty = false;
    bool m_historyInFlight = false;
    bool m_historyWriteQueued = false;
    quint64 m_historyWriteSeq = 0;
    QFuture<bool> m_historyFuture;
    QFutureWatcher<bool> m_historyWatcher;
    QByteArray m_lastSessionJson;
    QVariantMap m_bookmarkBackup;
    bool m_bookmarkBackupValid = false;
    QVariantList m_sessionTabs;
    int m_sessionIndex = 0;
    QTimer m_historySave;
    QTimer m_secretClear;
    QString m_secretOnClipboard;
    QStringList m_initialUrls;
    QString m_jevKey;
    QString m_deepseekKey;
    // Lower-cased bookmark URLs, so isBookmarked() is O(1).
    QSet<QString> m_bookmarkUrls;
    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_askReply;
    int m_askSeq = 0;
    QPointer<QNetworkReply> m_scamReply;
    int m_scamSeq = 0;
};
