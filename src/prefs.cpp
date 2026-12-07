#include "prefs.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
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

Preferences::Preferences(const QString &path, QObject *parent)
    : QObject(parent), m_path(path.isEmpty() ? defaultPath() : path) {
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
    const QByteArray bytes = file.read(4 * 1024 * 1024);
    const bool readFailed = file.error() != QFileDevice::NoError;
    file.close();
    if (readFailed) {
        m_readOnly = true;
        return;
    }
    if (bytes.trimmed().isEmpty())
        return;
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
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
    if (!m_dirty || m_readOnly)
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
