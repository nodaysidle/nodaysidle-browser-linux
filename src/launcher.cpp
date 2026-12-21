// The nodaysidle-browser command. It answers --help and --version and hands addresses to the
// running window without loading Qt; anything else runs the app (nodaysidle-browser-app) in
// this same process, so callers that track the PID still track the browser.

#include "handoff.h"

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {

// Next to this program (a build folder), or ../lib/nodaysidle-browser/ (an install).
std::string appPath() {
    char self[PATH_MAX];
    const ssize_t n = ::readlink("/proc/self/exe", self, sizeof self - 1);
    if (n <= 0)
        return {};
    self[n] = '\0';
    std::string dir(self);
    dir.erase(dir.rfind('/'));
    for (const std::string &candidate : {dir + "/nodaysidle-browser-app",
                                         dir + "/../lib/nodaysidle-browser/nodaysidle-browser-app"}) {
        struct stat st;
        if (::stat(candidate.c_str(), &st) == 0 && S_ISREG(st.st_mode) && ::access(candidate.c_str(), X_OK) == 0)
            return candidate;
    }
    return {};
}

}  // namespace

int main(int argc, char *argv[]) {
    // argc can be 0 when a caller execs with an empty argv; never read past it.
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i)
        args.emplace_back(argv[i]);
    const Handoff::Options options = Handoff::parse(args);
    if (options.help) {
        std::fputs(Handoff::usage, stdout);
        return 0;
    }
    if (options.version) {
        std::printf("nodaysidle-browser %s\n", Handoff::version);
        return 0;
    }

    // Only the plain case is handed over here. A private window never is; an unknown flag
    // may be a Qt option that takes the next word as its value (-platform xcb), which only
    // the app reads right; and without a trusted socket the app decides, with its retries.
    if (!options.privateWindow && options.unknownFlags.empty()) {
        const std::string socket = Handoff::socketPath(std::getenv("XDG_RUNTIME_DIR"));
        if (!socket.empty()) {
            char cwd[PATH_MAX];
            const std::string here = ::getcwd(cwd, sizeof cwd) ? cwd : "";
            const char *home = std::getenv("HOME");
            std::vector<std::string> lines;
            for (const std::string &address : options.addresses)
                lines.push_back(Handoff::lineFor(address, here, home ? home : ""));
            if (Handoff::send(socket, lines, options.newWindow, options.webApp) == Handoff::Result::Sent)
                return 0;
        }
    }

    const std::string app = appPath();
    if (app.empty()) {
        std::fprintf(stderr, "nodaysidle-browser: nodaysidle-browser-app is not next to this program "
                             "or in ../lib/nodaysidle-browser/\n");
        return 127;
    }
    std::vector<char *> appArgv{const_cast<char *>(app.c_str())};
    for (int i = 1; i < argc; ++i)
        appArgv.push_back(argv[i]);
    appArgv.push_back(nullptr);
    ::execv(app.c_str(), appArgv.data());
    std::fprintf(stderr, "nodaysidle-browser: cannot run %s: %s\n", app.c_str(), std::strerror(errno));
    return 127;
}
