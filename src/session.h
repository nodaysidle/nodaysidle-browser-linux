#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

class QObject;

namespace Session {

struct Window {
    QStringList urls;
    int index = 0;
    int width = 0;
    int height = 0;
    int pinned = 0;
};

struct State {
    QList<Window> windows;
    int active = 0;
};

// Encodes version-2 multi-window session JSON, also writing top-level urls/index of the
// active window so a downgrade to v0.6.0 still restores one window.
QByteArray encode(const State &state);

// Decodes version-2 or v0.6.0 session JSON. Damaged window entries are skipped; if no valid
// window remains, returns one window with defaultUrl (when non-empty).
State decode(const QByteArray &json, const QString &defaultUrl = {});

// Writes the state to path atomically, readable by the owner only. False when it could not.
bool save(const QString &path, const State &state);

// Collects open windows' sessionState() maps (MRU order, active = 0) and writes path atomically.
// No-op (returns false without touching disk) in private mode, with an empty path, or with no tabs.
bool saveWindows(const QString &path, const QList<QObject *> &windows, bool privateSession);

}  // namespace Session
