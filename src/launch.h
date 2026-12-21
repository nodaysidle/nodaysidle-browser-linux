#pragma once

#include <QString>
#include <QStringList>

#include "handoff.h"

// Decisions main() makes before the window exists, kept free of side effects so the checks
// can run them.
namespace Launch {

using Handoff::version;

// What the command line asks for.
struct Options {
    bool privateWindow = false;
    bool newWindow = false;
    bool webApp = false;
    bool help = false;
    bool version = false;
    // URLs, files or search text, in order.
    QStringList addresses;
    // Options this program does not know (launchers pass Chromium's through); ignored.
    QStringList unknownFlags;
};

// arguments: argv without the program name. Handoff::parse, in Qt types.
Options parseArguments(const QStringList &arguments);
// The --help text.
QString usage();

// Where the single-instance socket lives: an absolute path in runtimeDir (XDG_RUNTIME_DIR as
// Qt verified it, empty when unset) or else in dataPath (the profile's 0700 data folder),
// whichever fits in sun_path first. Empty when neither does: the caller then runs without
// handing launches over, and never falls back to a name in /tmp.
QString instanceSocketPath(const QString &runtimeDir, const QString &dataPath);

}  // namespace Launch
