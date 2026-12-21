#include <QDBusConnection>
#include <QFont>
#include <QGuiApplication>
#include <QRandomGenerator>
#include <QLocalServer>
#include <QUrl>
#include <QFile>
#include <QDir>
#include <QLocalSocket>
#include <QLockFile>
#include <QSocketNotifier>
#include <QThread>
#include <QTimer>
#include <QWindow>
#include <csignal>
#include <cstdio>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QStyleHints>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <QtWebEngineCore/qtwebenginecoreglobal.h>
#include <QWebEngineUrlScheme>
#include <QQuickWebEngineProfile>
#include <QWebEngineNotification>
#include <QPointer>
#ifdef NDS_LISTS_TEST_BUILD
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSslCertificate>
#include <QSslConfiguration>
#endif

#include "adblock.h"
#include "backend.h"
#include "importer.h"
#include "launch.h"
#include "listupdater.h"
#include "notifier.h"
#include "prefs.h"
#include "sitedata.h"
#include "theme.h"
#include "vault.h"
#include "windows.h"

int main(int argc, char *argv[]) {
    // --help and --version answer before anything else runs: no window, no engine, no
    // profile and no instance lock. Launchers probe --help to tell browser families apart.
    QStringList rawArguments;
    for (int i = 1; i < argc; ++i)
        rawArguments << QString::fromUtf8(argv[i]);
    const Launch::Options early = Launch::parseArguments(rawArguments);
    if (early.help) {
        std::fputs(qPrintable(Launch::usage()), stdout);
        return 0;
    }
    if (early.version) {
        std::printf("nodaysidle-browser %s\n", Launch::version);
        return 0;
    }

    // 1. Prefer native Wayland (zero XWayland overhead), but never override a platform the
    //    caller chose: offscreen and xcb are how this is driven in tests.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "wayland");
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");

    // Let QtWebEngine use native Wayland hardware acceleration; the renderer sandbox stays on.
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS",
            "--ignore-gpu-blocklist "
            "--enable-gpu-rasterization "
            "--enable-zero-copy "
            + qgetenv("QTWEBENGINE_CHROMIUM_FLAGS"));

    // --private (or --incognito, --private-window): a private window, its own process on an
    // off-the-record profile. It takes no part in the single-instance handoff and writes
    // nothing to the data folder, so the normal window's files are never overwritten by a stale
    // copy from this process. Read before the scene graph starts, so its pipeline cache stays in
    // memory too.
    const bool privateSession = early.privateWindow;
    if (privateSession) {
        qputenv("QSG_RHI_DISABLE_DISK_CACHE", "1");
        qputenv("QT_DISABLE_SHADER_DISK_CACHE", "1");
        // Compiled QML would otherwise go to ~/.cache on the first run after an upgrade.
        qputenv("QML_DISABLE_DISK_CACHE", "1");
        // The GPU driver's own shader cache (Mesa), here and in Chromium's GPU process.
        qputenv("MESA_SHADER_CACHE_DISABLE", "true");
    }

    // Opaque scheme for cosmetic element-hiding stylesheets: CorsEnabled ensures Blink runs
    // CORS enforcement and (with no ACAO header) marks responses opaque so document.styleSheets
    // cannot read cssRules; ContentSecurityPolicyIgnored lets it bypass page style-src.
    QWebEngineUrlScheme hideScheme(QByteArrayLiteral("ndhide"));
    hideScheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    hideScheme.setFlags(QWebEngineUrlScheme::SecureScheme
                        | QWebEngineUrlScheme::ContentSecurityPolicyIgnored
                        | QWebEngineUrlScheme::CorsEnabled
                        | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(hideScheme);

    QtWebEngineQuick::initialize();

    QGuiApplication app(argc, argv);
    app.setApplicationName("nodaysidle-browser");
    app.setApplicationDisplayName("nodaysidle");
    app.setApplicationVersion(QString::fromLatin1(Launch::version));
    app.setDesktopFileName("com.nodaysidle.Browser");

    QQuickStyle::setStyle("Basic");

    QFont uiFont(QStringLiteral("JetBrainsMono Nerd Font"));
    uiFont.setStyleHint(QFont::Monospace);
    uiFont.setWeight(QFont::DemiBold);
    uiFont.setPixelSize(14);
    app.setFont(uiFont);

    // Read again now that Qt has taken its own options (-platform, -style) out of argv, so their
    // values are not opened as addresses.
    QStringList appArguments;
    for (int i = 1; i < argc; ++i)
        appArguments << QString::fromUtf8(argv[i]);
    const QStringList args = Launch::parseArguments(appArguments).addresses;
    if (privateSession)
        app.setApplicationDisplayName("nodaysidle (Private)");

    // Paths become file addresses here, where the working directory is the caller's. Search
    // text stays text: the instance that opens it searches with its own engine.
    QStringList urls;
    for (const auto &arg : args) {
        const QString address = Backend::addressFor(arg);
        urls << (address.isEmpty() ? Backend::cleanInput(arg) : address);
    }

    // One instance owns the profile; later launches hand their URLs to it and exit. The socket
    // lives in XDG_RUNTIME_DIR (0700, this user only), or else in the 0700 data folder. When
    // neither path fits in sun_path there is no socket at all, never one in /tmp: the window
    // runs without taking over later launches (see Launch::instanceSocketPath).
    // A lock file decides who owns the profile, so two launches in the same instant cannot
    // both start (and the second cannot unlink the first one's live socket).
    const QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // Cookies, site storage and cache go under here: make it 0700 before the engine creates
    // anything in it with the default umask.
    if (!privateSession) {
        QDir().mkpath(dataPath);
        QFile::setPermissions(dataPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    const QString runtimeDir = qEnvironmentVariableIsEmpty("XDG_RUNTIME_DIR")
        ? QString()
        : QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString serverName = Launch::instanceSocketPath(runtimeDir, dataPath);
    QLockFile instanceLock(dataPath + "/instance.lock");
    // Held for the whole run, so it never goes stale by age (the default is 30 s). A crashed
    // owner's lock is still taken over: QLockFile sees that its PID is gone.
    instanceLock.setStaleLockTime(0);
    if (!privateSession && !instanceLock.tryLock(0)) {
        if (serverName.isEmpty()) {
            std::fprintf(stderr, "nodaysidle: another instance holds %s, and with no private place for its socket "
                                 "(XDG_RUNTIME_DIR is unset and the data folder's path is too long) "
                                 "this launch cannot hand it the address\n",
                         qPrintable(instanceLock.fileName()));
            return 1;
        }
        // The owner may still be starting up and not listening yet: give it a few seconds.
        for (int attempt = 0; attempt < 30; ++attempt) {
            QLocalSocket client;
            client.connectToServer(serverName);
            if (client.waitForConnected(200)) {
                // Read the protocol-2 greeting before writing so the server never hits EPIPE
                // before draining our payload; a legacy v0.6.0 server writes nothing and times out.
                const bool proto2 = client.waitForReadyRead(150) && client.readLine().trimmed() == "nodaysidle 2";
                QByteArray payload;
                if (early.webApp && proto2)
                    payload += "nodaysidle:app-window\n";
                else if (early.newWindow && proto2)
                    payload += "nodaysidle:new-window\n";
                payload += urls.join('\n').toUtf8() + "\n";
                client.write(payload);
                client.waitForBytesWritten(1000);
                client.disconnectFromServer();
                return 0;
            }
            QThread::msleep(100);
        }
        qWarning("nodaysidle: another instance holds %s but does not answer on %s",
                 qPrintable(instanceLock.fileName()), qPrintable(serverName));
        return 1;
    }

    Theme theme;
    Backend backend(privateSession);
    Preferences prefs(QString(), nullptr, privateSession);
    backend.setSearchTemplate(prefs.searchTemplate());
    QObject::connect(&prefs, &Preferences::changed, &backend, [&backend, &prefs] { backend.setSearchTemplate(prefs.searchTemplate()); });
    if (!prefs.setAside().isEmpty())
        QTimer::singleShot(0, &backend, [&backend, &prefs] { emit backend.notice("Damaged settings were kept as " + prefs.setAside()); });
    else if (prefs.readOnly())
        QTimer::singleShot(0, &backend, [&backend] { emit backend.notice("settings.json could not be read, so changes to it are not saved this time"); });

    // Follow the theme's mode so pages' prefers-color-scheme matches the desktop.
    const auto applyColorScheme = [&app, &theme] {
        app.styleHints()->setColorScheme(theme.dark() ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    };
    QObject::connect(&theme, &Theme::changed, &app, applyColorScheme);
    applyColorScheme();

    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!privateSession && serverName.isEmpty()) {
        std::fprintf(stderr, "nodaysidle: XDG_RUNTIME_DIR is unset and the data folder's path is too long for a socket, "
                             "so links from other apps cannot reach this window while it runs\n");
    } else if (!privateSession) {
        QLocalServer::removeServer(serverName);
        if (!server.listen(serverName))
            qWarning("nodaysidle: could not listen on %s (%s); links from other apps will start a new window",
                     qPrintable(serverName), qPrintable(server.errorString()));
    }
    for (QString &url : urls)
        url = backend.normalizeUrl(url);

    // The default QtWebEngine profile is off-the-record, so logins would vanish on exit.
    // A named profile with an explicit storage path keeps cookies, cache and site data on disk.
    // A private window's profile has no storage name: off the record, so cookies, cache, site
    // storage and permissions live in memory and go when the process exits.
    auto *profile = new QQuickWebEngineProfile(&app);
    if (privateSession) {
        profile->setOffTheRecord(true);
    } else {
        profile->setStorageName("nodaysidle-browser");
        profile->setOffTheRecord(false);
        profile->setPersistentStoragePath(dataPath + "/webengine");
        profile->setCachePath(dataPath + "/cache");
        profile->setPersistentCookiesPolicy(QQuickWebEngineProfile::ForcePersistentCookies);
    }
    // Plain Chrome UA without the "QtWebEngine" token, which Google's sign-in rejects.
    // Chromium reduces the UA to major.0.0.0, so the version must match the engine.
    const QString chromeMajor = QString::fromLatin1(qWebEngineChromiumVersion()).section('.', 0, 0);
    profile->setHttpUserAgent(QString("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "
                                      "Chrome/%1.0.0.0 Safari/537.36").arg(chromeMajor));
    profile->setHttpAcceptLanguage("en-US,en;q=0.9");
    profile->setPersistentPermissionsPolicy(QQuickWebEngineProfile::PersistentPermissionsPolicy::StoreInMemory);
    auto *adBlocker = new AdBlocker(dataPath + "/blocklists", profile, !privateSession);
    profile->setUrlRequestInterceptor(adBlocker);
    const QString cosmeticToken = QString::fromLatin1(
        QByteArray::number(QRandomGenerator::global()->generate64(), 16)
        + QByteArray::number(QRandomGenerator::global()->generate64(), 16));
    profile->installUrlSchemeHandler(QByteArrayLiteral("ndhide"),
                                     new CosmeticSchemeHandler(adBlocker, cosmeticToken, profile));
    adBlocker->setHttpsOnly(prefs.httpsOnly());
    adBlocker->setStripTrackingParams(prefs.stripTrackingParams());
    adBlocker->setSendGpc(prefs.sendGpc());
    QObject::connect(&prefs, &Preferences::changed, adBlocker, [adBlocker, &prefs] {
        adBlocker->setHttpsOnly(prefs.httpsOnly());
        adBlocker->setStripTrackingParams(prefs.stripTrackingParams());
        adBlocker->setSendGpc(prefs.sendGpc());
    });
    auto *siteData = new SiteData(profile, profile);
    auto *webNotifier = new Notifier(QDBusConnection::sessionBus(), privateSession, profile);
    QObject::connect(profile, &QQuickWebEngineProfile::presentNotification, webNotifier,
                     [webNotifier](QWebEngineNotification *notification) {
        if (!notification)
            return;
        notification->setParent(webNotifier);
        QPointer<QWebEngineNotification> guard(notification);
        Notifier::Content content;
        content.origin = notification->origin();
        content.title = notification->title();
        content.message = notification->message();
        content.tag = notification->tag();
        content.icon = notification->icon();
        Notifier::Hooks hooks;
        hooks.shown = [guard] { if (guard) guard->show(); };
        hooks.clicked = [guard] { if (guard) guard->click(); };
        hooks.closed = [guard] { if (guard) guard->close(); };
        hooks.released = [guard] { if (guard) guard->deleteLater(); };
        const quint64 token = webNotifier->present(content, std::move(hooks));
        QObject::connect(notification, &QWebEngineNotification::closed, webNotifier, [webNotifier, token] {
            webNotifier->pageClosed(token);
        });
    });
    QObject::connect(webNotifier, &Notifier::fallback, &backend, [&backend](const QString &title, const QString &host) {
        emit backend.notice(host.isEmpty() ? title : (title + QStringLiteral(" — ") + host));
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, webNotifier, &Notifier::closeAll);

    // Opt-in downloads of public filter lists into the blocker's folder. Nothing is fetched
    // until a list is ticked in Settings or "Update lists now" is pressed. Its network object
    // is its own: the page profile's cookies and cache are not in reach of it.
    auto *listUpdater = new ListUpdater(dataPath + "/blocklists", dataPath + "/list-updates.json", &prefs,
                                        privateSession, ListUpdater::builtinCatalog(), profile);
#ifdef NDS_LISTS_TEST_BUILD
    // Only in the build the seat checks use: a catalog and a certificate authority for the
    // fake list server, read from the profile's own folder. The shipped build has no such path.
    {
        QFile catalogFile(dataPath + "/nds-test/catalog.json");
        if (catalogFile.open(QIODevice::ReadOnly)) {
            QList<ListUpdater::Catalog> catalog;
            for (const QJsonValue &value : QJsonDocument::fromJson(catalogFile.readAll()).array()) {
                const QJsonObject o = value.toObject();
                catalog.append({o.value("id").toString(), o.value("name").toString(), o.value("url").toString()});
            }
            delete listUpdater;
            listUpdater = new ListUpdater(dataPath + "/blocklists", dataPath + "/list-updates.json", &prefs,
                                          privateSession, catalog, profile);
        }
        QFile caFile(dataPath + "/nds-test/ca.pem");
        if (caFile.open(QIODevice::ReadOnly)) {
            QSslConfiguration tls = QSslConfiguration::defaultConfiguration();
            tls.addCaCertificates(QSslCertificate::fromData(caFile.readAll()));
            listUpdater->setTlsConfiguration(tls);
        }
    }
#endif

    // Downloads are handled in QML (WebEngineProfile.downloadRequested): nothing is written
    // to disk until the person presses Save in the shelf.

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &Backend::flushHistory);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &Backend::clearSecretClipboard);

    Vault vault(dataPath + "/passwords.vault", "vault-key", nullptr, privateSession);
    Importer importer(&backend, &vault);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("prefs", &prefs);
    engine.rootContext()->setContextProperty("appProfile", profile);
    engine.rootContext()->setContextProperty("adBlocker", adBlocker);
    engine.rootContext()->setContextProperty("cosmeticToken", cosmeticToken);
    engine.rootContext()->setContextProperty("listUpdater", listUpdater);
    engine.rootContext()->setContextProperty("siteData", siteData);
    engine.rootContext()->setContextProperty("notifier", webNotifier);
    engine.rootContext()->setContextProperty("vault", &vault);
    engine.rootContext()->setContextProperty("importer", &importer);

    Windows windows(&engine, &backend, dataPath + "/session.json", privateSession);
    engine.rootContext()->setContextProperty("windows", &windows);

    // Notification clicks are handled once in C++ so multi-window never duplicates them.
    QObject::connect(webNotifier, &Notifier::activated, &windows, [&windows](const QString &origin) {
        windows.focusTab(origin);
    });

    QObject::connect(&server, &QLocalServer::newConnection, &windows, [&server, &backend, &windows] {
      while (auto *socket = server.nextPendingConnection()) {
        auto buffer = std::make_shared<QByteArray>();
        auto collected = std::make_shared<QStringList>();
        auto wantApp = std::make_shared<bool>(false);
        auto wantNewWindow = std::make_shared<bool>(false);
        auto sawFirstLine = std::make_shared<bool>(false);
        auto finished = std::make_shared<bool>(false);
        constexpr int maxUrls = 50;
        constexpr qsizetype maxBuffer = 64 * 1024;
        const auto takeLine = [&backend, collected, wantApp, wantNewWindow, sawFirstLine](const QByteArray &line) {
            if (!*sawFirstLine) {
                *sawFirstLine = true;
                if (line == "nodaysidle:app-window") {
                    *wantApp = true;
                    return;
                }
                if (line == "nodaysidle:new-window") {
                    *wantNewWindow = true;
                    return;
                }
            }
            if (collected->size() >= maxUrls)
                return;
            const QString url = Backend::normalizeAddress(QString::fromUtf8(line), backend.searchTemplate(), false);
            const QString scheme = QUrl(url).scheme();
            if (scheme != "http" && scheme != "https" && scheme != "file" && url != Backend::startPage())
                return;
            collected->append(url);
        };
        const auto drain = [socket, buffer, takeLine] {
            buffer->append(socket->readAll());
            if (buffer->size() > maxBuffer) {
                buffer->clear();
                socket->abort();
                return;
            }
            qsizetype newline;
            while ((newline = buffer->indexOf('\n')) >= 0) {
                const QByteArray line = buffer->left(newline).trimmed();
                buffer->remove(0, newline + 1);
                if (!line.isEmpty())
                    takeLine(line);
            }
        };
        const auto finish = [socket, buffer, collected, wantApp, wantNewWindow, finished, drain, takeLine, &windows] {
            if (*finished)
                return;
            *finished = true;
            drain();
            const QByteArray rest = buffer->trimmed();
            if (!rest.isEmpty())
                takeLine(rest);
            if (*wantApp && collected->size() == 1)
                windows.openApp(collected->first());
            else
                windows.openUrls(*collected, *wantNewWindow || collected->isEmpty());
            socket->deleteLater();
        };
        QObject::connect(socket, &QLocalSocket::readyRead, &windows, drain);
        QObject::connect(socket, &QLocalSocket::disconnected, &windows, finish);
        // Drain any already-arrived bytes first and never call synchronous flush(): a legacy
        // client that writes and closes immediately would otherwise trigger EPIPE and abort the
        // socket before its unread rx buffer is drained.
        if (socket->bytesAvailable() > 0)
            drain();
        if (socket->state() == QLocalSocket::UnconnectedState) {
            finish();
        } else {
            socket->write("nodaysidle 2\n");
        }
      }
    });

    // A logout, reboot or `kill` sends SIGTERM: snapshot every window before quitting.
    static int quitSignalFds[2] = {-1, -1};
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, quitSignalFds) == 0) {
        auto *sigNotifier = new QSocketNotifier(quitSignalFds[1], QSocketNotifier::Read, &app);
        QObject::connect(sigNotifier, &QSocketNotifier::activated, &app, [sigNotifier, &windows] {
            sigNotifier->setEnabled(false);
            char drain[16];
            while (::read(quitSignalFds[1], drain, sizeof drain) > 0) {}
            windows.quit();
        });
        struct sigaction action {};
        action.sa_handler = [](int) {
            const char byte = 1;
            [[maybe_unused]] const ssize_t written = ::write(quitSignalFds[0], &byte, 1);
        };
        sigemptyset(&action.sa_mask);
        action.sa_flags = SA_RESTART;
        ::sigaction(SIGTERM, &action, nullptr);
        ::sigaction(SIGINT, &action, nullptr);
        ::sigaction(SIGHUP, &action, nullptr);
    }

    if (!windows.startFromSession(urls, early.newWindow, early.webApp))
        return -1;

    return app.exec();
}
