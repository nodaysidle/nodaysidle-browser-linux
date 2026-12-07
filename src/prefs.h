#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

// The browser's own choices, in settings.json next to history and bookmarks: 0600, written
// atomically a moment after a change and again at quit. Later settings add a typed property
// here; everything lives in one JSON object so an older build keeps keys it does not know.
class Preferences : public QObject {
    Q_OBJECT
    // Upgrade http pages to https (on unless turned off).
    Q_PROPERTY(bool httpsOnly READ httpsOnly WRITE setHttpsOnly NOTIFY changed)

public:
    // path is the settings file; empty means the default in the app data folder.
    explicit Preferences(const QString &path = QString(), QObject *parent = nullptr);
    ~Preferences() override;

    QString path() const { return m_path; }
    // The file was there but unreadable: nothing is saved over it this run.
    bool readOnly() const { return m_readOnly; }
    // A damaged file moved aside while loading (its new name), or empty.
    QString setAside() const { return m_setAside; }

    bool httpsOnly() const { return flag("httpsOnly", true); }
    void setHttpsOnly(bool on) { setFlag("httpsOnly", on); }

    // The zoom stored for this page's host, or 1.0. Only http and https pages have one.
    Q_INVOKABLE double zoomFor(const QString &url) const;
    // Stores a zoom for the page's host and returns the value kept (clamped, whole percent).
    // 1.0 removes the entry.
    Q_INVOKABLE double setZoomFor(const QString &url, double factor);
    static constexpr int maxZoomHosts = 500;
    static constexpr double minZoom = 0.25;
    static constexpr double maxZoom = 5.0;
    static QString zoomKey(const QString &url);
    // The host a page's zoom is kept under, or empty when it has none.
    Q_INVOKABLE QString zoomHost(const QString &url) const { return zoomKey(url); }
    static double cleanZoom(double factor);

    // Writes now if anything changed.
    void flush();

signals:
    void zoomChanged(const QString &host, double factor);
    void changed();

private:
    bool flag(const char *key, bool fallback) const;
    void setFlag(const char *key, bool on);
    void load();
    void markChanged();

    QString m_path;
    QJsonObject m_root;
    // Host to zoom, and the hosts in the order they were last changed (oldest first).
    QHash<QString, double> m_zoom;
    QStringList m_zoomOrder;
    bool m_dirty = false;
    bool m_readOnly = false;
    QString m_setAside;
    QTimer m_save;
};
