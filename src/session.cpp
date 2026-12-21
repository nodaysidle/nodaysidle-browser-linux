#include "session.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QObject>
#include <QSaveFile>
#include <QVariant>
#include <QVariantMap>
#include <algorithm>

namespace Session {

namespace {

// The good addresses of a saved tab list. *selected (a position in the saved list) becomes the
// position of the same tab in the result, or of the next good tab when that entry is dropped.
QStringList cleanUrls(const QJsonArray &arr, int *selected = nullptr, int *pinned = nullptr) {
    QStringList urls;
    int keptBefore = 0, keptPinned = 0;
    for (qsizetype i = 0; i < arr.size(); ++i) {
        const QJsonValue v = arr.at(i);
        const QString u = v.isString() ? v.toString().trimmed() : QString();
        if (u.isEmpty())
            continue;
        urls.append(u);
        if (pinned && i < *pinned)
            ++keptPinned;
        if (selected && i < *selected)
            ++keptBefore;
    }
    if (selected)
        *selected = keptBefore;
    if (pinned)
        *pinned = keptPinned;
    return urls;
}

int clampIndex(int idx, qsizetype count) {
    if (count <= 0)
        return 0;
    return std::clamp(idx, 0, int(count) - 1);
}

}  // namespace

QByteArray encode(const State &state) {
    QJsonArray wins;
    for (const Window &w : state.windows) {
        if (w.urls.isEmpty())
            continue;
        QJsonArray urls;
        for (const QString &u : w.urls)
            urls.append(u);
        QJsonObject obj;
        obj["urls"] = urls;
        obj["pinned"] = qBound(0, w.pinned, int(w.urls.size()));
        obj["index"] = clampIndex(w.index, w.urls.size());
        if (w.width > 0)
            obj["width"] = w.width;
        if (w.height > 0)
            obj["height"] = w.height;
        wins.append(obj);
    }
    const int active = wins.isEmpty() ? 0 : clampIndex(state.active, wins.size());
    QJsonObject root;
    root["version"] = 2;
    root["windows"] = wins;
    root["active"] = active;
    if (!wins.isEmpty()) {
        const QJsonObject activeWin = wins.at(active).toObject();
        root["urls"] = activeWin.value("urls").toArray();
        root["index"] = activeWin.value("index").toInt();
    } else {
        root["urls"] = QJsonArray();
        root["index"] = 0;
    }
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

State decode(const QByteArray &json, const QString &defaultUrl) {
    State out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (doc.isObject()) {
        const QJsonObject root = doc.object();
        const QJsonValue winsVal = root.value("windows");
        if (winsVal.isArray()) {
            // "active" and "index" are positions in the saved lists: a damaged entry dropped
            // before them must not move them onto the next window or tab.
            const QJsonArray wins = winsVal.toArray();
            const int savedActive = root.value("active").toInt(0);
            int activeKeptBefore = 0;
            for (qsizetype i = 0; i < wins.size(); ++i) {
                const QJsonValue entry = wins.at(i);
                if (!entry.isObject())
                    continue;
                const QJsonObject obj = entry.toObject();
                int index = obj.value("index").toInt(0);
                int pinned = obj.value("pinned").toInt();
                const QStringList urls = cleanUrls(obj.value("urls").toArray(), &index, &pinned);
                if (urls.isEmpty())
                    continue;
                if (i < savedActive)
                    ++activeKeptBefore;
                Window w;
                w.urls = urls;
                w.pinned = pinned;
                w.index = clampIndex(index, urls.size());
                w.width = std::max(0, obj.value("width").toInt(0));
                w.height = std::max(0, obj.value("height").toInt(0));
                out.windows.append(w);
            }
            if (!out.windows.isEmpty()) {
                out.active = clampIndex(activeKeptBefore, out.windows.size());
                return out;
            }
        }
        // Fallback: v0.6.0 top-level urls/index.
        int v1Index = root.value("index").toInt(0);
        const QStringList v1Urls = cleanUrls(root.value("urls").toArray(), &v1Index);
        if (!v1Urls.isEmpty()) {
            Window w;
            w.urls = v1Urls;
            w.index = clampIndex(v1Index, v1Urls.size());
            out.windows.append(w);
            out.active = 0;
            return out;
        }
    }
    if (!defaultUrl.isEmpty()) {
        Window w;
        w.urls = {defaultUrl};
        w.index = 0;
        out.windows.append(w);
    }
    out.active = 0;
    return out;
}

bool save(const QString &path, const State &state) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const QByteArray payload = encode(state);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool saveWindows(const QString &path, const QList<QObject *> &windows, bool privateSession) {
    if (privateSession || path.isEmpty())
        return false;
    State state;
    // Save in MRU order, recording active=0 (the first window).
    for (QObject *window : windows) {
        if (!window)
            continue;
        QVariant raw;
        if (!QMetaObject::invokeMethod(window, "sessionState", Q_RETURN_ARG(QVariant, raw)))
            continue;
        const QVariantMap map = raw.toMap();
        if (map.isEmpty())
            continue;
        Window sw;
        sw.index = map.value("index").toInt();
        sw.pinned = map.value("pinned").toInt();
        sw.urls = cleanUrls(QJsonArray::fromVariantList(map.value("urls").toList()), &sw.index, &sw.pinned);
        if (sw.urls.isEmpty())
            continue;
        sw.width = map.value("width").toInt();
        sw.height = map.value("height").toInt();
        state.windows.append(sw);
    }
    if (state.windows.isEmpty())
        return false;
    state.active = 0;
    return save(path, state);
}

}  // namespace Session
