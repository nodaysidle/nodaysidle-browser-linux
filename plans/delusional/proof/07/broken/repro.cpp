// Plan 07 reproducers: rules that break. Each probe prints PASS or FAIL with what it saw and
// exits 1 on FAIL. Builds with the check suite's own project file (no new module or library):
//
//   d=$(mktemp -d) && qmake6 -o "$d/Makefile" tests/checks.pro -after "SOURCES -= checks.cpp" "SOURCES += $PWD/plans/delusional/proof/07/broken/repro.cpp" && make -C "$d" -j8 && QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$d/nds-checks" all
//
// Probes: history-load-cap, session-tab-drift, session-window-drift, settings-4mib, all.

#include "backend.h"
#include "prefs.h"
#include "session.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>

namespace {

int failures = 0;

void report(bool ok, const char *probe, const QString &what) {
    std::printf("%s %s: %s\n", ok ? "PASS" : "FAIL", probe, qPrintable(what));
    if (!ok)
        ++failures;
}

void writeBytes(const QString &path, const QByteArray &bytes) {
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(bytes);
}

// Rule: history holds at most 5,000 entries (backend.cpp maxHistoryEntries). The cap is applied
// when a visit is recorded, history is imported or a clear is undone, not when history.json is
// loaded. Smallest input: a history.json of 5,001 entries.
void historyLoadCap(const QString &dataDir) {
    QJsonArray entries;
    for (int i = 0; i < 5001; ++i)
        entries.append(QJsonObject{{"url", QString("https://h%1.example/").arg(i)}, {"title", "t"}, {"time", 1700000000 + i}});
    writeBytes(dataDir + "/history.json", QJsonDocument(entries).toJson(QJsonDocument::Compact));
    Backend b;
    const qsizetype held = b.searchHistory("", 100000).size();
    report(held <= 5000, "history-load-cap", QString("a 5,001-entry history.json loads %1 entries (cap 5,000)").arg(held));
    QFile::remove(dataDir + "/history.json");
}

// Rule: a restored window selects the tab that was selected when it was saved (F15 C07). Decode
// drops a damaged tab entry first and applies the saved index to the shortened list, so the
// selection moves to the next tab. Smallest input below: index 1 named a.example; b.example is
// selected.
void sessionTabDrift() {
    const QByteArray file = R"({"version":2,"windows":[{"urls":[0,"https://a.example/","https://b.example/"],"index":1}]})";
    const Session::State s = Session::decode(file, "qrc:/home.html");
    const QString selected = s.windows.isEmpty() ? QString() : s.windows[0].urls.value(s.windows[0].index);
    report(selected == "https://a.example/", "session-tab-drift",
           QString("%1 restores selected tab %2 (saved: https://a.example/)").arg(QString::fromUtf8(file), selected));
}

// Rule: the window that was active is active again (F15 C07). A damaged window entry before it
// shifts "active" onto the next window. Smallest input below: active 1 named a.example's window.
void sessionWindowDrift() {
    const QByteArray file = R"({"version":2,"windows":[0,{"urls":["https://a.example/"]},{"urls":["https://b.example/"]}],"active":1})";
    const Session::State s = Session::decode(file, "qrc:/home.html");
    const QString active = s.windows.value(s.active).urls.value(0);
    report(active == "https://a.example/", "session-window-drift",
           QString("%1 restores active window %2 (saved: https://a.example/)").arg(QString::fromUtf8(file), active));
}

// Rule: a settings file that is a valid JSON object is read, never set aside as damaged
// (prefs.cpp: only a parse error or a non-object is set aside). Preferences::load reads only the
// first 4 MiB, so a valid file one byte over that is cut, fails to parse, is set aside and every
// setting falls back to its default. Smallest input: {"httpsOnly":false,"x":"<padding>"} of
// 4 MiB + 1 byte.
void settings4MiB(const QString &dataDir) {
    const QString path = dataDir + "/settings-probe.json";
    const QByteArray head = R"({"httpsOnly":false,"x":")", tail = "\"}";
    const qsizetype size = 4 * 1024 * 1024 + 1;
    writeBytes(path, head + QByteArray(size - head.size() - tail.size(), 'a') + tail);
    Preferences p(path);
    report(p.setAside().isEmpty() && !p.httpsOnly(), "settings-4mib",
           QString("a valid %1-byte settings file: set aside as \"%2\", httpsOnly reads %3 (stored false)")
               .arg(size).arg(QFileInfo(p.setAside()).fileName()).arg(p.httpsOnly() ? "true" : "false"));
    QFile::remove(path);
    if (!p.setAside().isEmpty())
        QFile::remove(p.setAside());
}

}  // namespace

int main(int argc, char **argv) {
    QTemporaryDir scratch;
    if (!scratch.isValid())
        return 2;
    qputenv("XDG_DATA_HOME", (scratch.path() + "/data").toUtf8());
    qputenv("XDG_CONFIG_HOME", (scratch.path() + "/config").toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", ("unix:path=" + scratch.path() + "/no-session-bus").toUtf8());
    qputenv("DEEPSEEK_API_KEY", "");
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    app.setApplicationName("nodaysidle-browser");
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!dataDir.startsWith(scratch.path()) || !QDir().mkpath(dataDir))
        return 2;

    const QString which = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("all");
    const bool all = which == "all";
    if (all || which == "history-load-cap")
        historyLoadCap(dataDir);
    if (all || which == "session-tab-drift")
        sessionTabDrift();
    if (all || which == "session-window-drift")
        sessionWindowDrift();
    if (all || which == "settings-4mib")
        settings4MiB(dataDir);
    return failures ? 1 : 0;
}
