#pragma once

#include <QString>

// Decisions main() makes before the window exists, kept free of side effects so the checks
// can run them.
namespace Launch {

// Where the single-instance socket lives: an absolute path in runtimeDir (XDG_RUNTIME_DIR as
// Qt verified it, empty when unset) or else in dataPath (the profile's 0700 data folder),
// whichever fits in sun_path first. Empty when neither does: the caller then runs without
// handing launches over, and never falls back to a name in /tmp.
QString instanceSocketPath(const QString &runtimeDir, const QString &dataPath);

}  // namespace Launch
