#include "handoff.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace Handoff {

const char usage[] =
    "Usage: nodaysidle-browser [options] [address...]\n"
    "\n"
    "Opens each address in a new tab of the running window, or starts the window.\n"
    "An address is a URL, a local file or words to search for.\n"
    "\n"
    "Options:\n"
    "  --app=URL       Open a compact web app window for an HTTP or HTTPS address\n"
    "  --new-window    Open a new browser window (with any addresses as its tabs)\n"
    "  --private, --incognito, --private-window\n"
    "                  Open a private window: its own process on an off-the-record\n"
    "                  profile that keeps no history, cookies or cache after it closes\n"
    "  -h, --help      Show this help and exit\n"
    "  -v, --version   Show the version and exit\n"
    "  --              Read everything after it as an address\n"
    "\n"
    "Other options are ignored.\n";

namespace {

// sun_path holds 108 bytes on Linux and 104 on the BSDs, NUL included; stay under both.
constexpr std::size_t socketPathBudget = 104;

bool startsWith(const std::string &s, const char *prefix) {
    return s.compare(0, std::strlen(prefix), prefix) == 0;
}

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\v' || c == '\f';
}

bool exists(const std::string &path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0;
}

// Waits for fd to be ready for events until deadline; false on timeout or error.
bool waitFor(int fd, short events, std::chrono::steady_clock::time_point deadline) {
    for (;;) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline)
            return false;
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
        const int timeoutMs = left.count() > 0 ? int(left.count()) : 1;
        pollfd p{fd, events, 0};
        const int n = ::poll(&p, 1, timeoutMs);
        if (n > 0)
            return (p.revents & events) != 0;
        if (n == 0 || errno != EINTR)
            return false;
    }
}

}  // namespace

Options parse(const std::vector<std::string> &arguments) {
    // --incognito is what Chromium-family launchers pass for a private window and
    // --private-window what Firefox-family ones pass; both mean --private here.
    Options options;
    bool optionsEnded = false;
    for (const std::string &argument : arguments) {
        if (optionsEnded || !startsWith(argument, "-")) {
            options.addresses.push_back(argument);
        } else if (argument == "--") {
            optionsEnded = true;
        } else if (argument == "--private" || argument == "--incognito" || argument == "--private-window") {
            options.privateWindow = true;
        } else if (startsWith(argument, "--app=https://") || startsWith(argument, "--app=http://")) {
            options.webApp = true;
            options.addresses.push_back(argument.substr(6));
        } else if (argument == "--new-window") {
            options.newWindow = true;
        } else if (argument == "--help" || argument == "-h") {
            options.help = true;
        } else if (argument == "--version" || argument == "-v") {
            options.version = true;
        } else {
            // Launchers pass Chromium's own flags through; ignoring one never undoes a
            // private flag elsewhere on the line, in either order.
            options.unknownFlags.push_back(argument);
        }
    }
    options.webApp = options.webApp && options.addresses.size() == 1;
    return options;
}

std::string lineFor(const std::string &address, const std::string &cwd, const std::string &home) {
    // A line break would split the address into two lines on the socket.
    std::string line;
    for (char c : address) {
        if (c != '\n' && c != '\r')
            line += c;
    }
    std::size_t begin = 0;
    std::size_t end = line.size();
    while (begin < end && isSpace(line[begin]))
        ++begin;
    while (end > begin && isSpace(line[end - 1]))
        --end;
    const std::string trimmed = line.substr(begin, end - begin);
    std::string path;
    // No working folder (it was deleted): "./x" must not turn into "/x".
    if (startsWith(trimmed, "./") && !cwd.empty())
        path = cwd + trimmed.substr(1);
    else if (startsWith(trimmed, "../") && !cwd.empty())
        path = cwd + "/" + trimmed;
    else if (startsWith(trimmed, "~/") && !home.empty())
        path = home + trimmed.substr(1);
    // Absolute only when it names a file: missing ones stay text, as typed text does.
    if (!path.empty() && exists(path))
        return path;
    return line;
}

std::string payload(const std::vector<std::string> &lines, bool newWindow, bool protocol2, bool webApp) {
    std::string bytes;
    if (webApp && protocol2)
        bytes += "nodaysidle:app-window\n";
    else if (newWindow && protocol2)
        bytes += "nodaysidle:new-window\n";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0)
            bytes += '\n';
        bytes += lines[i];
    }
    bytes += '\n';
    return bytes;
}

std::string socketPath(const char *runtimeDir) {
    // Only a folder this user alone can write to: in one another account controls, it could
    // listen first and collect every address handed over (reset links, sign-in tokens).
    if (runtimeDir == nullptr || runtimeDir[0] != '/')
        return {};
    struct stat st;
    if (::stat(runtimeDir, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != ::getuid()
        || (st.st_mode & 0777) != 0700)
        return {};
    const std::string path = std::string(runtimeDir) + "/nodaysidle-browser.sock";
    if (path.size() > socketPathBudget)
        return {};
    return path;
}

Result send(const std::string &socketPath, const std::vector<std::string> &lines, bool newWindow, bool webApp) {
    if (socketPath.empty() || socketPath.size() >= sizeof(sockaddr_un::sun_path))
        return Result::Unavailable;
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return Result::Unavailable;
    struct Closer {
        int fd;
        ~Closer() { ::close(fd); }
    } closer{fd};

    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, socketPath.c_str(), socketPath.size() + 1);
    const auto start = std::chrono::steady_clock::now();
    if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof address) != 0) {
        // A full backlog: the window is busy. The app's own retry loop takes it from here.
        if (errno != EINPROGRESS && errno != EAGAIN)
            return Result::Unavailable;
        if (!waitFor(fd, POLLOUT, start + std::chrono::milliseconds(200)))
            return Result::Unavailable;
        int error = 0;
        socklen_t size = sizeof error;
        if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) != 0 || error != 0)
            return Result::Unavailable;
    }

    // The listener must be this user: the folder check keeps others out, this keeps a
    // socket left by a different account from collecting the addresses.
    ucred peer{};
    socklen_t peerSize = sizeof peer;
    if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &peerSize) != 0 || peer.uid != ::getuid())
        return Result::Unavailable;

    // Read the greeting before writing, so the window never hits EPIPE before draining the
    // payload; a v0.6.0 window writes nothing, and then the new-window line is left out.
    constexpr std::size_t maxGreetingBytes = 64;
    std::string received;
    const auto greetingDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
    while (received.size() < maxGreetingBytes
           && received.find('\n') == std::string::npos
           && std::chrono::steady_clock::now() < greetingDeadline
           && waitFor(fd, POLLIN, greetingDeadline)) {
        char buffer[maxGreetingBytes];
        const std::size_t want = maxGreetingBytes - received.size();
        const ssize_t n = ::read(fd, buffer, want);
        if (n > 0)
            received.append(buffer, std::size_t(n));
        else if (n == 0 || (errno != EINTR && errno != EAGAIN))
            break;
    }
    const bool protocol2 = received.substr(0, received.find('\n')) == greeting;

    const std::string bytes = payload(lines, newWindow, protocol2, webApp);
    std::size_t written = 0;
    const auto writeDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
    while (written < bytes.size()) {
        const ssize_t n = ::send(fd, bytes.data() + written, bytes.size() - written, MSG_NOSIGNAL);
        if (n > 0) {
            written += std::size_t(n);
        } else if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
            if (!waitFor(fd, POLLOUT, writeDeadline))
                break;
        } else {
            break;
        }
    }
    // Nothing written: the app may still hand the addresses over. Part written: the window
    // has a cut list, and sending it again would open the first part twice.
    return written > 0 ? Result::Sent : Result::Unavailable;
}

}  // namespace Handoff
