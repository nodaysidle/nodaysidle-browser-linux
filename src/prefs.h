#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

// The browser's own choices, in settings.json next to history and bookmarks: 0600, written
// atomically a moment after a change and again at quit. Later settings add a typed property
// here; everything lives in one JSON object so an older build keeps keys it does not know.
class Preferences : public QObject {
    Q_OBJECT
    // Upgrade http pages to https (on unless turned off).
    Q_PROPERTY(bool httpsOnly READ httpsOnly WRITE setHttpsOnly NOTIFY changed)
    // Media waits for a click or key press on the page, muted video included (off: Chromium's
    // own policy, which already stops most sound).
    Q_PROPERTY(bool blockAutoplay READ blockAutoplay WRITE setBlockAutoplay NOTIFY changed)
    // WebRTC offers no local network address, only the public one (on unless turned off).
    Q_PROPERTY(bool webrtcPublicOnly READ webrtcPublicOnly WRITE setWebrtcPublicOnly NOTIFY changed)
    // Strip known tracking query parameters on navigation (on unless turned off).
    Q_PROPERTY(bool stripTrackingParams READ stripTrackingParams WRITE setStripTrackingParams NOTIFY changed)
    // Send the Sec-GPC: 1 Global Privacy Control header (on unless turned off).
    Q_PROPERTY(bool sendGpc READ sendGpc WRITE setSendGpc NOTIFY changed)
    // The search engine's id (one of searchEngines, or "custom"), and the address template in
    // use, with %s where the query goes.
    Q_PROPERTY(QString searchEngine READ searchEngine WRITE setSearchEngine NOTIFY changed)
    Q_PROPERTY(QString customSearch READ customSearch NOTIFY changed)
    Q_PROPERTY(QString searchTemplate READ searchTemplate NOTIFY changed)
    Q_PROPERTY(QVariantList searchEngines READ searchEngines CONSTANT)
    // The ids of the named filter lists the person ticked in Settings, kept in the order ticked.
    Q_PROPERTY(QStringList filterLists READ filterLists WRITE setFilterLists NOTIFY changed)
    // The settings file, shown in the panel.
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(bool privateSession READ privateSession CONSTANT)

public:
    // path is the settings file; empty means the default in the app data folder.
    // privateSession: read the file, never write or move it; changes last for this process only.
    explicit Preferences(const QString &path = QString(), QObject *parent = nullptr, bool privateSession = false);
    bool privateSession() const { return m_privateSession; }
    ~Preferences() override;

    QString path() const { return m_path; }
    // The file was there but unreadable: nothing is saved over it this run.
    bool readOnly() const { return m_readOnly; }
    // A damaged file moved aside while loading (its new name), or empty.
    QString setAside() const { return m_setAside; }

    bool httpsOnly() const { return flag("httpsOnly", true); }
    void setHttpsOnly(bool on) { setFlag("httpsOnly", on); }
    bool blockAutoplay() const { return flag("blockAutoplay", false); }
    void setBlockAutoplay(bool on) { setFlag("blockAutoplay", on); }
    bool webrtcPublicOnly() const { return flag("webrtcPublicOnly", true); }
    void setWebrtcPublicOnly(bool on) { setFlag("webrtcPublicOnly", on); }
    bool stripTrackingParams() const { return flag("stripTrackingParams", true); }
    void setStripTrackingParams(bool on) { setFlag("stripTrackingParams", on); }
    bool sendGpc() const { return flag("sendGpc", true); }
    void setSendGpc(bool on) { setFlag("sendGpc", on); }

    // Ids are short lower-case words; anything else in the file is dropped when read, and a
    // longer list than any catalog could be is cut. Order is kept, repeats are not.
    QStringList filterLists() const;
    void setFilterLists(const QStringList &ids);
    static QStringList cleanFilterLists(const QStringList &ids);

    // Search. A stored id that is unknown, or "custom" without a valid template, reads as the
    // default; nothing ever makes the address bar search an empty or broken address.
    QString searchEngine() const;
    void setSearchEngine(const QString &id);
    QString customSearch() const;
    // Stores the template and selects it; false (and nothing stored) when it is not valid.
    Q_INVOKABLE bool setCustomSearch(const QString &searchTemplate);
    QString searchTemplate() const;
    QVariantList searchEngines() const;
    static QString defaultSearchTemplate();
    // https, a host, no user name or password, exactly one %s after the host, at most 2 KiB.
    static bool validSearchTemplate(const QString &searchTemplate);
    // The template with the query percent-encoded in place of %s.
    static QString searchUrl(const QString &searchTemplate, const QString &query);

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
    bool m_privateSession = false;
    QString m_setAside;
    QTimer m_save;
};
