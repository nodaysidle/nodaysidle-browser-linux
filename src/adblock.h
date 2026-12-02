#pragma once

#include <QHash>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <atomic>

// Blocks sub-resource requests to well-known ad and tracking hosts.
// Page navigations are never blocked, and a listed company's own site may load from itself.
class AdBlocker : public QWebEngineUrlRequestInterceptor {
    Q_OBJECT
public:
    explicit AdBlocker(QObject *parent = nullptr) : QWebEngineUrlRequestInterceptor(parent) {}

    static QString normalizeHost(const QString &urlOrHost) {
        const QString trimmed = urlOrHost.trimmed();
        if (trimmed.contains("://"))
            return QUrl(trimmed).host().toLower();
        return trimmed.toLower();
    }

    // The blocklist entry that covers this host ("static.hotjar.com" gives "hotjar.com"), or
    // nothing when the host is not listed.
    static QString blockedDomain(const QString &host) {
        static const QSet<QString> domains = {
            "doubleclick.net", "googlesyndication.com", "googleadservices.com", "googletagservices.com",
            "googletagmanager.com", "google-analytics.com", "adservice.google.com", "2mdn.net",
            "adnxs.com", "adsrvr.org", "advertising.com", "criteo.com", "criteo.net", "taboola.com",
            "outbrain.com", "scorecardresearch.com", "quantserve.com", "hotjar.com", "pubmatic.com",
            "rubiconproject.com", "openx.net", "casalemedia.com", "amazon-adsystem.com", "moatads.com",
            "adsafeprotected.com", "serving-sys.com", "smartadserver.com", "yieldmo.com", "teads.tv",
            "media.net", "zedo.com", "bidswitch.net", "contextweb.com", "lijit.com", "sharethrough.com",
            "tapad.com", "bluekai.com", "demdex.net", "krxd.net", "mathtag.com", "rlcdn.com",
            "everesttech.net", "mixpanel.com", "fullstory.com", "mouseflow.com", "crazyegg.com",
            "ads-twitter.com", "ads.linkedin.com", "analytics.tiktok.com", "ads.yahoo.com",
            "adsymptotic.com", "bat.bing.com", "popads.net", "propellerads.com", "exoclick.com",
        };
        for (QString candidate = host; candidate.contains('.'); candidate = candidate.mid(candidate.indexOf('.') + 1))
            if (domains.contains(candidate))
                return candidate;
        return {};
    }

    Q_INVOKABLE bool isHostAllowed(const QString &urlOrHost) const {
        const QString host = normalizeHost(urlOrHost);
        if (host.isEmpty())
            return false;
        QMutexLocker locker(&m_mutex);
        return m_allowedHosts.contains(host);
    }

    Q_INVOKABLE void toggleHostAllowed(const QString &urlOrHost) {
        const QString host = normalizeHost(urlOrHost);
        if (host.isEmpty())
            return;
        {
            QMutexLocker locker(&m_mutex);
            if (m_allowedHosts.contains(host))
                m_allowedHosts.remove(host);
            else
                m_allowedHosts.insert(host);
            m_blockedByHost.remove(host);
        }
        emit changed();
    }

    Q_INVOKABLE int blockedCount(const QString &urlOrHost) const {
        const QString host = normalizeHost(urlOrHost);
        if (host.isEmpty())
            return 0;
        QMutexLocker locker(&m_mutex);
        return m_blockedByHost.value(host, 0);
    }

    Q_INVOKABLE void resetBlockedCount(const QString &urlOrHost) {
        const QString host = normalizeHost(urlOrHost);
        if (host.isEmpty())
            return;
        bool hadCount = false;
        {
            QMutexLocker locker(&m_mutex);
            hadCount = m_blockedByHost.take(host) > 0;
        }
        if (hadCount)
            emit changed();
    }

    void interceptRequest(QWebEngineUrlRequestInfo &info) override {
        if (info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame)
            return;
        const QString host = info.requestUrl().host().toLower();
        const QString listed = blockedDomain(host);
        if (listed.isEmpty())
            return;
        // First party: the page is on the listed domain itself, so insights.hotjar.com can
        // load static.hotjar.com. Comparing the two hosts alone misses that.
        const QString pageHost = info.firstPartyUrl().host().toLower();
        if (pageHost == listed || pageHost.endsWith("." + listed))
            return;
        {
            QMutexLocker locker(&m_mutex);
            if (!pageHost.isEmpty() && m_allowedHosts.contains(pageHost))
                return;
            if (!pageHost.isEmpty())
                m_blockedByHost[pageHost] += 1;
        }
        info.block(true);
        if (!pageHost.isEmpty() && !m_notifyPending.exchange(true, std::memory_order_acq_rel)) {
            QMetaObject::invokeMethod(this, [this]() {
                m_notifyPending.store(false, std::memory_order_release);
                emit changed();
            }, Qt::QueuedConnection);
        }
    }

signals:
    void changed();

private:
    mutable QMutex m_mutex;
    QSet<QString> m_allowedHosts;
    QHash<QString, int> m_blockedByHost;
    std::atomic<bool> m_notifyPending{false};
};
