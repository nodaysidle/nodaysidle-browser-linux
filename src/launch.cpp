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
    std::vector<std::string> raw;
    raw.reserve(std::size_t(arguments.size()));
    for (const QString &argument : arguments)
        raw.push_back(argument.toStdString());
    const Handoff::Options parsed = Handoff::parse(raw);
    Options options;
    options.privateWindow = parsed.privateWindow;
    options.newWindow = parsed.newWindow;
    options.webApp = parsed.webApp;
    options.help = parsed.help;
    options.version = parsed.version;
    for (const std::string &address : parsed.addresses)
        options.addresses << QString::fromStdString(address);
    for (const std::string &flag : parsed.unknownFlags)
        options.unknownFlags << QString::fromStdString(flag);
    return options;
}

QString usage() {
    return QString::fromUtf8(Handoff::usage);
}

}  // namespace Launch
