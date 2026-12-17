#include "backend.h"
#include "adblock.h"
#include "prefs.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QClipboard>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMimeData>
#include <QMimeDatabase>
#include <QProcess>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringMatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <memory>
#include <utility>

Backend::Backend(bool privateSession, QObject *parent) : QObject(parent), m_privateSession(privateSession) {
    // The API key travels in a header: never follow a redirect to another origin with it.
    m_nam.setRedirectPolicy(QNetworkRequest::SameOriginRedirectPolicy);
    loadKeys();
    loadBookmarks();
    if (m_privateSession) {
        // Nothing of the normal profile's history or tabs: suggestions and the new window
        // start empty, and nothing here is ever saved.
        m_historyReadOnly = true;
        m_bookmarksReadOnly = true;
    } else {
        loadHistory();
        loadSession();
    }
    m_historySave.setSingleShot(true);
    m_historySave.setInterval(2000);
    connect(&m_historySave, &QTimer::timeout, this, &Backend::saveHistoryAsync);
    connect(&m_historyWatcher, &QFutureWatcher<bool>::finished, this, &Backend::historyWriteFinished);
    m_secretClear.setSingleShot(true);
    m_secretClear.setInterval(secretClipboardMs);
    connect(&m_secretClear, &QTimer::timeout, this, &Backend::clearSecretClipboard);
    if (!m_setAside.isEmpty()) {
        // The window is not listening yet; say it once the event loop runs.
        const QString text = (m_setAside.size() == 1 ? "A damaged file was kept as " : "Damaged files were kept as ")
            + m_setAside.join(" and ");
        QTimer::singleShot(0, this, [this, text]() { emit notice(text); });
    }
    if (!m_unreadable.isEmpty()) {
        const QString text = m_unreadable.join(" and ") + " could not be read, so changes to it are not saved this time";
        QTimer::singleShot(0, this, [this, text]() { emit notice(text); });
    }
}

static void ensurePrivateDir(const QString &dirPath) {
    QDir().mkpath(dirPath);
    QFile::setPermissions(dirPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

constexpr int maxHistoryEntries = 5000;

// Reads a file that holds one JSON array. A file with anything else in it is moved aside
// first: it would load as an empty list, and the next save would then replace it for good.
// A file that exists but cannot be read, or is damaged and cannot be moved aside, sets
// *unreadable: the caller must then not save over it.
static QJsonArray readArrayFile(const QString &path, QStringList *setAside, bool *unreadable,
                                bool mayMoveAside = true) {
    QFile file(path);
    if (!file.exists())
        return {};
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("nodaysidle: %s exists but could not be opened (%s)", qPrintable(path), qPrintable(file.errorString()));
        *unreadable = true;
        return {};
    }
    const QByteArray bytes = file.readAll();
    const bool readFailed = file.error() != QFileDevice::NoError;
    file.close();
    if (readFailed) {
        *unreadable = true;
        return {};
    }
    if (bytes.trimmed().isEmpty())
        return {};
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error == QJsonParseError::NoError && doc.isArray())
        return doc.array();
    if (!mayMoveAside) {
        *unreadable = true;
        return {};
    }
    const QString kept = path + ".corrupt-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    if (QFile::rename(path, kept)) {
        qWarning("nodaysidle: %s is not readable as a list; kept as %s", qPrintable(path), qPrintable(kept));
        setAside->append(QFileInfo(kept).fileName());
    } else {
        qWarning("nodaysidle: %s is not readable as a list and could not be moved aside", qPrintable(path));
        *unreadable = true;
    }
    return {};
}

static QString historyPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/history.json";
}

static QString sessionPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/session.json";
}

void Backend::loadSession() {
    QFile file(sessionPath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    m_lastSessionJson = file.readAll();
    const QJsonObject root = QJsonDocument::fromJson(m_lastSessionJson).object();
    for (const auto &value : root.value("urls").toArray()) {
        const QString url = value.toString();
        if (!url.isEmpty())
            m_sessionTabs.append(url);
    }
    m_sessionIndex = root.value("index").toInt(0);
}

void Backend::saveSession(const QVariantList &urls, int current) {
    if (m_privateSession)
        return;
    QJsonObject root;
    root["urls"] = QJsonArray::fromVariantList(urls);
    root["index"] = current;
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
    // Tab switches and quit both save: skip the fsync when nothing changed.
    if (payload == m_lastSessionJson)
        return;
    const QString path = sessionPath();
    ensurePrivateDir(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return;
    }
    if (file.commit()) {
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
        m_lastSessionJson = payload;
    }
}

void Backend::loadHistory() {
    for (const auto &entry : readArrayFile(historyPath(), &m_setAside, &m_historyReadOnly))
        m_history.append(entry.toObject().toVariantMap());
    // The cap holds on load too: a file written by hand or by an older build may be longer.
    if (m_history.size() > maxHistoryEntries)
        m_history.remove(0, m_history.size() - maxHistoryEntries);
    historyReplaced();
    if (m_historyReadOnly)
        m_unreadable << "history.json";
}

void Backend::markHistoryChanged() {
    m_historyDirty = true;
    m_historySave.start();
}

namespace {

Backend::HistoryWriteHooks &historyHooks() {
    static Backend::HistoryWriteHooks hooks;
    return hooks;
}

// Runs on a worker thread and touches nothing of the Backend: the list is the copy taken when
// the write started.
bool writeHistoryFile(const QVariantList &history, const QString &path, quint64 version,
                      const Backend::HistoryWriteHooks &hooks) {
    if (hooks.before)
        hooks.before(version);
    bool ok = false;
    do {
        ensurePrivateDir(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            break;
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        QJsonArray array;
        for (const auto &entry : history)
            array.append(QJsonObject::fromVariantMap(entry.toMap()));
        const QByteArray payload = QJsonDocument(array).toJson(QJsonDocument::Compact);
        if (file.write(payload) != payload.size()) {
            file.cancelWriting();
            break;
        }
        ok = file.commit();
        if (ok)
            QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    } while (false);
    if (!ok)
        qWarning("nodaysidle: history could not be written to %s", qPrintable(path));
    if (hooks.after)
        hooks.after(version, int(history.size()), ok);
    return ok;
}

}  // namespace

void Backend::setHistoryWriteHooks(const HistoryWriteHooks &hooks) {
    historyHooks() = hooks;
}

Backend::~Backend() {
    flushHistory();
}

void Backend::saveHistoryAsync() {
    m_historySave.stop();
    if (m_historyReadOnly)
        return;
    if (m_historyInFlight) {
        m_historyWriteQueued = true;
        return;
    }
    if (!m_historyDirty)
        return;
    // Dirty again if this write fails, so the next one (or the quit) tries once more.
    m_historyDirty = false;
    m_historyInFlight = true;
    m_historyFuture = QtConcurrent::run(writeHistoryFile, m_history, historyPath(), ++m_historyWriteSeq, historyHooks());
    m_historyWatcher.setFuture(m_historyFuture);
}

void Backend::waitForHistoryWrite() {
    if (!m_historyInFlight)
        return;
    m_historyFuture.waitForFinished();
    if (!m_historyFuture.result())
        m_historyDirty = true;
    m_historyInFlight = false;
}

void Backend::historyWriteFinished() {
    // A flush may have collected this write already, and a newer one may be running by now.
    if (!m_historyInFlight || !m_historyFuture.isFinished())
        return;
    waitForHistoryWrite();
    if (m_historyWriteQueued) {
        m_historyWriteQueued = false;
        saveHistoryAsync();
    }
}

void Backend::flushHistory() {
    m_historySave.stop();
    m_historyWriteQueued = false;
    waitForHistoryWrite();
    if (!m_historyDirty || m_historyReadOnly)
        return;
    saveHistoryAsync();
    waitForHistoryWrite();
}

static QString originOf(const QString &url) {
    return QUrl(url).adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo)
            .toString();
}

QStringList Backend::visitedOrigins() const {
    QSet<QString> origins = m_visitedOrigins;
    for (const auto &entry : m_history)
        origins.insert(originOf(entry.toMap()["url"].toString()));
    return QStringList(origins.cbegin(), origins.cend());
}

void Backend::recordVisit(const QString &url, const QString &title) {
    if (!url.startsWith("http://") && !url.startsWith("https://"))
        return;
    m_visitedOrigins.insert(originOf(url));
    if (m_privateSession)
        return;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    // Same page again (reload, or the title arriving late): refresh the newest entry.
    if (!m_history.isEmpty()) {
        QVariantMap last = m_history.last().toMap();
        if (last["url"].toString() == url) {
            if (title.isEmpty() || last["title"].toString() == title)
                return;
            last["title"] = title;
            m_history.last() = last;
            historyLastEdited();
            markHistoryChanged();
            return;
        }
    }
    QVariantMap entry;
    entry["url"] = url;
    entry["title"] = title.isEmpty() ? url : title;
    entry["time"] = now;
    m_history.append(entry);
    if (m_history.size() > maxHistoryEntries)
        m_history.remove(0, m_history.size() - maxHistoryEntries);
    historyAppended();
    markHistoryChanged();
}

int Backend::addImportedHistory(const QVariantList &items) {
    if (m_privateSession)
        return 0;
    QSet<QString> known;
    for (const auto &entry : m_history) {
        const QVariantMap e = entry.toMap();
        known.insert(e["url"].toString() + '\n' + e["time"].toString());
    }
    int added = 0;
    for (const auto &item : items) {
        QVariantMap entry = item.toMap();
        const QString key = entry["url"].toString() + '\n' + entry["time"].toString();
        if (entry["url"].toString().isEmpty() || entry["time"].toLongLong() <= 0 || known.contains(key))
            continue;
        if (entry["title"].toString().isEmpty())
            entry["title"] = entry["url"];
        known.insert(key);
        m_history.append(entry);
        ++added;
    }
    if (added == 0)
        return 0;
    std::stable_sort(m_history.begin(), m_history.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["time"].toLongLong() < b.toMap()["time"].toLongLong();
    });
    if (m_history.size() > maxHistoryEntries)
        m_history = m_history.mid(m_history.size() - maxHistoryEntries);
    historyReplaced();
    m_historyDirty = true;
    saveHistoryAsync();
    return added;
}

int Backend::addImportedBookmarks(const QString &folder, const QVariantList &items) {
    if (m_privateSession) {
        emit notice("Bookmarks cannot be changed in a private window");
        return 0;
    }
    QSet<QString> known;
    for (const auto &b : m_bookmarks)
        known.insert(b.toMap()["url"].toString().trimmed().toLower());
    int added = 0;
    for (const auto &item : items) {
        const QVariantMap source = item.toMap();
        const QString url = source["url"].toString().trimmed();
        if ((!url.startsWith("http://") && !url.startsWith("https://")) || known.contains(url.toLower()))
            continue;
        known.insert(url.toLower());
        const QString title = source["title"].toString().trimmed();
        m_bookmarks.append(QVariantMap{{"title", title.isEmpty() ? url : title}, {"url", url}, {"folder", folder}});
        ++added;
    }
    if (added > 0) {
        saveBookmarks();
        emit bookmarksChanged();
    }
    return added;
}

namespace {

// Qt's own case-insensitive contains() treats half of a surrogate pair differently from the
// folded text, so a text with a half is searched with it, not with the index.
bool hasLoneSurrogate(const QString &text) {
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c.isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate())
            ++i;
        else if (c.isSurrogate())
            return true;
    }
    return false;
}

QString foldedKey(const QVariantMap &entry) {
    return (entry["url"].toString() + QChar(0) + entry["title"].toString()).toCaseFolded();
}

}  // namespace

void Backend::historyReplaced() {
    ++m_historyGen;
    m_historyFoldedValid = false;
}

void Backend::historyAppended() {
    ++m_historyGen;
    if (!m_historyFoldedValid)
        return;
    m_historyFolded.append(foldedKey(m_history.last().toMap()));
    while (m_historyFolded.size() > m_history.size())
        m_historyFolded.removeFirst();
}

void Backend::historyLastEdited() {
    ++m_historyGen;
    if (m_historyFoldedValid)
        m_historyFolded.last() = foldedKey(m_history.last().toMap());
}

// The index joins URL and title with a NUL, and Qt's case-insensitive contains() treats half a
// surrogate pair differently from the folded text: a text with either is searched field by field.
bool Backend::foldedSearchable(const QString &needle) const {
    return !needle.contains(QChar(0)) && !hasLoneSurrogate(needle);
}

// The rows of m_history, newest first, whose URL or title contains the text, ignoring case.
// The search stops once it has `want` rows and goes on from there when asked for more, so a
// keystroke costs the rows it shows, not the whole history. Typing usually extends the text
// before it, and then only the rows that matched before can match, and the rows not looked at
// yet are looked at with the longer text.
Backend::HistoryMatches Backend::historyMatches(const QString &needle, qsizetype want) {
    HistoryMatches out;
    if (!foldedSearchable(needle)) {
        for (int i = m_history.size() - 1; i >= 0; --i) {
            const QVariantMap entry = m_history[i].toMap();
            if (entry["url"].toString().contains(needle, Qt::CaseInsensitive)
                || entry["title"].toString().contains(needle, Qt::CaseInsensitive))
                out.rows.append(i);
        }
        return out;
    }
    if (!m_historyFoldedValid) {
        m_historyFolded.clear();
        m_historyFolded.reserve(m_history.size());
        for (const auto &entry : std::as_const(m_history))
            m_historyFolded.append(foldedKey(entry.toMap()));
        m_historyFoldedValid = true;
    }
    const QString folded = needle.toCaseFolded();
    const QStringMatcher matcher(folded, Qt::CaseSensitive);
    const bool current = m_matchGen == m_historyGen;
    if (!current || folded != m_matchNeedle) {
        if (current && !m_matchNeedle.isEmpty() && folded.contains(m_matchNeedle)) {
            QList<int> kept;
            for (int row : std::as_const(m_matchRows))
                if (matcher.indexIn(m_historyFolded.at(row)) >= 0)
                    kept.append(row);
            m_matchRows = kept;
        } else {
            m_matchRows.clear();
            m_matchNext = int(m_history.size()) - 1;
        }
        m_matchGen = m_historyGen;
        m_matchNeedle = folded;
    }
    while (m_matchRows.size() < want && m_matchNext >= 0) {
        if (matcher.indexIn(m_historyFolded.at(m_matchNext)) >= 0)
            m_matchRows.append(m_matchNext);
        --m_matchNext;
    }
    out.rows = m_matchRows;
    out.complete = m_matchNext < 0;
    return out;
}

// Appends history rows matching the text, newest first, one per URL not in `seen`, until
// `result` holds `limit` rows. Rows are fetched a few at a time, as many as the result still needs.
void Backend::appendHistoryMatches(const QString &needle, int limit, QSet<QString> &seen, QVariantList &result) {
    if (result.size() >= limit)
        return;
    HistoryMatches matches = historyMatches(needle, limit - result.size());
    for (qsizetype i = 0; result.size() < limit; ++i) {
        if (i == matches.rows.size()) {
            if (matches.complete)
                break;
            matches = historyMatches(needle, i + (limit - result.size()) + 8);
            if (i == matches.rows.size())
                break;
        }
        const QVariantMap entry = m_history[matches.rows.at(i)].toMap();
        const QString url = entry["url"].toString();
        if (!seen.contains(url)) {
            seen.insert(url);
            result.append(entry);
        }
    }
}

QVariantList Backend::searchHistory(const QString &query, int limit) {
    QVariantList result;
    const QString needle = query.trimmed();
    if (needle.isEmpty()) {
        for (int i = m_history.size() - 1; i >= 0 && result.size() < limit; --i)
            result.append(m_history[i].toMap());
        return result;
    }
    QSet<QString> seen;
    appendHistoryMatches(needle, limit, seen, result);
    return result;
}

QVariantList Backend::suggest(const QString &query, int limit) {
    QVariantList result;
    const QString needle = query.trimmed();
    if (needle.isEmpty() || limit <= 0)
        return result;
    QSet<QString> seen;
    // Bookmarks first, as they are few; then the history from the newest page.
    if (foldedSearchable(needle)) {
        if (m_bookmarksFoldedFor.constData() != m_bookmarks.constData() || m_bookmarksFolded.size() != m_bookmarks.size()) {
            m_bookmarksFoldedFor = m_bookmarks;
            m_bookmarksFolded.clear();
            for (const auto &entry : std::as_const(m_bookmarks))
                m_bookmarksFolded.append(foldedKey(entry.toMap()));
        }
        const QStringMatcher matcher(needle.toCaseFolded(), Qt::CaseSensitive);
        for (int i = 0; i < m_bookmarks.size() && result.size() < limit; ++i) {
            if (matcher.indexIn(m_bookmarksFolded.at(i)) < 0)
                continue;
            const QVariantMap entry = m_bookmarks[i].toMap();
            const QString url = entry["url"].toString();
            if (!seen.contains(url)) {
                seen.insert(url);
                result.append(entry);
            }
        }
    } else {
        for (int i = 0; i < m_bookmarks.size() && result.size() < limit; ++i) {
            const QVariantMap entry = m_bookmarks[i].toMap();
            const QString url = entry["url"].toString();
            if (seen.contains(url))
                continue;
            if (url.contains(needle, Qt::CaseInsensitive) || entry["title"].toString().contains(needle, Qt::CaseInsensitive)) {
                seen.insert(url);
                result.append(entry);
            }
        }
    }
    appendHistoryMatches(needle, limit, seen, result);
    return result;
}

void Backend::clearHistory() {
    // Each clear that removes something is one level of Undo; clearing an empty history adds none.
    if (!m_history.isEmpty()) {
        m_historyUndo.append(m_history);
        emit historyUndoChanged();
    }
    m_history.clear();
    historyReplaced();
    m_historyDirty = true;
    saveHistoryAsync();
}

void Backend::undoClearHistory() {
    if (m_historyUndo.isEmpty())
        return;
    // Pages visited since the clear are newer than anything it removed: keep them after it.
    m_history = m_historyUndo.takeLast() + m_history;
    if (m_history.size() > maxHistoryEntries)
        m_history = m_history.mid(m_history.size() - maxHistoryEntries);
    historyReplaced();
    m_historyDirty = true;
    saveHistoryAsync();
    emit historyUndoChanged();
}

QString Backend::homeUrl() const {
    return startPage();
}

void Backend::loadKeys() {
    // AI keys come from the environment, falling back to fish config when launched outside a shell.
    m_jevKey = qEnvironmentVariable("TYPESAFE_API_KEY");
    if (m_jevKey.isEmpty())
        m_jevKey = findKeyInFish("TYPESAFE_API_KEY");

    m_deepseekKey = qEnvironmentVariable("DEEPSEEK_API_KEY");
    if (m_deepseekKey.isEmpty())
        m_deepseekKey = findKeyInFish("DEEPSEEK_API_KEY");
}

namespace {

// fish escapes bytes as \xNN inside fish_variables (and shells accept a quoted value).
QString decodeFishValue(const QString &value) {
    QString out;
    out.reserve(value.size());
    for (int i = 0; i < value.size(); ++i) {
        const QChar character = value.at(i);
        if (character == '\\' && i + 3 < value.size() && value.at(i + 1) == 'x') {
            bool ok = false;
            const ushort code = value.mid(i + 2, 2).toUShort(&ok, 16);
            if (ok) {
                out.append(QChar(code));
                i += 3;
                continue;
            }
        }
        out.append(character);
    }
    return out;
}

}  // namespace

QString Backend::findKeyInFish(const QString &target) {
    const QString home = QDir::homePath();
    // 1. secrets.fish: `set -gx NAME value`, also set -x and set -Ux.
    QFile secrets(home + "/.config/fish/secrets.fish");
    if (secrets.open(QIODevice::ReadOnly | QIODevice::Text)) {
        static const QRegularExpression assignment(R"(^\s*set\s+(?:-[A-Za-z]+\s+)*(\w+)\s+(.+?)\s*$)");
        // fish starts a comment at a # that begins a word, so a value that is only a comment is empty.
        static const QRegularExpression inlineComment(R"((?:^|\s+)#.*$)");
        while (!secrets.atEnd()) {
            const QString line = QString::fromUtf8(secrets.readLine()).trimmed();
            if (line.startsWith('#'))
                continue;
            const auto match = assignment.match(line);
            if (!match.hasMatch() || match.captured(1) != target)
                continue;
            QString value = match.captured(2);
            if (value.startsWith('"') || value.startsWith('\'')) {
                const QChar quote = value.at(0);
                const qsizetype close = value.indexOf(quote, 1);
                if (close > 0)
                    value = value.mid(1, close - 1);
            } else {
                value.remove(inlineComment);
                value = value.trimmed();
            }
            value = decodeFishValue(value);
            if (!value.isEmpty())
                return value;
        }
    }

    // 2. fish_variables: `SETUVAR --export NAME:value`, with \xNN escapes.
    QFile vars(home + "/.config/fish/fish_variables");
    if (vars.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!vars.atEnd()) {
            const QString line = QString::fromUtf8(vars.readLine()).trimmed();
            if (!line.startsWith("SETUVAR "))
                continue;
            const QString marker = target + ":";
            const int at = line.indexOf(marker);
            if (at < 0 || (at > 0 && !line.at(at - 1).isSpace()))
                continue;
            const QString value = decodeFishValue(line.mid(at + marker.length()).trimmed());
            if (!value.isEmpty())
                return value;
        }
    }

    return QString();
}

void Backend::loadBookmarks() {
    m_bookmarks.clear();
    m_bookmarkUrls.clear();
    const QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    for (const auto &val : readArrayFile(dataPath + "/bookmarks.json", &m_setAside, &m_bookmarksReadOnly,
                                         !m_privateSession))
        m_bookmarks.append(val.toObject().toVariantMap());
    if (m_bookmarksReadOnly)
        m_unreadable << "bookmarks.json";
    reindexBookmarks();

    const QString markerPath = dataPath + "/.bookmarks_unseeded";
    if (m_privateSession || QFileInfo::exists(markerPath))
        return;

    // Earlier versions seeded these four; strip them once so manually starred ones stay.
    static const QSet<QString> seeded{"Gemini|https://gemini.google.com", "Google|https://google.com",
                                      "GitHub|https://github.com", "YouTube|https://youtube.com"};
    const int before = m_bookmarks.size();
    m_bookmarks.erase(std::remove_if(m_bookmarks.begin(), m_bookmarks.end(), [](const QVariant &b) {
        const QVariantMap m = b.toMap();
        return !m.contains("folder") && seeded.contains(m["title"].toString() + "|" + m["url"].toString());
    }), m_bookmarks.end());
    if (m_bookmarks.size() != before)
        saveBookmarks();

    ensurePrivateDir(dataPath);
    QFile marker(markerPath);
    if (marker.open(QIODevice::WriteOnly))
        marker.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
}

void Backend::saveBookmarks() {
    reindexBookmarks();
    if (m_bookmarksReadOnly)
        return;
    const QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString path = dataPath + "/bookmarks.json";
    ensurePrivateDir(dataPath);
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        QJsonArray arr;
        for (const auto &v : m_bookmarks) {
            arr.append(QJsonObject::fromVariantMap(v.toMap()));
        }
        const QByteArray payload = QJsonDocument(arr).toJson(QJsonDocument::Indented);
        if (file.write(payload) != payload.size()) {
            file.cancelWriting();
            return;
        }
        if (file.commit())
            QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    }
}

bool Backend::isBookmarked(const QString &url) {
    // Kept in a set: the star's binding asks this on every re-evaluation.
    return m_bookmarkUrls.contains(url.trimmed().toLower());
}

void Backend::reindexBookmarks() {
    m_bookmarkUrls.clear();
    for (const auto &bookmark : std::as_const(m_bookmarks))
        m_bookmarkUrls.insert(bookmark.toMap()["url"].toString().trimmed().toLower());
}

void Backend::toggleBookmark(const QString &title, const QString &url) {
    if (m_privateSession) {
        emit notice("Bookmarks cannot be changed in a private window");
        return;
    }
    const QString norm = url.trimmed().toLower();
    if (norm.isEmpty() || norm == "about:blank" || norm.startsWith("qrc:"))
        return;

    for (int i = 0; i < m_bookmarks.size(); ++i) {
        if (m_bookmarks[i].toMap()["url"].toString().trimmed().toLower() == norm) {
            m_bookmarks.removeAt(i);
            saveBookmarks();
            emit bookmarksChanged();
            return;
        }
    }

    QVariantMap bm;
    bm["title"] = title.trimmed().isEmpty() ? url : title.trimmed();
    bm["url"] = url.trimmed();
    m_bookmarks.append(bm);
    saveBookmarks();
    emit bookmarksChanged();
}

void Backend::removeBookmark(const QString &url) {
    if (m_privateSession) {
        emit notice("Bookmarks cannot be changed in a private window");
        return;
    }
    const QString norm = url.trimmed().toLower();
    for (int i = 0; i < m_bookmarks.size(); ++i) {
        if (m_bookmarks[i].toMap()["url"].toString().trimmed().toLower() == norm) {
            m_bookmarkBackup = m_bookmarks[i].toMap();
            m_bookmarkBackupValid = true;
            m_bookmarks.removeAt(i);
            saveBookmarks();
            emit bookmarksChanged();
            return;
        }
    }
}

void Backend::undoRemoveBookmark() {
    if (m_privateSession) {
        emit notice("Bookmarks cannot be changed in a private window");
        return;
    }
    if (!m_bookmarkBackupValid)
        return;
    m_bookmarks.append(m_bookmarkBackup);
    m_bookmarkBackupValid = false;
    m_bookmarkBackup.clear();
    saveBookmarks();
    emit bookmarksChanged();
}

QString Backend::readResource(const QString &path) const {
    // Only the app's own resources: nothing may turn this into a file reader.
    if (!path.startsWith(":/"))
        return QString();
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QString Backend::pdfPath(const QString &title) const {
    static const QRegularExpression unsafe("[^A-Za-z0-9._ -]");
    QString name = title.trimmed();
    name.replace(unsafe, "_");
    // Cap stem length well below Linux NAME_MAX (255) so long <title>s never hit ENAMETOOLONG.
    if (name.size() > 120)
        name = name.left(120).trimmed();
    while (name.endsWith(QLatin1Char('.')))
        name.chop(1);
    name = name.trimmed();
    if (name.isEmpty())
        name = "page";
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    QString path = dir.filePath(name + ".pdf");
    for (int n = 1; QFileInfo::exists(path); ++n)
        path = dir.filePath(QString("%1 (%2).pdf").arg(name).arg(n));
    return path;
}

QString Backend::downloadDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
}

void Backend::openPath(const QString &path) const {
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// Types whose desktop handler runs code or launches something: programs, scripts (every
// script type in shared-mime-info derives from application/x-executable), desktop entries,
// AppImages, Windows programs and shortcuts (Wine), Java, installer packages.
static const char *const kRunnableTypes[] = {
    "application/x-executable", "application/x-sharedlib", "application/x-pie-executable",
    "application/x-shellscript", "text/x-shellscript", "application/x-desktop",
    "application/vnd.appimage", "application/x-iso9660-appimage",
    "application/x-ms-dos-executable", "application/x-msdownload",
    "application/vnd.microsoft.portable-executable", "application/x-msi",
    "application/x-ms-shortcut", "application/x-mswinurl", "application/x-bat",
    "application/x-powershell", "application/java-archive", "application/x-java-archive",
    "application/x-java-jnlp-file", "application/vnd.flatpak", "application/vnd.flatpak.ref",
    "application/vnd.flatpak.repo", "application/vnd.debian.binary-package",
    "application/x-deb", "application/x-rpm", "application/vnd.snap",
};

bool Backend::canOpenDownload(const QString &path) const {
    // Judged from the saved file only (its name on disk, its first bytes, its mode), never from
    // the type the page sent. xdg-open may go by either the name or the content, so both count.
    const QFileInfo info(path);
    if (path.isEmpty() || info.isSymLink() || !info.isFile())
        return false;
    if (info.permissions() & (QFile::ExeOwner | QFile::ExeUser | QFile::ExeGroup | QFile::ExeOther))
        return false;
    static const QMimeDatabase db;
    const QMimeType types[] = {
        db.mimeTypeForFile(info, QMimeDatabase::MatchExtension),
        db.mimeTypeForFile(info, QMimeDatabase::MatchContent),
        db.mimeTypeForFile(info, QMimeDatabase::MatchDefault),
    };
    for (const QMimeType &type : types) {
        for (const char *runnable : kRunnableTypes) {
            if (type.inherits(QString::fromLatin1(runnable)))
                return false;
        }
    }
    return true;
}

bool Backend::removePartialDownload(const QString &dir, const QString &partialFileName) const {
    if (dir.isEmpty() || partialFileName.isEmpty() || partialFileName.contains(QLatin1Char('/'))
        || !partialFileName.endsWith(QLatin1String(".download")))
        return false;
    const QString path = QDir(dir).filePath(partialFileName);
    const QFileInfo info(path);
    if (info.isSymLink() || !info.isFile())
        return false;
    return QFile::remove(path);
}

QString Backend::partialDownloadFor(const QString &dir, const QString &downloadFileName,
                                    qint64 receivedBytes) const {
    if (dir.isEmpty() || downloadFileName.isEmpty() || downloadFileName.contains(QLatin1Char('/')))
        return QString();
    const QString exact = downloadFileName + QLatin1String(".download");
    // Chromium's uniquified temp name when the plain "<name>.download" was already taken.
    const QRegularExpression renamed(
        QLatin1String("^") + QRegularExpression::escape(downloadFileName)
        + QLatin1String(" \\(\\d+\\)\\.download$"));
    // NoSymLinks drops a link named like a partial; Files drops a directory.
    const QFileInfoList entries =
        QDir(dir).entryInfoList(QDir::Files | QDir::NoSymLinks | QDir::Hidden);
    QString sizeMatch, onlyStem;
    int stemMatches = 0;
    for (const QFileInfo &fi : entries) {
        const QString name = fi.fileName();
        if (name != exact && !renamed.match(name).hasMatch())
            continue;
        ++stemMatches;
        onlyStem = name;
        if (sizeMatch.isEmpty() && fi.size() == receivedBytes)
            sizeMatch = name;
    }
    if (!sizeMatch.isEmpty())
        return sizeMatch;
    return stemMatches == 1 ? onlyStem : QString();
}

bool Backend::openDownload(const QString &path) const {
    if (!canOpenDownload(path))
        return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void Backend::copyText(const QString &text) {
    QGuiApplication::clipboard()->setText(text);
}

void Backend::copySecret(const QString &text) {
    auto *mime = new QMimeData;
    mime->setText(text);
    // KDE's hint, also honoured by cliphist/clipman-style managers that check it: keep the
    // password out of clipboard history.
    mime->setData("x-kde-passwordManagerHint", "secret");
    QGuiApplication::clipboard()->setMimeData(mime);
    m_secretOnClipboard.fill(QChar(0));
    m_secretOnClipboard = text;
    m_secretClear.start();
}

void Backend::clearSecretClipboard() {
    m_secretClear.stop();
    if (m_secretOnClipboard.isEmpty())
        return;
    QClipboard *clipboard = QGuiApplication::clipboard();
    // Only clear what we put there: a later copy by the user stays.
    if (clipboard->text() == m_secretOnClipboard)
        clipboard->clear();
    m_secretOnClipboard.fill(QChar(0));
    m_secretOnClipboard.clear();
}

QString Backend::cleanInput(const QString &input) {
    // A pasted or passed-on address never legitimately holds a line break, and one would
    // split it into two lines on the single-instance socket.
    QString cleaned = input;
    cleaned.remove(QLatin1Char('\r'));
    cleaned.remove(QLatin1Char('\n'));
    return cleaned.trimmed();
}

namespace {

struct LocalBang {
    const char *tag;
    const char *searchTemplate;
};

constexpr LocalBang localBangs[] = {
    {"aw", "https://wiki.archlinux.org/index.php?search=%s"},
    {"aur", "https://aur.archlinux.org/packages?K=%s"},
    {"pkg", "https://archlinux.org/packages/?q=%s"},
    {"gh", "https://github.com/search?q=%s"},
    {"yt", "https://www.youtube.com/results?search_query=%s"},
    {"w", "https://en.wikipedia.org/w/index.php?search=%s"},
    {"ddg", "https://duckduckgo.com/?q=%s"},
    {"g", "https://www.google.com/search?q=%s"},
    {"b", "https://search.brave.com/search?q=%s"},
    {"sp", "https://www.startpage.com/do/search?query=%s"},
    {"k", "https://kagi.com/search?q=%s"},
    {"mdn", "https://developer.mozilla.org/en-US/search?q=%s"},
    {"so", "https://stackoverflow.com/search?q=%s"},
    {"crates", "https://crates.io/search?q=%s"},
    {"npm", "https://www.npmjs.com/search?q=%s"},
    {"pypi", "https://pypi.org/search/?q=%s"},
};

QString resolveLocalBang(const QString &cleaned) {
    if (!cleaned.startsWith(QLatin1Char('!')))
        return {};
    qsizetype sep = -1;
    for (qsizetype i = 1; i < cleaned.size(); ++i) {
        if (cleaned.at(i).isSpace()) {
            sep = i;
            break;
        }
    }
    if (sep <= 1)
        return {};
    const QString tag = cleaned.mid(1, sep - 1).toLower();
    const QString query = cleaned.mid(sep + 1).trimmed();
    if (query.isEmpty())
        return {};
    for (const LocalBang &bang : localBangs) {
        if (tag == QLatin1String(bang.tag))
            return Preferences::searchUrl(QString::fromLatin1(bang.searchTemplate), query);
    }
    return {};
}

}  // namespace

QString Backend::cleanUrl(const QString &url) const {
    return AdBlocker::cleanUrl(url);
}

QString Backend::normalizeAddress(const QString &input, const QString &searchTemplate, bool allowRelativePaths) {
    const QString cleaned = cleanInput(input);
    const QString bangUrl = resolveLocalBang(cleaned);
    if (!bangUrl.isEmpty())
        return bangUrl;
    const QString address = addressFor(input, allowRelativePaths);
    // Otherwise it is a search, with the engine chosen in the settings.
    return address.isEmpty() ? Preferences::searchUrl(searchTemplate, cleaned) : address;
}

QString Backend::addressFor(const QString &input, bool allowRelativePaths) {
    const QString trimmed = cleanInput(input);
    if (trimmed.isEmpty())
        return "about:blank";
    // The start page is the one internal page that may be opened by address.
    if (trimmed == startPage())
        return trimmed;

    const QString lower = trimmed.toLower();
    static const QStringList schemes = {"http://", "https://", "about:", "file:"};
    for (const QString &scheme : schemes) {
        if (lower.startsWith(scheme))
            return scheme + trimmed.mid(scheme.length());
    }

    const bool pathLike = trimmed.startsWith('/') || trimmed.startsWith("~/")
        || (allowRelativePaths && (trimmed.startsWith("./") || trimmed.startsWith("../")));
    if (pathLike) {
        const QString path = trimmed.startsWith("~/") ? QDir::homePath() + trimmed.mid(1) : trimmed;
        if (QFileInfo::exists(path))
            return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString();
    }

    // Local servers speak plain http: localhost, IP literals and host:port.
    static const QRegularExpression local(
        R"(^(localhost|\d{1,3}(\.\d{1,3}){3}|\[[0-9a-fA-F:]+\]|[^\s/:]+:\d+)(:\d+)?([/?#]\S*)?$)");
    if (local.match(trimmed).hasMatch())
        return "http://" + trimmed;

    // Check if it looks like a domain (no whitespace, valid host labels and TLD).
    static const QRegularExpression whitespace(R"(\s)");
    static const QRegularExpression hostDelim(R"([/?#])");
    static const QRegularExpression validTld(R"(^([A-Za-z]{2,}|xn--[A-Za-z0-9-]{2,})$)");
    if (!trimmed.contains(whitespace)) {
        const qsizetype delim = trimmed.indexOf(hostDelim);
        const QString host = delim >= 0 ? trimmed.left(delim) : trimmed;
        const qsizetype lastDot = host.lastIndexOf('.');
        if (lastDot > 0 && !host.startsWith('.') && !host.endsWith('.') && !host.contains("..")) {
            const QString tld = host.mid(lastDot + 1);
            if (validTld.match(tld).hasMatch())
                return "https://" + trimmed;
        }
    }

    return {};
}

QVariantMap Backend::splitUrl(const QString &url) const {
    const QString lower = url.toLower();
    qsizetype prefixLen = 0;
    if (lower.startsWith("https://"))
        prefixLen = 8;
    else if (lower.startsWith("http://"))
        prefixLen = 7;
    if (prefixLen == 0)
        return {{"scheme", QString()}, {"host", QString()}, {"rest", url}};

    // For http(s) a backslash ends the authority exactly as "/" does (Chromium's URL parser
    // reads it as a slash), so "https://evil.net\@bank.com/" connects to evil.net.
    static const QRegularExpression authDelim(R"([/\\?#])");
    const qsizetype authEnd = url.indexOf(authDelim, prefixLen);
    const qsizetype authorityEnd = authEnd >= 0 ? authEnd : url.length();

    // Keep any userinfo out of the highlighted host so credentials cannot spoof a domain.
    const qsizetype atPos = url.lastIndexOf('@', authorityEnd - 1);
    const qsizetype hostStart = (atPos >= prefixLen) ? (atPos + 1) : prefixLen;

    qsizetype hostEnd = authorityEnd;
    if (hostStart < authorityEnd && url.at(hostStart) == '[') {
        const qsizetype closeBracket = url.indexOf(']', hostStart + 1);
        if (closeBracket > hostStart && closeBracket < authorityEnd)
            hostEnd = closeBracket + 1;
    } else {
        const qsizetype colonPos = url.indexOf(':', hostStart);
        if (colonPos >= hostStart && colonPos < authorityEnd)
            hostEnd = colonPos;
    }

    const QString host = url.mid(hostStart, hostEnd - hostStart);
    if (host.isEmpty())
        return {{"scheme", QString()}, {"host", QString()}, {"rest", url}};

    return {
        {"scheme", url.left(hostStart)},
        {"host", host},
        {"rest", url.mid(hostEnd)},
    };
}

namespace {

// TypeSafe reports failures in the response body, so Qt's errorString() alone hides the reason.
QString typesafeError(int status, const QByteArray &body, const QString &networkError) {
    QString detail;
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    const QJsonValue error = root.value("error");
    if (error.isObject()) {
        detail = error.toObject().value("message").toString();
        if (detail.isEmpty())
            detail = error.toObject().value("type").toString();
    } else if (error.isString()) {
        detail = error.toString();
    }
    if (detail.isEmpty())
        detail = root.value("message").toString();
    if (detail.isEmpty())
        detail = QString::fromUtf8(body).trimmed().left(300);

    QString summary;
    if (status == 401 || status == 403)
        summary = QString("TypeSafe API key rejected (%1): check TYPESAFE_API_KEY").arg(status);
    else if (status == 402)
        summary = "TypeSafe is out of credits or has a billing problem (402): top up or unset TYPESAFE_API_KEY";
    else if (status == 429)
        summary = "TypeSafe rate or spend limit reached (429): wait and retry";
    else if (status >= 500)
        summary = QString("TypeSafe server error (%1): retry in a moment").arg(status);
    else if (status >= 400)
        summary = QString("TypeSafe rejected the request (%1)").arg(status);
    else
        summary = "TypeSafe request failed: " + (networkError.isEmpty() ? QStringLiteral("no response") : networkError);

    return detail.isEmpty() ? summary : summary + "\n" + detail.left(300);
}

QString deepseekError(int status, const QByteArray &body, const QString &networkError) {
    QString detail;
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    const QJsonValue error = root.value("error");
    if (error.isObject()) {
        detail = error.toObject().value("message").toString();
        if (detail.isEmpty())
            detail = error.toObject().value("type").toString();
    } else if (error.isString()) {
        detail = error.toString();
    }
    if (detail.isEmpty())
        detail = root.value("message").toString();
    if (detail.isEmpty())
        detail = QString::fromUtf8(body).trimmed().left(300);

    QString summary;
    if (status == 401)
        summary = "DeepSeek API key rejected (401): check DEEPSEEK_API_KEY";
    else if (status == 402)
        summary = "DeepSeek balance is used up (402): top up at platform.deepseek.com";
    else if (status == 429)
        summary = "DeepSeek rate limit reached (429): wait and retry";
    else if (status >= 500)
        summary = QString("DeepSeek server busy or failing (%1): retry in a moment").arg(status);
    else if (status >= 400)
        summary = QString("DeepSeek rejected the request (%1)").arg(status);
    else
        summary = "DeepSeek request failed: " + (networkError.isEmpty() ? QStringLiteral("no response") : networkError);

    return detail.isEmpty() ? summary : summary + "\n" + detail.left(300);
}

}  // namespace

void Backend::abortScamInternal() {
    ++m_scamSeq;
    if (m_scamReply) {
        QNetworkReply *reply = m_scamReply;
        m_scamReply = nullptr;
        reply->abort();
    }
}

void Backend::cancelScam() {
    if (!m_scamReply)
        return;
    abortScamInternal();
}

void Backend::checkScam(const QString &title, const QString &url, const QString &text) {
    abortScamInternal();

    if (m_jevKey.isEmpty()) {
        emit assistantError("Set TYPESAFE_API_KEY in your shell.");
        return;
    }

    QUrl qurl(url);
    QString host = qurl.host();

    QNetworkRequest request(QUrl("https://api.typesafe.ai/v1/systemone"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", ("Bearer " + m_jevKey).toUtf8());
    request.setTransferTimeout(30000);

    QJsonObject state;
    state["host"] = host;
    state["title"] = title;
    state["text"] = text.left(12000);

    QJsonObject questions;
    QJsonObject q1, q2, q3;
    q1["type"] = "noul";
    q1["instructions"] = "Does the page in `state` present itself as a well-known brand, bank or service that its `host` does not belong to?";
    q2["type"] = "noul";
    q2["instructions"] = "Does the page in `state` ask the visitor for a password, one-time code, payment card or account recovery details?";
    q3["type"] = "noul";
    q3["instructions"] = "Does the page in `state` use threats, deadlines or alarming warnings to rush the visitor into acting?";
    questions["impersonation"] = q1;
    questions["credentials"] = q2;
    questions["pressure"] = q3;

    QJsonObject body;
    body["model"] = "jev-latest";
    body["state"] = state;
    body["questions"] = questions;

    auto *reply = m_nam.post(request, QJsonDocument(body).toJson());
    m_scamReply = reply;
    const int seq = m_scamSeq;
    connect(reply, &QNetworkReply::finished, this, [this, reply, seq, host]() {
        if (seq != m_scamSeq) {
            reply->deleteLater();
            return;
        }
        m_scamReply = nullptr;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // Read the body once: the error payload is the only place TypeSafe names the cause.
        const QByteArray payload = reply->readAll();
        const QJsonObject root = QJsonDocument::fromJson(payload).object();

        // A 2xx carrying an error object, or a body without answers, is a failure as well.
        if (reply->error() != QNetworkReply::NoError || status >= 400 || root.contains("error")) {
            const QString netErr = reply->error() == QNetworkReply::OperationCanceledError
                                       ? QStringLiteral("request timed out")
                                       : reply->errorString();
            emit assistantError(typesafeError(status, payload, netErr));
            reply->deleteLater();
            return;
        }
        const QJsonObject answers = root.value("answers").toObject();
        if (!answers.contains("impersonation") || !answers.contains("credentials") || !answers.contains("pressure")) {
            emit assistantError(typesafeError(status, payload, "the response carried no answers"));
            reply->deleteLater();
            return;
        }

        const double imp = answers.value("impersonation").toObject().value("noul").toDouble(0.0);
        const double cred = answers.value("credentials").toObject().value("noul").toDouble(0.0);
        const double press = answers.value("pressure").toObject().value("noul").toDouble(0.0);

        QString verdict = "No strong scam signals.";
        if (imp >= 0.7 && (cred >= 0.5 || press >= 0.7)) {
            verdict = "High risk: looks like a scam!";
        } else if (imp >= 0.7 || press >= 0.7) {
            verdict = "Be careful: some scam signals detected.";
        }

        emit scamResult(verdict, qRound(imp * 100), qRound(cred * 100), qRound(press * 100), host);
        reply->deleteLater();
    });
}

void Backend::abortAskInternal() {
    ++m_askSeq;
    if (m_askReply) {
        QNetworkReply *reply = m_askReply;
        m_askReply = nullptr;
        reply->abort();
    }
}

void Backend::cancelAsk() {
    if (!m_askReply)
        return;
    abortAskInternal();
    emit askDone();
}

void Backend::askPage(const QString &title, const QString &url, const QString &text, const QVariantList &messages) {
    abortAskInternal();

    if (m_deepseekKey.isEmpty()) {
        emit askError("Set DEEPSEEK_API_KEY in your shell.");
        return;
    }

    QNetworkRequest request(QUrl("https://api.deepseek.com/chat/completions"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", ("Bearer " + m_deepseekKey).toUtf8());
    request.setRawHeader("Accept", "text/event-stream");
    request.setTransferTimeout(60000);

    QJsonArray msgArray;
    QJsonObject sysMsg;
    sysMsg["role"] = "system";
    sysMsg["content"] = QString(
        "You help the person reading the web page below: answer their questions about it, summarize it, "
        "or explain parts of it. Use the page as your main source and say so when the page does not "
        "contain the answer. Be concise and direct. Reply in plain text, without Markdown formatting.\n\n"
        "Title: %1\nURL: %2\n<page>\n%3\n</page>")
        .arg(title, QUrl(url).adjusted(QUrl::RemoveUserInfo | QUrl::RemoveQuery | QUrl::RemoveFragment)
                        .toString(QUrl::FullyEncoded),
             text.left(50000));
    msgArray.append(sysMsg);

    for (const auto &entry : messages) {
        const QVariantMap map = entry.toMap();
        const QString role = map.value("role").toString();
        const QString content = map.value("content").toString();
        if ((role != "user" && role != "assistant") || content.isEmpty())
            continue;
        QJsonObject msg;
        msg["role"] = role;
        msg["content"] = content;
        msgArray.append(msg);
    }

    QJsonObject thinking;
    thinking["type"] = "disabled";

    QJsonObject body;
    body["model"] = "deepseek-flash";
    body["stream"] = true;
    body["max_tokens"] = 4000;
    body["thinking"] = thinking;
    body["messages"] = msgArray;

    QNetworkReply *reply = m_nam.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_askReply = reply;
    const int seq = m_askSeq;

    auto pending = std::make_shared<QByteArray>();
    auto processLine = [this](const QByteArray &rawLine) {
        const QByteArray line = rawLine.trimmed();
        if (!line.startsWith("data:"))
            return;
        const QByteArray payload = line.mid(5).trimmed();
        if (payload.isEmpty() || payload == "[DONE]")
            return;
        const QJsonObject obj = QJsonDocument::fromJson(payload).object();
        const QJsonArray choices = obj.value("choices").toArray();
        for (const auto &choice : choices) {
            const QJsonValue content = choice.toObject().value("delta").toObject().value("content");
            if (content.isString()) {
                const QString chunk = content.toString();
                if (!chunk.isEmpty())
                    emit askChunk(chunk);
            }
        }
    };

    connect(reply, &QNetworkReply::readyRead, this, [this, reply, seq, pending, processLine]() {
        if (seq != m_askSeq)
            return;
        pending->append(reply->readAll());
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400)
            return;
        qsizetype newline;
        while (seq == m_askSeq && (newline = pending->indexOf('\n')) >= 0) {
            processLine(pending->left(newline));
            pending->remove(0, newline + 1);
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, seq, pending, processLine]() {
        if (seq != m_askSeq) {
            reply->deleteLater();
            return;
        }
        m_askReply = nullptr;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray remaining = *pending + reply->readAll();
        if (reply->error() != QNetworkReply::NoError || status >= 400) {
            const QString netErr = reply->error() == QNetworkReply::OperationCanceledError
                                       ? QStringLiteral("transfer timed out")
                                       : reply->errorString();
            emit askError(deepseekError(status, remaining, netErr));
        } else {
            if (!remaining.isEmpty()) {
                const QList<QByteArray> lines = remaining.split('\n');
                for (const QByteArray &rawLine : lines) {
                    if (seq != m_askSeq)
                        break;
                    processLine(rawLine);
                }
            }
            if (seq == m_askSeq)
                emit askDone();
        }
        reply->deleteLater();
    });
}

// The item that turns Qt input into Chromium input for a WebEngineView: a private
// QtWebEngineCore class, found by name (there is no public accessor).
static QQuickItem *pageInputItem(QQuickItem *view) {
    QList<QQuickItem *> todo = view->childItems();
    while (!todo.isEmpty()) {
        QQuickItem *item = todo.takeFirst();
        if (QByteArray(item->metaObject()->className()).endsWith("RenderWidgetHostViewQtDelegateItem"))
            return item;
        todo += item->childItems();
    }
    return nullptr;
}

QString Backend::clickAt(QQuickItem *item, qreal x, qreal y) {
    const QString refused = QStringLiteral("refused");
    if (!item || !item->isVisible() || !item->window())
        return refused;
    if (!(x >= 0 && y >= 0 && x < item->width() && y < item->height()))
        return refused;
    // Delivered to the page's own input item, not through the window: whatever the browser
    // draws over the page there (a permission prompt, a bar) cannot receive this click.
    QQuickItem *input = pageInputItem(item);
    if (!input)
        return QStringLiteral("noinput");
    QQuickWindow *window = item->window();
    const QPointF local = input->mapFromItem(item, QPointF(x, y));
    if (!input->contains(local))
        return refused;
    const QPointF scene = item->mapToScene(QPointF(x, y));
    const QPointF global = window->mapToGlobal(scene);
    // A fresh timestamp per event, so two hint clicks on one spot are never read as a double click.
    const auto send = [&](QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, local, scene, global, button, buttons, Qt::NoModifier);
        event.setTimestamp(quint64(QDateTime::currentMSecsSinceEpoch()));
        QCoreApplication::sendEvent(input, &event);
    };
    send(QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
    send(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
    return QStringLiteral("clicked");
}

bool Backend::sendKey(QObject *webView, int key, int modifiers, const QString &text) {
    auto *item = qobject_cast<QQuickItem *>(webView);
    if (!item || !item->isVisible() || !item->window())
        return false;
    QQuickItem *input = pageInputItem(item);
    if (!input)
        return false;
    const auto mods = static_cast<Qt::KeyboardModifiers>(modifiers);
    const auto send = [&](QEvent::Type type) {
        QKeyEvent event(type, key, mods, text);
        event.setTimestamp(quint64(QDateTime::currentMSecsSinceEpoch()));
        QCoreApplication::sendEvent(input, &event);
    };
    send(QEvent::KeyPress);
    send(QEvent::KeyRelease);
    return true;
}

bool Backend::openPrivateWindow(const QString &url) {
    QStringList args{QStringLiteral("--private")};
    // Only an address this browser would open itself; anything else opens the start page.
    const QString address = url.isEmpty() ? QString() : normalizeAddress(url, m_searchTemplate, false);
    if (!address.isEmpty() && (address.startsWith(QLatin1String("https://")) || address.startsWith(QLatin1String("http://"))))
        args << address;
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), args)) {
        emit notice("Could not start a private window");
        return false;
    }
    return true;
}
