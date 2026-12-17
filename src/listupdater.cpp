#include "listupdater.h"

#include "prefs.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>

namespace {

constexpr qint64 maxSourcesFileBytes = 256 * 1024;

// A jar that keeps and offers nothing: a list server cannot set a cookie that comes back.
class NoCookieJar : public QNetworkCookieJar {
public:
    using QNetworkCookieJar::QNetworkCookieJar;
    QList<QNetworkCookie> cookiesForUrl(const QUrl &) const override { return {}; }
    bool setCookiesFromUrl(const QList<QNetworkCookie> &, const QUrl &) override { return false; }
};

QString whenText(const QDateTime &when) {
    return when.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString stateName(ListUpdater::State state) {
    switch (state) {
    case ListUpdater::State::Never: return QStringLiteral("never");
    case ListUpdater::State::Fetching: return QStringLiteral("fetching");
    case ListUpdater::State::Updated: return QStringLiteral("updated");
    case ListUpdater::State::Unchanged: return QStringLiteral("unchanged");
    case ListUpdater::State::Failed: return QStringLiteral("failed");
    }
    return {};
}

bool ruleLike(const QByteArray &line) {
    if (line.size() > 4096)
        return false;
    for (const char c : line)
        if (static_cast<unsigned char>(c) < 0x20 && c != '\t')
            return false;
    if (line.startsWith('|') || line.startsWith("@@") || line.startsWith('/'))
        return true;
    if (line.contains("##") || line.contains("#@#") || line.contains("#?#") || line.contains("#$#"))
        return true;
    const QList<QByteArray> fields = line.simplified().split(' ');
    if (fields.size() >= 2)
        return fields.first() == "0.0.0.0" || fields.first() == "127.0.0.1" || fields.first() == "::1";
    // One token: a domain, or a part of an address with a list's own marks (&ad_channel=,
    // -ad-manager/$~stylesheet). A bare word such as "Forbidden" is none of these.
    for (const char c : line)
        if (c == '.' || c == '*' || c == '/' || c == '^' || c == '$' || c == '=' || c == '&' || c == '?' || c == '_')
            return true;
    return false;
}

}  // namespace

QList<ListUpdater::Catalog> ListUpdater::builtinCatalog() {
    return {
        {QStringLiteral("easylist"), QStringLiteral("EasyList (ads)"),
         QStringLiteral("https://easylist.to/easylist/easylist.txt")},
        {QStringLiteral("easyprivacy"), QStringLiteral("EasyPrivacy (trackers)"),
         QStringLiteral("https://easylist.to/easylist/easyprivacy.txt")},
        {QStringLiteral("cookies"), QStringLiteral("EasyList Cookie List (cookie notices)"),
         QStringLiteral("https://secure.fanboy.co.nz/fanboy-cookiemonster.txt")},
    };
}

QString ListUpdater::fileForNamed(const QString &id) {
    return QStringLiteral("list-") + id + QStringLiteral(".txt");
}

QString ListUpdater::idForSource(const QUrl &url) {
    const QByteArray digest = QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex();
    return QStringLiteral("source-") + QString::fromLatin1(digest.left(10));
}

QString ListUpdater::refusedAddress(const QUrl &url) {
    if (!url.isValid() || url.isRelative())
        return QStringLiteral("This is not a web address.");
    if (url.scheme() == QLatin1String("http"))
        return QStringLiteral("Only https addresses are used, and this one starts with http.");
    if (url.scheme() != QLatin1String("https"))
        return QStringLiteral("Only https addresses are used.");
    if (!url.userInfo().isEmpty())
        return QStringLiteral("An address with a user name or password is not used.");
    if (url.host().isEmpty())
        return QStringLiteral("The address has no host name.");
    return {};
}

QString ListUpdater::notAFilterList(const QByteArray &body) {
    if (body.isEmpty())
        return QStringLiteral("The answer is empty.");
    if (body.contains('\0'))
        return QStringLiteral("The answer is binary data, not a text list.");
    const QByteArray head = body.left(64 * 1024);
    int control = 0;
    for (const char c : head)
        if (static_cast<unsigned char>(c) < 0x20 && c != '\t' && c != '\n' && c != '\r')
            ++control;
    if (control * 100 > head.size())
        return QStringLiteral("The answer is binary data, not a text list.");
    const QByteArray start = (head.startsWith("\xEF\xBB\xBF") ? head.mid(3) : head).left(2048).trimmed().toLower();
    if (start.startsWith("<!doctype") || start.startsWith('<') || start.contains("<html") || start.contains("<body"))
        return QStringLiteral("The answer is a web page, not a filter list.");
    if (start.startsWith('{'))
        return QStringLiteral("The answer is data in another format, not a filter list.");
    // Any of the first lines that are not comments may show it is a list: one odd line at the top
    // of a real list does not refuse it, and a few lines of error text still have none.
    constexpr int linesLooked = 32;
    int looked = 0;
    bool any = false;
    qsizetype pos = head.startsWith("\xEF\xBB\xBF") ? 3 : 0;
    while (pos < head.size() && looked < linesLooked) {
        qsizetype end = head.indexOf('\n', pos);
        if (end < 0)
            end = head.size();
        const QByteArray line = head.mid(pos, end - pos).trimmed();
        pos = end + 1;
        if (line.isEmpty() || line.startsWith('!') || line.startsWith('#') || line.startsWith('['))
            continue;
        any = true;
        ++looked;
        if (ruleLike(line))
            return {};
    }
    return any ? QStringLiteral("The answer does not look like a filter list.") : QStringLiteral("The answer has no rules in it.");
}

ListUpdater::ListUpdater(const QString &directory, const QString &statePath, Preferences *prefs, bool privateSession,
                         QList<Catalog> catalog, QObject *parent)
    : QObject(parent), m_directory(directory), m_statePath(statePath), m_prefs(prefs),
      m_privateSession(privateSession), m_catalog(std::move(catalog)) {
    m_deadline.setSingleShot(true);
    connect(&m_deadline, &QTimer::timeout, this, [this] { stopWith(QStringLiteral("The server did not finish in time.")); });
    if (m_prefs)
        connect(m_prefs, &Preferences::changed, this, &ListUpdater::changed);
    loadState();
    for (const Catalog &item : std::as_const(m_catalog)) {
        Entry entry = m_records.value(item.id);
        entry.id = item.id;
        entry.name = item.name;
        entry.url = QUrl(item.url);
        entry.file = fileForNamed(item.id);
        entry.named = true;
        entry.state = entry.saved && entry.updated.isValid() ? State::Updated : State::Never;
        m_entries.append(entry);
    }
    readSources();
}

void ListUpdater::loadState() {
    QFile file(m_statePath);
    if (m_statePath.isEmpty() || !file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(file.read(1024 * 1024)).object().value("lists").toObject();
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        Entry record;
        record.id = it.key();
        record.etag = o.value("etag").toString().toLatin1();
        record.lastModified = o.value("lastModified").toString().toLatin1();
        record.updated = QDateTime::fromString(o.value("updated").toString(), Qt::ISODate);
        record.checked = QDateTime::fromString(o.value("checked").toString(), Qt::ISODate);
        record.saved = o.value("saved").toBool();
        m_records.insert(record.id, record);
    }
}

void ListUpdater::saveState() const {
    if (m_privateSession || m_statePath.isEmpty())
        return;
    QJsonObject lists;
    const auto put = [&lists](const Entry &entry) {
        if (!entry.saved)
            return;
        lists.insert(entry.id, QJsonObject{{"etag", QString::fromLatin1(entry.etag)},
                                           {"lastModified", QString::fromLatin1(entry.lastModified)},
                                           {"updated", entry.updated.toString(Qt::ISODate)},
                                           {"checked", entry.checked.toString(Qt::ISODate)},
                                           {"saved", true}});
    };
    for (const Entry &entry : m_entries)
        put(entry);
    for (const Entry &entry : m_stale)
        put(entry);
    QDir().mkpath(QFileInfo(m_statePath).absolutePath());
    QSaveFile file(m_statePath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    file.write(QJsonDocument(QJsonObject{{"lists", lists}}).toJson(QJsonDocument::Indented));
    file.commit();
}

void ListUpdater::readSources() {
    const QList<Entry> named = [this] {
        QList<Entry> kept;
        for (const Entry &entry : std::as_const(m_entries))
            if (entry.named)
                kept.append(entry);
        return kept;
    }();
    const QList<Entry> before = m_entries;
    m_entries = named;
    m_sourcesNote.clear();

    QFile file(sourcesPath());
    QList<Entry> sources;
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = file.read(maxSourcesFileBytes + 1);
        if (bytes.size() > maxSourcesFileBytes)
            m_sourcesNote = QStringLiteral("sources.txt is larger than 256 KiB; only the start is read.");
        QStringList seen;
        for (QByteArray raw : bytes.left(maxSourcesFileBytes).split('\n')) {
            if (raw.startsWith("\xEF\xBB\xBF"))
                raw = raw.mid(3);
            QString line = QString::fromUtf8(raw).trimmed();
            const qsizetype comment = line.indexOf(QLatin1String(" #"));
            if (comment >= 0)
                line = line.left(comment).trimmed();
            if (line.isEmpty() || line.startsWith('#'))
                continue;
            if (sources.size() >= m_limits.maxSources) {
                m_sourcesNote = QStringLiteral("Only the first %1 addresses in sources.txt are used.").arg(m_limits.maxSources);
                break;
            }
            const QUrl url(line, QUrl::StrictMode);
            Entry entry;
            entry.named = false;
            entry.url = url;
            entry.problem = refusedAddress(url);
            entry.id = url.isValid()
                ? idForSource(url)
                : QStringLiteral("source-") + QString::fromLatin1(QCryptographicHash::hash(line.toUtf8(), QCryptographicHash::Sha1).toHex().left(10));
            if (seen.contains(entry.id))
                continue;
            seen.append(entry.id);
            entry.file = entry.id + QStringLiteral(".txt");
            entry.name = url.isValid() && !url.host().isEmpty() ? url.host() + url.path() : line.left(60);
            const Entry record = m_records.value(entry.id);
            entry.etag = record.etag;
            entry.lastModified = record.lastModified;
            entry.updated = record.updated;
            entry.checked = record.checked;
            entry.saved = record.saved;
            if (!entry.problem.isEmpty()) {
                entry.state = State::Failed;
                entry.failure = entry.problem;
            } else if (entry.saved && entry.updated.isValid()) {
                entry.state = State::Updated;
            }
            // Reading the file again keeps what this run already learned about a line.
            for (const Entry &old : before) {
                if (old.id == entry.id && entry.problem.isEmpty() && old.state != State::Never) {
                    entry.state = old.state;
                    entry.failure = old.failure;
                    break;
                }
            }
            sources.append(entry);
        }
    }
    m_entries += sources;
    linkTwins();

    // Files of lines that left sources.txt: noted now, removed at the next update.
    m_stale.clear();
    static const QRegularExpression sourceId(QStringLiteral("^source-[0-9a-f]{10}$"));
    for (const Entry &record : std::as_const(m_records)) {
        if (!record.saved || !sourceId.match(record.id).hasMatch())
            continue;
        bool current = false;
        for (const Entry &entry : sources)
            current = current || entry.id == record.id;
        if (!current) {
            Entry stale = record;
            stale.file = stale.id + QStringLiteral(".txt");
            m_stale.append(stale);
        }
    }
    changed();
}

void ListUpdater::refresh() {
    for (const Entry &entry : std::as_const(m_entries))
        if (entry.saved)
            m_records.insert(entry.id, entry);
    readSources();
}

ListUpdater::Entry *ListUpdater::find(const QString &id) {
    for (Entry &entry : m_entries)
        if (entry.id == id)
            return &entry;
    return nullptr;
}

bool ListUpdater::isChecked(const Entry &entry) const {
    return !entry.named || (m_prefs && m_prefs->filterLists().contains(entry.id));
}

QStringList ListUpdater::linkTwins() {
    QHash<QString, QString> fetchedBy;  // address -> the name of the row that fetches it
    QStringList ids;
    for (Entry &entry : m_entries) {
        entry.sameAs.clear();
        if (!isChecked(entry))
            continue;
        if (entry.problem.isEmpty()) {
            // The same address under two names is fetched once; the other row says where.
            const QString url = entry.url.toString();
            if (const auto by = fetchedBy.constFind(url); by != fetchedBy.cend()) {
                entry.sameAs = *by;
                continue;
            }
            fetchedBy.insert(url, entry.name);
        }
        ids.append(entry.id);
    }
    return ids;
}

QString ListUpdater::statusText(const Entry &entry) const {
    if (!entry.sameAs.isEmpty())
        return QStringLiteral("Same address as ") + entry.sameAs + QStringLiteral(", downloaded there");
    switch (entry.state) {
    case State::Never:
        return entry.named && !isChecked(entry) ? QStringLiteral("Not downloaded") : QStringLiteral("Not downloaded yet");
    case State::Fetching:
        return QStringLiteral("Downloading");
    case State::Updated:
        return QStringLiteral("Updated ") + whenText(entry.updated);
    case State::Unchanged:
        return QStringLiteral("Up to date, checked ") + whenText(entry.checked);
    case State::Failed: {
        const bool kept = entry.saved && QFileInfo::exists(m_directory + "/" + entry.file);
        return QStringLiteral("Failed: ") + entry.failure
            + (kept ? QStringLiteral(" The list from ") + whenText(entry.updated) + QStringLiteral(" is kept.")
                    : QStringLiteral(" Nothing was saved."));
    }
    }
    return {};
}

QStringList ListUpdater::namedIds() const {
    QStringList ids;
    for (const Catalog &item : m_catalog)
        ids.append(item.id);
    return ids;
}

QVariantList ListUpdater::lists() const {
    QVariantList out;
    for (const Entry &entry : m_entries)
        out.append(QVariantMap{{"id", entry.id},
                               {"name", entry.name},
                               {"named", entry.named},
                               {"checked", isChecked(entry)},
                               {"state", entry.sameAs.isEmpty() ? stateName(entry.state) : QStringLiteral("never")},
                               {"status", statusText(entry)}});
    return out;
}

void ListUpdater::changed() {
    emit listsChanged();
}

void ListUpdater::setBusy(bool on) {
    if (m_busy == on)
        return;
    m_busy = on;
    emit busyChanged();
}

QNetworkAccessManager *ListUpdater::network() {
    if (!m_nam) {
        m_nam = new QNetworkAccessManager(this);
        m_nam->setCookieJar(new NoCookieJar(m_nam));
    }
    return m_nam;
}

void ListUpdater::removeFile(Entry &entry) {
    if (entry.saved)
        QFile::remove(m_directory + "/" + entry.file);
    entry.saved = false;
    entry.etag.clear();
    entry.lastModified.clear();
    entry.updated = QDateTime();
    entry.checked = QDateTime();
    entry.failure.clear();
    entry.state = State::Never;
}

void ListUpdater::setChecked(const QString &id, bool on) {
    if (m_privateSession || !m_prefs)
        return;
    Entry *entry = find(id);
    if (!entry || !entry->named)
        return;
    QStringList ids = m_prefs->filterLists();
    if (on == ids.contains(id))
        return;
    if (on) {
        ids.append(id);
        m_prefs->setFilterLists(ids);
        linkTwins();
        // A row that just became a twin of this list no longer downloads the address itself.
        for (Entry &other : m_entries) {
            if (other.sameAs.isEmpty())
                continue;
            bool stopped = m_queue.removeAll(other.id) > 0;
            if (m_current == other.id) {
                dropReply();
                m_current.clear();
                m_body.clear();
                stopped = true;
            }
            if (stopped && other.state == State::Fetching)
                other.state = (other.saved && other.updated.isValid()) ? State::Updated : State::Never;
        }
        if (entry->sameAs.isEmpty()) {
            enqueue(id);
        } else {
            changed();
            startNext();
        }
        return;
    }
    QStringList leaning;  // rows that relied on this one's download
    for (const Entry &other : std::as_const(m_entries))
        if (other.id != id && !other.sameAs.isEmpty() && other.url == entry->url)
            leaning.append(other.id);
    ids.removeAll(id);
    m_prefs->setFilterLists(ids);
    linkTwins();
    m_queue.removeAll(id);
    if (m_current == id) {
        dropReply();
        m_current.clear();
    }
    removeFile(*entry);
    saveState();
    changed();
    startNext();
    // The first row left at the address now fetches it itself.
    for (const QString &other : std::as_const(leaning))
        if (const Entry *twin = find(other); twin && twin->sameAs.isEmpty())
            enqueue(other);
}

void ListUpdater::updateNow() {
    if (m_privateSession)
        return;
    refresh();
    for (Entry &stale : m_stale) {
        removeFile(stale);
        m_records.remove(stale.id);
    }
    if (!m_stale.isEmpty()) {
        m_stale.clear();
        saveState();
    }
    const QStringList ids = linkTwins();
    changed();
    for (const QString &id : std::as_const(ids))
        enqueue(id);
}

void ListUpdater::enqueue(const QString &id) {
    if (m_privateSession)
        return;
    if (id != m_current && !m_queue.contains(id))
        m_queue.append(id);
    if (Entry *entry = find(id); entry && id != m_current && entry->state != State::Fetching) {
        // Shown at once, so the row never looks idle while it waits for its turn.
        if (entry->problem.isEmpty())
            entry->state = State::Fetching;
    }
    changed();
    setBusy(true);
    startNext();
}

void ListUpdater::startNext() {
    while (m_current.isEmpty() && !m_queue.isEmpty()) {
        const QString id = m_queue.takeFirst();
        Entry *entry = find(id);
        if (!entry)
            continue;
        if (!entry->problem.isEmpty()) {
            entry->state = State::Failed;
            entry->failure = entry->problem;
            changed();
            continue;
        }
        m_current = id;
        entry->state = State::Fetching;
        m_body.clear();
        m_redirects = 0;
        m_target = entry->url;
        changed();
        m_deadline.start(m_limits.totalMs);
        send(entry->url);
    }
    if (m_current.isEmpty() && m_queue.isEmpty())
        setBusy(false);
}

bool ListUpdater::exceedsCap(qint64 bytes) const {
    return bytes > m_limits.maxBytes;
}

void ListUpdater::send(const QUrl &url) {
    const Entry *entry = find(m_current);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setTransferTimeout(m_limits.idleMs);
    // A fixed, generic set: no Referer, no language from this machine's locale, no cookie.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("filter-list-updater"));
    request.setRawHeader("Accept", "text/plain, */*;q=0.1");
    request.setRawHeader("Accept-Language", "en");
    // A validator is only worth sending when the file it describes is still there; a 304 for
    // a deleted file would leave nothing.
    m_conditional = false;
    if (entry && entry->saved && QFileInfo::exists(m_directory + "/" + entry->file)) {
        if (!entry->etag.isEmpty()) {
            request.setRawHeader("If-None-Match", entry->etag);
            m_conditional = true;
        }
        if (!entry->lastModified.isEmpty()) {
            request.setRawHeader("If-Modified-Since", entry->lastModified);
            m_conditional = true;
        }
    }
    QSslConfiguration tls = m_hasTls ? m_tls : QSslConfiguration::defaultConfiguration();
    tls.setProtocol(QSsl::TlsV1_2OrLater);
    request.setSslConfiguration(tls);

    m_body.clear();
    m_reply = network()->get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, &ListUpdater::onReadyRead);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, &ListUpdater::onMetaData);
    connect(m_reply, &QNetworkReply::finished, this, &ListUpdater::onFinished);
}

void ListUpdater::dropReply() {
    m_deadline.stop();
    if (!m_reply)
        return;
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void ListUpdater::stopWith(const QString &why) {
    dropReply();
    fail(why);
}

void ListUpdater::onMetaData() {
    if (!m_reply)
        return;
    const QVariant length = m_reply->header(QNetworkRequest::ContentLengthHeader);
    if (length.isValid() && exceedsCap(length.toLongLong()))
        stopWith(QStringLiteral("The list is larger than 64 MiB, so it was not saved."));
}

void ListUpdater::onReadyRead() {
    if (!m_reply)
        return;
    const QByteArray chunk = m_reply->readAll();
    if (exceedsCap(m_body.size() + chunk.size())) {
        stopWith(QStringLiteral("The list is larger than 64 MiB, so it was not saved."));
        return;
    }
    m_body += chunk;
}

void ListUpdater::fail(const QString &why) {
    if (Entry *entry = find(m_current)) {
        entry->state = State::Failed;
        entry->failure = why;
    }
    m_current.clear();
    m_body.clear();
    changed();
    startNext();
}

void ListUpdater::onFinished() {
    QNetworkReply *reply = m_reply;
    if (!reply || sender() != reply)
        return;
    m_reply = nullptr;
    reply->deleteLater();
    m_deadline.stop();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    m_body += reply->readAll();
    if (exceedsCap(m_body.size())) {
        fail(QStringLiteral("The list is larger than 64 MiB, so it was not saved."));
        return;
    }

    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
        const QByteArray location = reply->rawHeader("Location").trimmed();
        if (location.isEmpty()) {
            fail(QStringLiteral("The server redirected without saying where."));
            return;
        }
        const QUrl target = m_target.resolved(QUrl::fromEncoded(location, QUrl::TolerantMode));
        if (++m_redirects > m_limits.maxRedirects) {
            fail(QStringLiteral("The server redirected too many times."));
            return;
        }
        if (target.scheme() == QLatin1String("http")) {
            fail(QStringLiteral("The server redirected to an address that is not encrypted (http), so nothing was fetched from it."));
            return;
        }
        if (const QString refused = refusedAddress(target); !refused.isEmpty()) {
            fail(QStringLiteral("The server redirected to an address that is not used. ") + refused);
            return;
        }
        m_target = target;
        m_deadline.start(m_limits.totalMs);
        send(target);
        return;
    }

    if (status == 304) {
        Entry *entry = find(m_current);
        if (!entry || !m_conditional) {
            fail(QStringLiteral("The server said the list is unchanged, but this fetch did not ask."));
            return;
        }
        entry->state = State::Unchanged;
        entry->checked = QDateTime::currentDateTimeUtc();
        m_current.clear();
        m_body.clear();
        saveState();
        changed();
        startNext();
        return;
    }
    if (status >= 400) {
        fail(QStringLiteral("The server answered with error %1.").arg(status));
        return;
    }
    switch (reply->error()) {
    case QNetworkReply::NoError:
        break;
    case QNetworkReply::RemoteHostClosedError:
        fail(QStringLiteral("The connection closed before the whole list arrived."));
        return;
    case QNetworkReply::TimeoutError:
        fail(QStringLiteral("The server did not finish in time."));
        return;
    case QNetworkReply::HostNotFoundError:
        fail(QStringLiteral("The server's name could not be found."));
        return;
    case QNetworkReply::ConnectionRefusedError:
        fail(QStringLiteral("The server refused the connection."));
        return;
    case QNetworkReply::SslHandshakeFailedError:
        fail(QStringLiteral("The server's certificate could not be verified."));
        return;
    default:
        fail(reply->errorString());
        return;
    }
    if (status != 200) {
        fail(QStringLiteral("The server answered with status %1, not a list.").arg(status));
        return;
    }
    const QVariant length = reply->header(QNetworkRequest::ContentLengthHeader);
    if (length.isValid() && reply->rawHeader("Content-Encoding").isEmpty() && length.toLongLong() != m_body.size()) {
        fail(QStringLiteral("The connection closed before the whole list arrived."));
        return;
    }
    if (const QString why = notAFilterList(m_body); !why.isEmpty()) {
        fail(why);
        return;
    }
    saveBody(*reply);
}

void ListUpdater::saveBody(const QNetworkReply &reply) {
    Entry *entry = find(m_current);
    if (!entry) {
        m_current.clear();
        startNext();
        return;
    }
    const QString path = m_directory + "/" + entry->file;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QFile existing(path);
    const bool same = entry->saved && existing.open(QIODevice::ReadOnly) && existing.size() == m_body.size()
        && existing.readAll() == m_body;
    existing.close();
    if (!same) {
        QDir().mkpath(m_directory);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            fail(QStringLiteral("The list could not be saved: ") + file.errorString() + QLatin1Char('.'));
            return;
        }
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        if (file.write(m_body) != m_body.size() || !file.commit()) {
            file.cancelWriting();
            fail(QStringLiteral("The list could not be saved: ") + file.errorString() + QLatin1Char('.'));
            return;
        }
        entry->updated = now;
    } else if (!entry->updated.isValid()) {
        entry->updated = now;
    }
    entry->saved = true;
    entry->checked = now;
    entry->etag = reply.rawHeader("ETag");
    entry->lastModified = reply.rawHeader("Last-Modified");
    entry->state = same ? State::Unchanged : State::Updated;
    entry->failure.clear();
    m_current.clear();
    m_body.clear();
    saveState();
    changed();
    startNext();
}
