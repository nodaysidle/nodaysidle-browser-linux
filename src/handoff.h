#pragma once

// The command line and the single-instance handoff, without Qt: the launcher links only this,
// so a second launch hands its addresses to the running window without loading QtWebEngine
// (about 100 ms of library loading before main). The app's Launch:: functions wrap it.

#include <string>
#include <vector>

namespace Handoff {

inline constexpr char version[] = "0.10.0";

// The --help text.
extern const char usage[];

// What the command line asks for (argv without the program name).
struct Options {
    bool privateWindow = false;
    bool newWindow = false;
    bool webApp = false;
    bool help = false;
    bool version = false;
    // URLs, files or search text, in order.
    std::vector<std::string> addresses;
    // Options this program does not know (launchers pass Chromium's through); ignored.
    std::vector<std::string> unknownFlags;
};
Options parse(const std::vector<std::string> &arguments);

// The line one address travels as: line breaks removed, and a ./, ../ or ~/ path that exists
// made absolute against the caller's cwd or home, since the window resolves no relative path
// it is handed. Everything else goes as written: the window reads it as it reads typed text.
std::string lineFor(const std::string &address, const std::string &cwd, const std::string &home);

// The bytes sent to the window: the new-window line first when the window speaks protocol 2,
// then one line per address. No addresses is a lone line break, which opens a new window.
std::string payload(const std::vector<std::string> &lines, bool newWindow, bool protocol2, bool webApp = false);

// The greeting a protocol-2 window writes first.
inline constexpr char greeting[] = "nodaysidle 2";

// The socket in runtimeDir (XDG_RUNTIME_DIR), or empty when the launcher must not trust it:
// unset, relative, not a folder owned by this user with mode 0700, or a path longer than
// sun_path allows. The app then decides, as it always has.
std::string socketPath(const char *runtimeDir);

enum class Result {
    Sent,         // the window has the addresses
    Unavailable,  // nothing listening, someone else's socket, or nothing could be written
};
// Connects (200 ms), checks that the listener runs as this user, reads the greeting (150 ms)
// and writes the payload of lines.
Result send(const std::string &socketPath, const std::vector<std::string> &lines, bool newWindow, bool webApp = false);

}  // namespace Handoff
