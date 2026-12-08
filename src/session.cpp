#include "session.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace Session {

namespace {

QStringList cleanUrls(const QJsonArray &arr) {
    QStringList urls;
    for (const QJsonValue &v : arr) {
        if (!v.isString())
            continue;
        const QString u = v.toString().trimmed();
        if (!u.isEmpty())
            urls.append(u);
    }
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
            for (const QJsonValue &entry : winsVal.toArray()) {
                if (!entry.isObject())
                    continue;
                const QJsonObject obj = entry.toObject();
                const QStringList urls = cleanUrls(obj.value("urls").toArray());
                if (urls.isEmpty())
                    continue;
                Window w;
                w.urls = urls;
                w.index = clampIndex(obj.value("index").toInt(0), urls.size());
                w.width = std::max(0, obj.value("width").toInt(0));
                w.height = std::max(0, obj.value("height").toInt(0));
                out.windows.append(w);
            }
            if (!out.windows.isEmpty()) {
                out.active = clampIndex(root.value("active").toInt(0), out.windows.size());
                return out;
            }
        }
        // Fallback: v0.6.0 top-level urls/index.
        const QStringList v1Urls = cleanUrls(root.value("urls").toArray());
        if (!v1Urls.isEmpty()) {
            Window w;
            w.urls = v1Urls;
            w.index = clampIndex(root.value("index").toInt(0), v1Urls.size());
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

}  // namespace Session
