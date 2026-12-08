#include "launch.h"

namespace Launch {

namespace {

// sun_path holds 108 bytes on Linux and 104 on the BSDs, NUL included; stay under both.
constexpr qsizetype socketPathBudget = 104;

bool fits(const QString &path) {
    return path.toUtf8().size() <= socketPathBudget;
}

}  // namespace

QString instanceSocketPath(const QString &runtimeDir, const QString &dataPath) {
    // Only folders this user alone can write to. A relative name would put the socket in
    // /tmp, where another account can create it first: launches would hand it their
    // addresses (reset links, sign-in tokens) and the owner's own window would never listen.
    if (!runtimeDir.isEmpty()) {
        const QString path = runtimeDir + "/nodaysidle-browser.sock";
        if (fits(path))
            return path;
    }
    if (!dataPath.isEmpty()) {
        const QString path = dataPath + "/instance.sock";
        if (fits(path))
            return path;
    }
    return {};
}

Options parseArguments(const QStringList &arguments) {
    // --incognito is what Chromium-family launchers pass for a private window and
    // --private-window what Firefox-family ones pass; both mean --private here.
    static const QStringList privateFlags = {"--private", "--incognito", "--private-window"};
    Options options;
    bool optionsEnded = false;
    for (const QString &argument : arguments) {
        if (optionsEnded || !argument.startsWith(QLatin1Char('-'))) {
            options.addresses << argument;
        } else if (argument == "--") {
            optionsEnded = true;
        } else if (privateFlags.contains(argument)) {
            options.privateWindow = true;
        } else if (argument == "--new-window") {
            options.newWindow = true;
        } else if (argument == "--help" || argument == "-h") {
            options.help = true;
        } else if (argument == "--version" || argument == "-v") {
            options.version = true;
        } else {
            // Launchers pass Chromium's own flags through; ignoring one never undoes a
            // private flag elsewhere on the line, in either order.
            options.unknownFlags << argument;
        }
    }
    return options;
}

QString usage() {
    return QStringLiteral(
        "Usage: nodaysidle-browser [options] [address...]\n"
        "\n"
        "Opens each address in a new tab of the running window, or starts the window.\n"
        "An address is a URL, a local file or words to search for.\n"
        "\n"
        "Options:\n"
        "  --new-window    Open a new browser window (with any addresses as its tabs)\n"
        "  --private, --incognito, --private-window\n"
        "                  Open a private window: its own process on an off-the-record\n"
        "                  profile that keeps no history, cookies or cache after it closes\n"
        "  -h, --help      Show this help and exit\n"
        "  -v, --version   Show the version and exit\n"
        "  --              Read everything after it as an address\n"
        "\n"
        "Other options are ignored.\n");
}

}  // namespace Launch
