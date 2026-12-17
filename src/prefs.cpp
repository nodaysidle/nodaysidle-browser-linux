#include "prefs.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace {

QString defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/settings.json";
}

}  // namespace

Preferences::Preferences(const QString &path, QObject *parent, bool privateSession)
    : QObject(parent), m_path(path.isEmpty() ? defaultPath() : path), m_privateSession(privateSession) {
    m_save.setSingleShot(true);
    m_save.setInterval(400);
    connect(&m_save, &QTimer::timeout, this, &Preferences::flush);
    load();
}

Preferences::~Preferences() {
    flush();
}

void Preferences::load() {
    QFile file(m_path);
    if (!file.exists())
        return;
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("nodaysidle: %s exists but could not be opened (%s); settings will not be saved",
                 qPrintable(m_path), qPrintable(file.errorString()));
        m_readOnly = true;
        return;
    }
    // A valid file is read whole, so it is never cut and taken for damaged. One past any real
    // settings size is left alone: defaults are used and it is never saved over or set aside.
    constexpr qint64 maxSettingsBytes = 64 * 1024 * 1024;
    if (file.size() > maxSettingsBytes) {
        qWarning("nodaysidle: %s is over 64 MiB; defaults used and it will not be saved over", qPrintable(m_path));
        file.close();
        m_readOnly = true;
        return;
    }
    const QByteArray bytes = file.read(maxSettingsBytes + 1);
    const bool readFailed = file.error() != QFileDevice::NoError;
    file.close();
    if (readFailed) {
        m_readOnly = true;
        return;
    }
    if (bytes.size() > maxSettingsBytes) {
        qWarning("nodaysidle: %s is over 64 MiB; defaults used and it will not be saved over", qPrintable(m_path));
        m_readOnly = true;
        return;
    }
    if (bytes.trimmed().isEmpty())
        return;
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        if (m_privateSession)
            return;
        const QString kept = m_path + ".corrupt-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
        if (QFile::rename(m_path, kept)) {
            qWarning("nodaysidle: %s is damaged; kept as %s, defaults used", qPrintable(m_path), qPrintable(kept));
            m_setAside = QFileInfo(kept).fileName();
        } else {
            m_readOnly = true;
        }
        return;
    }
    m_root = doc.object();
    // Stored as [[host, zoom], ...] oldest first, so the eviction order survives a restart.
    for (const QJsonValue &entry : m_root.value("zoom").toArray()) {
        const QJsonArray pair = entry.toArray();
        const QString host = pair.at(0).toString();
        const double factor = cleanZoom(pair.at(1).toDouble(1.0));
        // Only keys this build would have written: a host as QUrl gives it back (an IPv6
        // address too, which has no brackets here).
        QUrl check;
        check.setScheme("https");
        check.setHost(host);
        if (host.isEmpty() || host != zoomKey(check.toString()) || factor == 1.0)
            continue;
        if (!m_zoom.contains(host))
            m_zoomOrder.append(host);
        m_zoom.insert(host, factor);
    }
    while (m_zoomOrder.size() > maxZoomHosts)
        m_zoom.remove(m_zoomOrder.takeFirst());
}

QString Preferences::zoomKey(const QString &url) {
    const QUrl parsed(url);
    if (parsed.scheme() != "http" && parsed.scheme() != "https")
        return {};
    QString host = parsed.host().toLower();
    while (host.endsWith('.'))
        host.chop(1);
    return host;
}

double Preferences::cleanZoom(double factor) {
    if (!std::isfinite(factor))
        return 1.0;
    return std::round(std::clamp(factor, minZoom, maxZoom) * 100.0) / 100.0;
}

bool Preferences::flag(const char *key, bool fallback) const {
    const QJsonValue value = m_root.value(QLatin1String(key));
    return value.isBool() ? value.toBool() : fallback;
}

void Preferences::setFlag(const char *key, bool on) {
    const QJsonValue value = m_root.value(QLatin1String(key));
    if (value.isBool() && value.toBool() == on)
        return;
    m_root.insert(QLatin1String(key), on);
    markChanged();
    emit changed();
}

namespace {

struct Engine {
    const char *id;
    const char *name;
    const char *address;
};

// Engines that need no account; Kagi does, and says so on its own page.
constexpr Engine engines[] = {
    {"duckduckgo", "DuckDuckGo", "https://duckduckgo.com/?q=%s"},
    {"brave", "Brave Search", "https://search.brave.com/search?q=%s"},
    {"startpage", "Startpage", "https://www.startpage.com/do/search?query=%s"},
    {"kagi", "Kagi", "https://kagi.com/search?q=%s"},
    {"google", "Google", "https://www.google.com/search?q=%s"},
};

const Engine *engineById(const QString &id) {
    for (const Engine &engine : engines)
        if (id == QLatin1String(engine.id))
            return &engine;
    return nullptr;
}

}  // namespace

QString Preferences::defaultSearchTemplate() {
    return QString::fromLatin1(engines[0].address);
}

bool Preferences::validSearchTemplate(const QString &searchTemplate) {
    if (searchTemplate.size() > 2048 || searchTemplate.count(QLatin1String("%s")) != 1)
        return false;
    if (!searchTemplate.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))
        return false;
    const QUrl url(QString(searchTemplate).replace(QLatin1String("%s"), QLatin1String("query")), QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty() || !url.userInfo().isEmpty())
        return false;
    // The query goes in the path or the query string: never in the host, the user info (an
    // empty "@" too) or a fragment that comes before any path or query.
    const qsizetype hostStart = QStringLiteral("https://").size();
    const qsizetype at = searchTemplate.indexOf(QLatin1String("%s"));
    const qsizetype pathStart = searchTemplate.indexOf('/', hostStart);
    const qsizetype queryStart = searchTemplate.indexOf('?', hostStart);
    const qsizetype afterHost = pathStart < 0 ? queryStart : (queryStart < 0 ? pathStart : std::min(pathStart, queryStart));
    if (afterHost < 0)
        return false;
    const qsizetype fragment = searchTemplate.indexOf('#', hostStart);
    const qsizetype atSign = searchTemplate.indexOf('@', hostStart);
    if ((fragment >= 0 && fragment < afterHost) || (atSign >= 0 && atSign < afterHost))
        return false;
    return at > afterHost;
}

QString Preferences::searchUrl(const QString &searchTemplate, const QString &query) {
    const QString address = validSearchTemplate(searchTemplate) ? searchTemplate : defaultSearchTemplate();
    return QString(address).replace(QLatin1String("%s"), QString::fromLatin1(QUrl::toPercentEncoding(query)));
}

QString Preferences::searchEngine() const {
    const QString id = m_root.value(QLatin1String("searchEngine")).toString();
    if (engineById(id))
        return id;
    if (id == QLatin1String("custom") && validSearchTemplate(customSearch()))
        return id;
    return QString::fromLatin1(engines[0].id);
}

void Preferences::setSearchEngine(const QString &id) {
    if (!engineById(id) && !(id == QLatin1String("custom") && validSearchTemplate(customSearch())))
        return;
    if (m_root.value(QLatin1String("searchEngine")).toString() == id)
        return;
    m_root.insert(QLatin1String("searchEngine"), id);
    markChanged();
    emit changed();
}

QString Preferences::customSearch() const {
    return m_root.value(QLatin1String("customSearch")).toString();
}

bool Preferences::setCustomSearch(const QString &searchTemplate) {
    const QString trimmed = searchTemplate.trimmed();
    if (!validSearchTemplate(trimmed))
        return false;
    if (customSearch() != trimmed || m_root.value(QLatin1String("searchEngine")).toString() != QLatin1String("custom")) {
        m_root.insert(QLatin1String("customSearch"), trimmed);
        m_root.insert(QLatin1String("searchEngine"), QStringLiteral("custom"));
        markChanged();
        emit changed();
    }
    return true;
}

QString Preferences::searchTemplate() const {
    const QString id = searchEngine();
    if (id == QLatin1String("custom"))
        return customSearch();
    return QString::fromLatin1(engineById(id)->address);
}

QVariantList Preferences::searchEngines() const {
    QVariantList list;
    for (const Engine &engine : engines)
        list.append(QVariantMap{{"id", QString::fromLatin1(engine.id)},
                                {"name", QString::fromLatin1(engine.name)},
                                {"address", QString::fromLatin1(engine.address)}});
    return list;
}

QStringList Preferences::cleanFilterLists(const QStringList &ids) {
    static const QRegularExpression valid(QStringLiteral("^[a-z0-9][a-z0-9-]{0,31}$"));
    QStringList clean;
    for (const QString &id : ids)
        if (clean.size() < 32 && valid.match(id).hasMatch() && !clean.contains(id))
            clean.append(id);
    return clean;
}

QStringList Preferences::filterLists() const {
    QStringList ids;
    for (const QJsonValue &value : m_root.value(QLatin1String("filterLists")).toArray())
        if (value.isString())
            ids.append(value.toString());
    return cleanFilterLists(ids);
}

void Preferences::setFilterLists(const QStringList &ids) {
    const QStringList clean = cleanFilterLists(ids);
    if (clean == filterLists())
        return;
    m_root.insert(QLatin1String("filterLists"), QJsonArray::fromStringList(clean));
    markChanged();
    emit changed();
}

double Preferences::zoomFor(const QString &url) const {
    const QString host = zoomKey(url);
    return host.isEmpty() ? 1.0 : m_zoom.value(host, 1.0);
}

double Preferences::setZoomFor(const QString &url, double factor) {
    const double kept = cleanZoom(factor);
    const QString host = zoomKey(url);
    if (host.isEmpty())
        return kept;
    const bool had = m_zoom.contains(host);
    if (had && m_zoom.value(host) == kept)
        return kept;
    if (!had && kept == 1.0)
        return kept;
    m_zoomOrder.removeOne(host);
    if (kept == 1.0) {
        m_zoom.remove(host);
    } else {
        m_zoom.insert(host, kept);
        m_zoomOrder.append(host);
        while (m_zoomOrder.size() > maxZoomHosts)
            m_zoom.remove(m_zoomOrder.takeFirst());
    }
    markChanged();
    emit zoomChanged(host, kept);
    return kept;
}

void Preferences::markChanged() {
    m_dirty = true;
    m_save.start();
}

void Preferences::flush() {
    m_save.stop();
    // A private session never writes the file; readOnly() is kept for a file that could not be read,
    // which the start-up notice reports.
    if (!m_dirty || m_readOnly || m_privateSession)
        return;
    QJsonArray zoom;
    for (const QString &host : std::as_const(m_zoomOrder))
        zoom.append(QJsonArray{host, m_zoom.value(host)});
    QJsonObject root = m_root;
    root["zoom"] = zoom;
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    const QString dir = QFileInfo(m_path).absolutePath();
    if (!QDir().mkpath(dir))
        return;
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning("nodaysidle: could not write %s (%s)", qPrintable(m_path), qPrintable(file.errorString()));
        return;
    }
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return;
    }
    if (file.commit()) {
        QFile::setPermissions(m_path, QFile::ReadOwner | QFile::WriteOwner);
        m_root = root;
        m_dirty = false;
    }
}
