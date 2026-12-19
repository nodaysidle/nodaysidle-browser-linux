import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtWebEngine
import "safetext.js" as SafeText
import "workerclear.js" as WorkerClear

ApplicationWindow {
    id: appWindow
    visible: true
    width: 1200
    height: 800
    title: {
        // closeTab() removes the row before it moves currentTabIndex: guard the read.
        const item = currentTabIndex >= 0 && currentTabIndex < tabsModel.count ? tabsModel.get(currentTabIndex) : null;
        const t = item ? item.title : "";
        const app = backend.privateSession ? "nodaysidle (Private)" : "nodaysidle";
        return t.length > 0 && t !== "nodaysidle" ? t + " | " + app : app;
    }
    color: theme.background

    // Tabs Model
    ListModel {
        id: tabsModel
    }

    readonly property int cornerRadius: Math.min(theme.radius, 10)
    property int currentTabIndex: 0
    property var initialTabs: []
    property int initialIndex: 0
    property var launchUrls: []
    readonly property var chromeAppScripts: [{
        name: "chrome-app",
        injectionPoint: WebEngineScript.DocumentCreation,
        worldId: WebEngineScript.MainWorld,
        runsOnSubFrames: true,
        sourceCode: backend.readResource(":/chrome_app.js")
    }]
    // The login agent runs in its own world; the nonce proves its console lines came from it.
    // The mask key keys the mask on a submitted login and never appears on a console line.
    readonly property var loginScripts: [{
        name: "login",
        injectionPoint: WebEngineScript.DocumentReady,
        worldId: WebEngineScript.ApplicationWorld,
        runsOnSubFrames: false,
        sourceCode: "var __ndNonce = '" + vault.nonce + "';\nvar __ndMaskKey = '" + vault.maskKey
            + "';\nvar __ndPrivate = " + backend.privateSession + ";\n"
            + backend.readResource(":/login.js")
    }]
    // Pre-injected once per document in ApplicationWorld (zero DOM work until start() is called)
    // so Alt+F / Alt+Shift+F / Alt+Y never serialize and IPC-send 35 KB on every press.
    readonly property var hintsScripts: [{
        name: "hints",
        injectionPoint: WebEngineScript.DocumentReady,
        worldId: WebEngineScript.ApplicationWorld,
        runsOnSubFrames: false,
        sourceCode: backend.readResource(":/hints.js")
    }]
    // shortcut: Qt6WebEngine has no public user-origin stylesheet API, so adoptedStyleSheets
    // keeps the hiding rules out of document.styleSheets and the DOM before first paint;
    // upgrade if QtWebEngine exposes WebDocument::InsertStyleSheet.
    readonly property var cosmeticScripts: [{
        name: "nd-cosmetic",
        injectionPoint: WebEngineScript.DocumentCreation,
        worldId: WebEngineScript.ApplicationWorld,
        runsOnSubFrames: true,
        sourceCode: "(function(){var p=location.protocol;if(p!=='http:'&&p!=='https:')return;"
            + "var t='';try{if(location.ancestorOrigins&&location.ancestorOrigins.length)"
            + "t='&top='+encodeURIComponent(location.ancestorOrigins[location.ancestorOrigins.length-1]);}catch(e){}"
            + "try{var x=new XMLHttpRequest();x.open('GET','ndhide://sheet/?k=" + cosmeticToken + "&t='+Date.now()+t,false);x.send();"
            + "if(x.status===200&&x.responseText){var s=new CSSStyleSheet();s.replaceSync(x.responseText);"
            + "document.adoptedStyleSheets=[...document.adoptedStyleSheets,s];}}catch(e){}})();"
    }]
    readonly property var pageScripts: chromeAppScripts.concat(loginScripts, hintsScripts, cosmeticScripts)
    readonly property string hintsSource: backend.readResource(":/hints.js")
    // Injected before the start page's own scripts so it never flashes the default dark theme.
    readonly property var homeThemeScript: [{
        name: "home-theme",
        injectionPoint: WebEngineScript.DocumentCreation,
        worldId: WebEngineScript.MainWorld,
        runsOnSubFrames: false,
        // Only the start page gets the palette: on any other site it would tell every page this
        // browser and the person's desktop theme.
        sourceCode: "if (location.href === 'qrc:/home.html') window.__ndTheme = {" +
            "'--bg':'" + theme.background + "'," +
            "'--surface':'" + theme.surface + "'," +
            "'--line':'" + theme.line + "'," +
            "'--strong':'" + theme.textStrong + "'," +
            "'--muted':'" + theme.mutedText + "'," +
            "'--accent':'" + theme.accent + "'," +
            "'--link':'" + theme.linkText + "'};"
    }]
    // Reactive handle on the visible tab's view; toolbar bindings depend on it.
    property var activeView: null
    onActiveViewChanged: {
        var nextUrl = activeView ? activeView.url.toString() : "";
        hoveredLinkUrl = "";
        if (askUrl.length > 0 && nextUrl !== askUrl)
            resetAskConversation();
        if (accountChoices && !accountChoices.isPopup && accountChoices.view !== activeView)
            accountChoices = null;
        if (hintsActive && hintsView !== activeView)
            closeHints(false);
        // The scam verdict and the find count belong to the tab that was left.
        if (scamBusy)
            cancelScamCheck();
        scamScores = null;
        scamOutput.text = "";
        if (findVisible) {
            const shown = activeView;
            // Searching again would move to the next match: show the tab's own last answer.
            if (findInput.text.length === 0)
                findStatus = "";
            else if (shown && shown.findResult && shown.findResult.text === findInput.text
                     && shown.findResult.caseSensitive === findCaseSensitive)
                findStatus = shown.findResult.status;
            else
                runFind(false);
        }
    }
    // A page's own fullscreen ends with its tab: leaving the tab must not leave the window
    // without its chrome and with Escape aimed at a view that is not fullscreen.
    function exitPageFullScreen() {
        var view = fullScreenView;
        fullScreenView = null;
        if (!pageFullScreen)
            return;
        if (hintsActive)
            closeHints(false);
        pageFullScreen = false;
        appWindow.visibility = Window.Windowed;
        if (view)
            view.fullScreenCancelled();
    }
    // Set while closeTab() renumbers the current tab after removing one to its left: the
    // tab on screen did not change, so neither should the address field or the focus.
    property bool shiftingTabIndex: false
    onCurrentTabIndexChanged: {
        if (shiftingTabIndex)
            return;
        if (currentTabIndex >= 0 && currentTabIndex < tabsModel.count)
            tabsModel.setProperty(currentTabIndex, "lastActiveAt", nextMruStamp());
        if (pageFullScreen)
            exitPageFullScreen();
        // The address field showed the tab that was left. Let go of it, so it shows this tab's
        // address and the keyboard can go to this tab's page.
        if (urlInput.activeFocus)
            urlInput.focus = false;
        refreshActiveView();
        // Keep the active pill on screen when the strip is narrower than its contents.
        tabsList.positionViewAtIndex(currentTabIndex, ListView.Contain);
        sessionSaveTimer.restart();
        Qt.callLater(focusPage);
    }
    // A panel or prompt that goes away must not leave the keyboard on something hidden.
    onHistoryVisibleChanged: if (!historyVisible) Qt.callLater(focusPage)
    onPasswordsVisibleChanged: if (!passwordsVisible) Qt.callLater(focusPage)
    onSettingsVisibleChanged: if (!settingsVisible) Qt.callLater(focusPage)
    onScamVisibleChanged: if (!scamVisible) Qt.callLater(focusPage)
    onAskVisibleChanged: if (!askVisible) Qt.callLater(focusPage)
    onQuitPromptVisibleChanged: if (!quitPromptVisible) Qt.callLater(focusPage)
    onPendingLoginChanged: if (!pendingLogin) Qt.callLater(focusPage)
    onAccountChoicesChanged: if (!accountChoices) Qt.callLater(focusPage)
    property bool bookmarksBarVisible: true
    property bool scamVisible: false
    property bool scamBusy: false
    // Bumped by every start and cancel: a page read that comes back late is dropped.
    property int scamSeq: 0
    property int askSeq: 0
    property var scamScores: null
    property bool askVisible: false
    property bool askBusy: false
    property var askMessages: []
    property string askUrl: ""
    property string askPending: ""
    property int adBlockTick: 0
    property int bookmarksTick: 0
    property bool pageFullScreen: false
    // The tab whose page asked for fullscreen; Escape and leaving the tab hand it back.
    property var fullScreenView: null
    // A context menu that is open: Escape closes it before anything behind it.
    property var activeMenu: null
    property bool findVisible: false
    property bool findCaseSensitive: false
    property string hoveredLinkUrl: ""
    property double mruClock: 0
    readonly property string activeSearchEngineName: {
        const id = prefs.searchEngine;
        if (id === "custom")
            return "Custom search";
        const engines = prefs.searchEngines;
        for (let i = 0; i < engines.length; ++i) {
            if (engines[i].id === id)
                return engines[i].name;
        }
        return "DuckDuckGo";
    }
    property bool hintsActive: false
    property bool hintsReady: false
    property string hintsMode: "open"
    property int hintsCount: 0
    property string hintsPrefix: ""
    property var hintsView: null
    property int hintsSeq: 0
    property var hintsPendingKeys: []
    // Keys typed while a chosen hint waits for key-up drain, replayed once the hint commits.
    property var hintsReplayQueue: []
    property string hintsCommitKind: ""
    property var hintsCommitView: null
    // A complete label waits for its key's release before it is committed.
    property bool hintsChosen: false
    property int hintsCommitSeq: -1
    // Hints are over, but the catcher holds the keyboard until the keys pressed on it are up.
    property bool hintsDraining: false
    // Keys pressed on the catcher and not yet released, by key code.
    property var hintsHeld: ({})
    property bool historyVisible: false
    property bool passwordsVisible: false
    property bool settingsVisible: false
    property var pendingLogin: null
    property var accountChoices: null

    ListModel {
        id: askTurnsModel
    }

    Connections {
        target: adBlocker
        function onChanged() { adBlockTick++; }
    }
    readonly property var bookmarkBarItems: {
        var items = [];
        var folders = {};
        var order = [];
        var all = backend.bookmarks;
        for (let i = 0; i < all.length; ++i) {
            let folder = all[i].folder;
            if (!folder) {
                items.push(all[i]);
            } else {
                if (!folders[folder]) { folders[folder] = []; order.push(folder); }
                folders[folder].push(all[i]);
            }
        }
        for (let j = 0; j < order.length; ++j)
            items.push({ title: order[j], url: "", children: folders[order[j]] });
        return items;
    }
    property var historyItems: []
    property var suggestions: []
    property int suggestIndex: -1
    property string findStatus: ""
    property var closedTabs: []
    // A permission request belongs to the tab that asked, so the bar only shows the
    // current tab's; webView.permissionRequest holds each one.
    // The prompt never takes focus: a page can ask while the person is typing, and the
    // next Space or Enter would then answer Allow. Escape answers No (see handleEscape()).
    readonly property var currentPermission: activeView ? activeView.permissionRequest : null
    // The current tab's rejected certificate, if any; the bar below says which host and why.
    readonly property var certificateProblem: activeView ? activeView.certificateProblem : null
    // Downloads wait here until the person answers; see requestDownload().
    property var downloads: []
    // While the saved tabs are being rebuilt, do not write the half-built list back.
    property bool restoringSession: true
    property bool quitPromptVisible: false
    property int quitTabCount: 0
    // Set by showUndo(); the toast then carries an Undo button.
    property var undoAction: null

    // Clear site data. The site's tabs are discarded first, so nothing of theirs runs; then each
    // origin's page storage is cleared from an empty page made at that origin (no request is
    // sent and none of the site's scripts run), and its service workers through a hidden
    // inspector (workerclear.js); then the cookies go and the tabs reload.
    property var siteClear: null
    property int siteClearSeq: 0
    property int siteClearPoolCount: 0
    property int siteDataTick: 0

    // Repeater items are typed QQuickItem to the linter.
    // qmllint disable missing-property
    function siteTabs(site) {
        const list = [];
        for (let i = 0; i < tabsModel.count; ++i) {
            const view = webViewRepeater.itemAt(i);
            const tabUrl = tabsModel.get(i).url || "";
            const viewUrl = view ? view.url.toString() : "";
            const effectiveUrl = viewUrl.length > 0 ? viewUrl : tabUrl;
            if (siteData.inSite(effectiveUrl, site))
                list.push({ url: effectiveUrl, view: view });
        }
        return list;
    }

    function siteWorkersDone(view, seq) {
        if (siteClear && !siteClear.swDone && !siteClear.swDispatched && seq === siteClear.seq) {
            const at = siteClear.waiting.indexOf(view);
            if (at >= 0)
                siteClear.waiting.splice(at, 1);
            if (siteClear.waiting.length === 0)
                scheduleDiscardSiteTabs(siteClear);
        }
    }

    function clearSiteData(site) {
        if (siteClear || !site)
            return;
        if (windows.siteClearOwner && windows.siteClearOwner !== appWindow) {
            backend.notice("Site clear already in progress in another window");
            return;
        }
        windows.siteClearOwner = appWindow;
        const seq = ++siteClearSeq;
        const open = [];
        const views = [];
        const waiting = [];
        const swScript = makeSwUnregisterScript(seq);
        const allRoots = windows.roots;
        for (let r = 0; r < allRoots.length; ++r) {
            const root = allRoots[r];
            if (!root || !root.siteTabs)
                continue;
            const matches = root.siteTabs(site);
            for (let i = 0; i < matches.length; ++i) {
                const entry = matches[i];
                open.push(entry.url);
                const view = entry.view;
                if (view && !view.deferredLoad) {
                    views.push(view);
                    if (view.discarded)
                        continue;
                    view.unregistering = true;
                    view.runJavaScript(swScript, WebEngineScript.ApplicationWorld);
                    waiting.push(view);
                }
            }
        }
        siteClear = {
            seq: seq,
            site: site,
            origins: siteData.storageOrigins(site, open.concat(backend.visitedOrigins())),
            next: 0,
            inFlight: 0,
            swDone: false,
            swDispatched: false,
            finishing: false,
            views: views,
            waiting: waiting,
            storageDone: false,
            workers: null,
            started: Date.now()
        };
        siteClear.workers = WorkerClear.create(siteClear.origins, function (url) { return siteData.inSite(url, site); });
        workerChannel.active = true;
        workerChannelTimeout.restart();
        if (waiting.length > 0)
            swUnregisterPoll.start();
        else
            discardSiteTabs();
    }

    // Only a page loaded from the network can reach its origin's service workers (the empty
    // clearing page cannot), so the site's open pages unregister them, out of the page's reach.
    // Completion signals back immediately on the nonce console channel; swUnregisterPoll stays as
    // a fallback if a tab crashes or navigates before reporting.
    function makeSwUnregisterScript(seq) {
        return "(async () => { try { sessionStorage.clear(); } catch (e) {}"
            + " try {"
            + " for (const r of await navigator.serviceWorker.getRegistrations()) await r.unregister();"
            + " } catch (e) {} self.__ndWorkersGone = true;"
            + " console.log(" + JSON.stringify(vault.nonce) + " + JSON.stringify({ t: 'sw-done', seq: " + seq + " }));"
            + " })(); true";
    }

    function scheduleDiscardSiteTabs(job) {
        if (!job || job.swDone || job.swDispatched)
            return;
        job.swDispatched = true;
        swUnregisterPoll.stop();
        const expectedSeq = job.seq;
        Qt.callLater(function() {
            if (siteClear && siteClear.seq === expectedSeq && !siteClear.swDone)
                discardSiteTabs();
        });
    }

    function pollSiteWorkers() {
        const job = siteClear;
        if (!job || job.swDone || job.swDispatched)
            return;
        if (job.waiting.length === 0 || Date.now() - job.started > 3000) {
            scheduleDiscardSiteTabs(job);
            return;
        }
        for (const view of job.waiting.slice()) {
            if (!view || view.unregistering === undefined) {
                const idx = job.waiting.indexOf(view);
                if (idx >= 0)
                    job.waiting.splice(idx, 1);
                continue;
            }
            view.runJavaScript("self.__ndWorkersGone === true", WebEngineScript.ApplicationWorld, function(done) {
                if (siteClear !== job || job.swDone || job.swDispatched)
                    return;
                const at = job.waiting.indexOf(view);
                if (done && at >= 0) {
                    job.waiting.splice(at, 1);
                    if (job.waiting.length === 0)
                        scheduleDiscardSiteTabs(job);
                }
            });
        }
    }

    function discardSiteTabs() {
        const job = siteClear;
        if (!job || job.swDone)
            return;
        job.swDone = true;
        swUnregisterPoll.stop();
        for (const view of job.views) {
            if (!view || view.unregistering === undefined)
                continue;
            view.clearing = true;
            view.unregistering = false;
        }
        workerChannelTimeout.restart();
        sendToWorkerChannel(WorkerClear.release(job.workers));
        if (job.origins.length === 0) {
            job.storageDone = true;
            finishSiteClear();
            return;
        }
        const want = Math.min(6, Math.max(1, Math.ceil(job.origins.length / 4)));
        if (siteClearPoolCount > 0)
            siteClearPoolCount = 0;
        siteClearPoolCount = want;
    }

    function assignNextSiteClearOrigin(worker) {
        const job = siteClear;
        if (!job || !job.swDone || job.finishing || !worker)
            return;
        if (job.next >= job.origins.length) {
            if (job.inFlight === 0) {
                job.storageDone = true;
                finishSiteClear();
            }
            return;
        }
        const idx = job.next++;
        job.inFlight++;
        const token = "nd-cleared-" + job.seq + "-" + idx;
        worker.startOrigin(job.seq, token, siteClearScript.replace("TOKEN", token), job.origins[idx] + "/");
    }

    function onSiteClearWorkerDone(worker) {
        const job = siteClear;
        if (!job || !worker || worker.jobSeq !== job.seq)
            return;
        worker.stopWatchdog();
        if (job.inFlight > 0)
            job.inFlight--;
        assignNextSiteClearOrigin(worker);
    }

    function sendToWorkerChannel(messages) {
        if (messages.length > 0 && workerChannel.item)
            workerChannel.item.send(messages);
    }

    function onWorkerChannelReady() {
        const job = siteClear;
        if (job && job.workers && job.workers.phase === "new")
            sendToWorkerChannel(WorkerClear.begin(job.workers));
    }

    function onWorkerChannelMessage(text) {
        const job = siteClear;
        const msg = WorkerClear.parseConsole(vault.nonce, text);
        if (!job || !job.workers || !msg)
            return;
        sendToWorkerChannel(WorkerClear.receive(job.workers, msg));
        // Off the console callback's stack: finishing tears the inspector down.
        if (job.workers.verdict)
            Qt.callLater(finishSiteClear);
    }

    function onWorkerChannelTimeout() {
        const job = siteClear;
        if (!job || !job.workers || job.workers.verdict)
            return;
        WorkerClear.fail(job.workers, "the inspector did not answer");
        finishSiteClear();
    }

    function finishSiteClear() {
        const job = siteClear;
        if (!job || job.finishing || !job.storageDone || !job.workers.verdict)
            return;
        job.finishing = true;
        workerChannelTimeout.stop();
        for (let k = 0; k < siteClearPool.count; ++k) {
            const w = siteClearPool.itemAt(k);
            if (w && w.stopWatchdog)
                w.stopWatchdog();
        }
        const cookies = siteData.clearSite(job.site);
        const allowed = adBlocker.httpAllowedHosts();
        for (let i = 0; i < allowed.length; ++i)
            if (siteData.inSite(allowed[i], job.site))
                adBlocker.forgetHttp(allowed[i]);
        for (let j = 0; j < job.views.length; ++j) {
            const view = job.views[j];
            // A tab closed meanwhile is already gone.
            if (!view || view.clearing === undefined)
                continue;
            view.discarded = true;
            view.clearing = false;
        }
        siteClear = null;
        if (windows.siteClearOwner === appWindow)
            windows.siteClearOwner = null;
        // Defer tearing down the Repeater pool until after the triggering onTitleChanged unwinds.
        Qt.callLater(function() {
            if (!siteClear) {
                siteClearPoolCount = 0;
                if (workerChannel.item)
                    workerChannel.item.detach();
                workerChannel.active = false;
            }
        });
        const verdict = job.workers.verdict;
        let workerNote = "";
        if (verdict.left.length > 0)
            workerNote = " " + verdict.left.length + (verdict.left.length === 1 ? " service worker of the site is" : " service workers of the site are")
                + " still registered.";
        else if (!verdict.ok)
            workerNote = " Service workers could not be checked: only those of the site's loaded tabs were removed.";
        showUndo("Cleared " + job.site + ": " + cookies + (cookies === 1 ? " cookie" : " cookies")
                 + " and the storage of " + job.origins.length + (job.origins.length === 1 ? " origin." : " origins.")
                 + workerNote, null);
    }
    // qmllint enable missing-property

    // The empty icon stops the page asking the site for /favicon.ico (with its cookies).
    readonly property string siteClearScript: "<!doctype html><title></title><link rel=icon href='data:,'><script>(async () => {"
        + "try { localStorage.clear(); } catch (e) {}"
        + "await Promise.allSettled(["
        + "(async () => { for (const k of await caches.keys()) await caches.delete(k); })(),"
        + "(async () => { const dbs = await indexedDB.databases(); await Promise.allSettled(dbs.map(d => new Promise(done => {"
        + " const q = indexedDB.deleteDatabase(d.name); q.onsuccess = q.onerror = q.onblocked = done; }))); })(),"
        + "(async () => { const root = await navigator.storage.getDirectory();"
        + " for await (const name of root.keys()) await root.removeEntry(name, { recursive: true }); })()"
        + "]);"
        + "document.title = 'TOKEN'; })();</script>"

    function showUndo(message, action) {
        undoAction = action;
        toastText.text = message;
        toast.visible = true;
        toastTimer.restart();
    }

    function runUndo() {
        var action = undoAction;
        undoAction = null;
        toast.visible = false;
        if (action)
            action();
    }

    // Lives here and not in the bookmark chip: removing the bookmark destroys the chip, and
    // code in the chip stops there, before the Undo toast.
    function removeBookmarkWithUndo(url) {
        if (backend.privateSession) {
            backend.notice("Bookmarks cannot be changed in a private window");
            return;
        }
        backend.removeBookmark(url);
        showUndo("Bookmark deleted", function () { backend.undoRemoveBookmark(); });
        Qt.callLater(focusPage);
    }

    function clearHistoryWithUndo() {
        backend.clearHistory();
        refreshHistory();
        showUndo("History cleared", function () { undoHistoryClear(); });
    }

    function undoHistoryClear() {
        backend.undoClearHistory();
        refreshHistory();
    }

    function nextMruStamp() {
        const now = Date.now();
        mruClock = now > mruClock ? now : mruClock + 1;
        return mruClock;
    }

    function restoredTabTitle(url) {
        if (!url || url === backend.homeUrl)
            return "nodaysidle";
        const parts = backend.splitUrl(url);
        return (parts && parts.host && parts.host.length > 0) ? parts.host : url;
    }

    Component.onCompleted: {
        // The last session comes back even when the browser was started by a link from
        // another app; the link opens after it, in front. Non-active restored tabs stay
        // deferred/discarded until first shown so startup avoids loading N pages at once.
        const saved = initialTabs;
        const initial = launchUrls;
        let targetIndex = 0;
        if (saved.length > 0) {
            // The tab that was shown when the browser closed: the only restored tab known to be
            // used last. The others get no MRU stamp, so Ctrl+K never pre-selects one of them.
            const lastShown = Math.max(0, Math.min(saved.length - 1, initialIndex));
            targetIndex = initial.length > 0 ? saved.length + initial.length - 1 : lastShown;
            shiftingTabIndex = true;
            currentTabIndex = targetIndex;
            for (let j = 0; j < saved.length; ++j) {
                const u = saved[j] || backend.homeUrl;
                const defer = j !== targetIndex;
                tabsModel.append({
                    title: defer ? restoredTabTitle(u) : "New Tab",
                    url: u,
                    loading: false,
                    icon: "",
                    audible: false,
                    muted: false,
                    unloaded: defer,
                    lastActiveAt: j === lastShown ? nextMruStamp() : 0
                });
            }
            for (let i = 0; i < initial.length; ++i) {
                const u = initial[i] || backend.homeUrl;
                tabsModel.append({
                    title: "New Tab",
                    url: u,
                    loading: false,
                    icon: "",
                    audible: false,
                    muted: false,
                    unloaded: false,
                    lastActiveAt: nextMruStamp()
                });
            }
            if (targetIndex >= 0 && targetIndex < tabsModel.count)
                tabsModel.setProperty(targetIndex, "lastActiveAt", nextMruStamp());
            shiftingTabIndex = false;
            refreshActiveView();
            tabsList.positionViewAtIndex(currentTabIndex, ListView.Contain);
            if (tabsModel.get(currentTabIndex).url === backend.homeUrl) {
                urlInput.selectAll();
                urlInput.forceActiveFocus();
            } else {
                Qt.callLater(focusPage);
            }
        } else {
            for (let i = 0; i < initial.length; ++i)
                newTab(initial[i]);
            if (tabsModel.count === 0)
                newTab(backend.homeUrl);
        }
        restoringSession = false;
    }

    function persistSession() {
        if (!restoringSession)
            windows.save();
    }

    function sessionState() {
        if (restoringSession)
            return {};
        var urls = [];
        for (let i = 0; i < tabsModel.count; ++i)
            urls.push(tabsModel.get(i).url);
        return { urls: urls, index: currentTabIndex, width: appWindow.width, height: appWindow.height };
    }

    function tabCount() {
        return tabsModel.count;
    }

    function selectTabByOrigin(origin) {
        const targetOrigin = String(origin || "");
        if (targetOrigin.length === 0)
            return false;
        for (let i = 0; i < tabsModel.count; ++i) {
            const u = tabsModel.get(i).url || "";
            if (u.indexOf(targetOrigin) === 0
                    && (u.length === targetOrigin.length || u.charAt(targetOrigin.length) === "/"
                        || u.charAt(targetOrigin.length) === "?" || u.charAt(targetOrigin.length) === "#")) {
                currentTabIndex = i;
                return true;
            }
        }
        return false;
    }

    function takeActiveDownloads() {
        const moving = downloads.filter(function (d) {
            return d && d.req && (d.req.state === WebEngineDownloadRequest.DownloadRequested
                                  || d.req.state === WebEngineDownloadRequest.DownloadInProgress);
        });
        downloads = [];
        return moving;
    }

    function adoptDownloads(rows) {
        if (rows && rows.length > 0)
            downloads = downloads.concat(rows);
    }

    function releaseWindow() {
        if (pageFullScreen)
            exitPageFullScreen();
        if (hintsActive)
            closeHints(false);
        // qmllint disable missing-property
        for (let i = 0; i < webViewRepeater.count; ++i) {
            const view = webViewRepeater.itemAt(i);
            if (view && view.permissionRequest) {
                view.permissionRequest.deny();
                view.permissionRequest.reset();
                view.permissionRequest = null;
            }
            closeDevToolsForView(view);
        }
        // qmllint enable missing-property
        pendingLogin = null;
        accountChoices = null;
    }

    function requestQuit() {
        quitTabCount = windows.tabCount();
        if (quitTabCount > 3) {
            quitPromptVisible = true;
            quitCancel.forceActiveFocus();
            return;
        }
        windows.quit();
    }

    Connections {
        target: webViewRepeater
        function onItemAdded() { refreshActiveView(); }
        function onItemRemoved() { Qt.callLater(refreshActiveView); }
    }

    function newTab(url) {
        if (!url || url.length === 0)
            url = backend.homeUrl;
        tabsModel.append({
            title: "New Tab",
            url: url,
            loading: false,
            icon: "",
            audible: false,
            muted: false,
            unloaded: false,
            lastActiveAt: nextMruStamp()
        });
        currentTabIndex = tabsModel.count - 1;
        // Ctrl+T and the + button land on the start page; the keyboard should be able to
        // type an address straight away instead of being trapped in the page.
        if (url === backend.homeUrl) {
            urlInput.selectAll();
            urlInput.forceActiveFocus();
        }
    }

    function newTabBackground(url) {
        if (!url || url.length === 0)
            url = backend.homeUrl;
        tabsModel.append({
            title: "New Tab",
            url: url,
            loading: false,
            icon: "",
            audible: false,
            muted: false,
            unloaded: false,
            lastActiveAt: 0
        });
        sessionSaveTimer.restart();
    }

    function unloadTab(index) {
        if (index < 0 || index >= tabsModel.count || index === currentTabIndex)
            return;
        var view = webViewRepeater.itemAt(index);
        if (!view)
            return;
        // qmllint disable missing-property
        view.discarded = true;
        // qmllint enable missing-property
        tabsModel.setProperty(index, "unloaded", true);
        tabsModel.setProperty(index, "audible", false);
    }

    function duplicateTab(index) {
        if (index < 0 || index >= tabsModel.count)
            return;
        newTab(tabsModel.get(index).url);
    }

    function toggleTabMute(index) {
        var view = webViewRepeater.itemAt(index);
        // qmllint disable missing-property
        if (view)
            view.audioMuted = !view.audioMuted;
        // qmllint enable missing-property
    }

    function closeOtherTabs(keepIndex) {
        if (keepIndex < 0 || keepIndex >= tabsModel.count)
            return;
        for (let i = tabsModel.count - 1; i >= 0; --i) {
            if (i !== keepIndex)
                closeTab(i);
        }
    }

    function closeTabsToRight(fromIndex) {
        if (fromIndex < 0 || fromIndex >= tabsModel.count - 1)
            return;
        for (let i = tabsModel.count - 1; i > fromIndex; --i)
            closeTab(i);
    }

    function jumpToTab(target) {
        if (tabsModel.count === 0)
            return;
        currentTabIndex = target < 0 ? tabsModel.count - 1 : Math.min(target, tabsModel.count - 1);
    }

    // Opens a window.open request in a real tab, so window.opener, postMessage and POST
    // bodies survive. The Repeater builds the tab's view inside append(), and the request
    // lives only as long as this signal handler: it must be answered here, not later.
    function openRequestInTab(request, inBackground, opener) {
        var newIndex = tabsModel.count;
        tabsModel.append({
            title: "New Tab",
            url: "about:blank",
            loading: false,
            icon: "",
            audible: false,
            muted: false,
            unloaded: false,
            lastActiveAt: inBackground ? 0 : nextMruStamp()
        });
        var view = webViewRepeater.itemAt(newIndex);
        if (!view) {
            // Should not happen (the Repeater builds the view inside append): do not leave an empty tab.
            console.warn("nodaysidle: no view for a new-window request; dropped");
            tabsModel.remove(newIndex);
            return;
        }
        request.openIn(view);
        if (!inBackground)
            currentTabIndex = newIndex;
    }

    function closeTab(index) {
        if (index < 0 || index >= tabsModel.count)
            return;
        // A tab that goes away must not leave a live permission request behind.
        var closing = webViewRepeater.itemAt(index);
        // itemAt() is typed QQuickItem, so the lint can't see the delegate's own property.
        // qmllint disable missing-property
        if (closing && closing.permissionRequest) {
            closing.permissionRequest.deny();
            closing.permissionRequest.reset();
            closing.permissionRequest = null;
        }
        closeDevToolsForView(closing);
        // qmllint enable missing-property
        if (accountChoices && accountChoices.view === closing)
            accountChoices = null;
        if (pendingLogin && pendingLogin.view === closing)
            pendingLogin = null;
        if (hintsView === closing) {
            hintsView = null;
            closeHints(false);
        }
        if (pageContextMenu.targetView === closing) {
            pageContextMenu.close();
            pageContextMenu.targetView = null;
        }
        if (tabContextMenu.visible) {
            tabContextMenu.close();
            tabContextMenu.tabIndex = -1;
        }
        const closedUrl = tabsModel.get(index).url;
        if (closedUrl !== backend.homeUrl)
            closedTabs = closedTabs.concat([closedUrl]).slice(-20);
        const closingActive = index === currentTabIndex;
        const wasBefore = index < currentTabIndex;
        if (closingActive) {
            if (pageFullScreen)
                exitPageFullScreen();
            // The next tab takes this index without currentTabIndex changing: the address
            // field must not keep showing (or editing) the closed tab's address.
            if (urlInput.activeFocus) {
                suggestions = [];
                suggestIndex = -1;
                urlInput.focus = false;
            }
        }
        tabsModel.remove(index);
        if (tabsModel.count === 0) {
            newTab(backend.homeUrl);
        } else if (currentTabIndex >= tabsModel.count) {
            currentTabIndex = tabsModel.count - 1;
        } else if (wasBefore) {
            shiftingTabIndex = true;
            currentTabIndex = currentTabIndex - 1;
            shiftingTabIndex = false;
        } else {
            if (closingActive && currentTabIndex >= 0 && currentTabIndex < tabsModel.count)
                tabsModel.setProperty(currentTabIndex, "lastActiveAt", nextMruStamp());
            Qt.callLater(refreshActiveView);
        }
        sessionSaveTimer.restart();
        Qt.callLater(focusPage);
    }

    function currentView() {
        return webViewRepeater.itemAt(currentTabIndex);
    }

    // Gives the keyboard back to the page, so Space and the arrow keys scroll again. Call it
    // through Qt.callLater once a tab, panel or prompt has gone. A text field that is still
    // on screen and being typed in keeps the keyboard; the field of a panel that just closed
    // is still the focus item but no longer visible, and does not.
    function focusPage() {
        // Link hints hold the keyboard; a focusPage queued before they started must not take it.
        if (hintsActive || hintsDraining)
            return;
        var held = appWindow.activeFocusItem;
        var inSettings = false;
        for (let node = held; node; node = node.parent) {
            if (node === settingsPanel) {
                inSettings = true;
                break;
            }
        }
        if (quitPromptVisible || shortcutsOverlay.visible || (held && held.visible && (held instanceof TextInput || held instanceof TextEdit || inSettings)))
            return;
        var v = currentView();
        if (!v)
            return;
        // qmllint disable missing-property
        if (v.crashed)
            crashOverlay.forceActiveFocus();
        else
            v.forceActiveFocus();
        // qmllint enable missing-property
    }

    function refreshActiveView() {
        activeView = currentView();
        syncUrlField();
    }

    function syncUrlField() {
        if (urlInput.activeFocus)
            return;
        var v = activeView;
        var u = v ? v.url.toString() : "";
        if (u.length === 0 && currentTabIndex >= 0 && currentTabIndex < tabsModel.count)
            u = tabsModel.get(currentTabIndex).url || "";
        urlInput.text = (u === backend.homeUrl || u === "about:blank") ? "" : u;
    }

    function applyHomeTheme(view) {
        if (!view || view.url.toString() !== backend.homeUrl)
            return;
        view.runJavaScript("(function(s){" +
            "s.setProperty('--bg','" + theme.background + "');" +
            "s.setProperty('--surface','" + theme.surface + "');" +
            "s.setProperty('--line','" + theme.line + "');" +
            "s.setProperty('--strong','" + theme.textStrong + "');" +
            "s.setProperty('--muted','" + theme.mutedText + "');" +
            "s.setProperty('--accent','" + theme.accent + "');" +
            "s.setProperty('--link','" + theme.linkText + "');" +
            "})(document.documentElement.style)");
    }

    Connections {
        target: theme
        function onChanged() {
            for (let i = 0; i < webViewRepeater.count; ++i)
                applyHomeTheme(webViewRepeater.itemAt(i));
        }
    }

    // The profile reports every download; the shelf below asks before anything is saved.
    Connections {
        target: appProfile
        function onDownloadRequested(download) { requestDownload(download); }
    }

    function refreshHistory() {
        historyItems = backend.searchHistory(historySearch.text, 200);
    }

    // The side panels share one place: opening one closes the others.
    function showOnlyPanel(name) {
        historyVisible = name === "history";
        passwordsVisible = name === "passwords";
        settingsVisible = name === "settings";
        scamVisible = name === "scam";
        askVisible = name === "ask";
    }

    function togglePasswords() {
        // A private window can fill saved logins but not change them.
        if (backend.privateSession && !passwordsVisible) {
            backend.notice("Passwords are managed in a normal window; here they can only be filled");
            return;
        }
        showOnlyPanel(passwordsVisible ? "" : "passwords");
        if (passwordsVisible)
            passwordsPanel.open();
    }

    function toggleSettings() {
        showOnlyPanel(settingsVisible ? "" : "settings");
        if (settingsVisible)
            settingsPanel.open();
    }

    function toggleScam() {
        showOnlyPanel(scamVisible ? "" : "scam");
    }

    function loginMessage(view, message, isPopup) {
        if (!message.startsWith(vault.nonce))
            return;
        var m;
        try { m = JSON.parse(message.slice(vault.nonce.length)); } catch (e) { return; }
        // The hints script: the page removed its overlay twice, so hints are off and the
        // keyboard goes back. Only for the session that started it (its seq).
        if (m && m.t === "hints") {
            if (hintsActive && view === hintsView && m.seq === hintsSeq) {
                closeHints(true);
                backend.notice("This page removed the link hints");
            }
            return;
        }
        // F07 site clear: service worker unregistration finished on this tab.
        // Defer discardSiteTabs() off AddMessageToConsole's stack: switching lifecycleState
        // to Discarded synchronously destroys WebContents while its console callback is live.
        if (m && m.t === "sw-done") {
            const owner = windows.siteClearOwner || appWindow;
            if (owner && owner.siteWorkersDone)
                owner.siteWorkersDone(view, m.seq);
            return;
        }
        var pageUrl = view.url.toString();
        // An offer handed over from a sign-in popup that closed itself belongs to no page:
        // only an answer, a newer login or closing its tab ends it.
        var mine = pendingLogin !== null && pendingLogin.view === view && !pendingLogin.fromPopup;
        // While a tab loads another site, view.url already names the destination but the old
        // page still runs. Its fill and save requests are dropped unless the document that
        // sent them (m.o, its own location.origin) is the site the tab shows.
        if ((m.t === "need" || m.t === "save-masked") && (typeof m.o !== "string" || !vault.sameOrigin(m.o, pageUrl)))
            return;
        if (m.t === "need") {
            let js = vault.fillScript(m.o, m.user, !m.pw);
            if (js) {
                accountChoices = null;
                view.runJavaScript(js, WebEngineScript.ApplicationWorld);
            } else {
                let accounts = vault.accountsFor(pageUrl);
                if (accounts.length > 1 && (view === activeView || isPopup === true))
                    accountChoices = { view: view, origin: m.o, pw: !!m.pw, accounts: accounts, isPopup: isPopup === true };
            }
        } else if (m.t === "save-masked") {
            // A private window never offers to save a login.
            if (backend.privateSession)
                return;
            if (typeof m.s !== "string" || typeof m.d !== "string")
                return;
            const raw = vault.unmaskPayload(m.s, m.d);
            if (!raw || raw.length === 0)
                return;
            let p;
            try { p = JSON.parse(raw); } catch (e) { return; }
            if (!p || typeof p.pass !== "string" || p.pass.length === 0)
                return;
            const user = typeof p.user === "string" ? p.user : "";
            let state = vault.offerState(pageUrl, user, p.pass);
            if (state === "new" || state === "update") {
                pendingLogin = {
                    view: view,
                    url: pageUrl,
                    user: user,
                    pass: p.pass,
                    state: state,
                    ready: false,
                    navigated: false
                };
            } else if (mine) {
                pendingLogin = null;
            }
        } else if (mine && m.t === "gone") {
            pendingLogin = Object.assign({}, pendingLogin, { ready: true });
        } else if (mine && m.t === "stuck") {
            pendingLogin = null;
        } else if (mine && m.t === "forms" && (pendingLogin.navigated || pageUrl !== pendingLogin.url)) {
            // A page that still asks for a password after the submit means the sign-in failed.
            pendingLogin = m.pw ? null : Object.assign({}, pendingLogin, { ready: true });
        }
    }

    function pickAccount(id) {
        if (!accountChoices)
            return;
        let js = vault.fillScriptForId(id, accountChoices.origin, !accountChoices.pw);
        if (js && accountChoices.view)
            accountChoices.view.runJavaScript(js, WebEngineScript.ApplicationWorld);
        accountChoices = null;
    }

    // The site the login would be saved for: the host for https, the whole origin otherwise.
    function loginOfferOrigin(url) {
        const m = /^([a-z][a-z0-9+.-]*):\/\/([^\/?#]*)/i.exec(url || "");
        if (!m)
            return SafeText.cleanLabel(url);
        const scheme = m[1].toLowerCase();
        const host = m[2].replace(/^[^@]*@/, "");
        return SafeText.cleanLabel(scheme === "https" ? host : scheme + "://" + host);
    }

    function loginOfferText(p) {
        if (!p)
            return "";
        const user = SafeText.cleanLabel(p.user);
        return (p.state === "update" ? "Update the saved password for " : "Save the password for ")
            + (user.length > 0 ? user + " on " : "") + loginOfferOrigin(p.url)
            + (p.fromPopup ? ", from the sign-in window that closed" : "") + "?";
    }

    // A sign-in popup that submits and closes itself at once: the login it reported goes to the
    // tab that opened the popup (or the shown tab, if that one is gone) as an offer for the
    // popup's own origin. It is only an offer; nothing is saved or filled until it is answered.
    function handOffPopupLogin(popupView, openerView) {
        if (!pendingLogin || pendingLogin.view !== popupView)
            return;
        let target = null;
        for (let i = 0; i < tabsModel.count && !target; ++i) {
            if (openerView && webViewRepeater.itemAt(i) === openerView)
                target = openerView;
        }
        if (!target)
            target = activeView;
        pendingLogin = target
            ? Object.assign({}, pendingLogin, { view: target, ready: true, fromPopup: true })
            : null;
    }

    function answerLogin(action) {
        if (!pendingLogin)
            return;
        if (action === "save") {
            backend.notice(vault.save(pendingLogin.url, pendingLogin.user, pendingLogin.pass)
                           ? "Password saved" : "Could not save the password: " + (vault.problem || "the vault file could not be written"));
        } else if (action === "never") {
            vault.never(pendingLogin.url);
        }
        pendingLogin = null;
    }

    function openHistory(index, inNewTab) {
        if (index < 0 || index >= historyItems.length)
            return;
        var url = historyItems[index].url;
        if (inNewTab) {
            newTab(url);
            return;
        }
        var v = currentView();
        if (v) {
            v.url = url;
            v.forceActiveFocus();
        }
        historyVisible = false;
    }

    function toggleHistory() {
        showOnlyPanel(historyVisible ? "" : "history");
        if (historyVisible) {
            historySearch.text = "";
            refreshHistory();
            historySearch.forceActiveFocus();
        }
    }

    function cancelScamCheck() {
        scamSeq++;
        scamBusy = false;
        scamWatchdog.stop();
        backend.cancelScam();
    }

    function runScamCheck() {
        var v = activeView;
        if (scamBusy || !backend.hasJevKey || !v)
            return;
        var seq = ++scamSeq;
        scamBusy = true;
        scamScores = null;
        scamOutput.text = "Sending this page's text to TypeSafe…\n";
        scamWatchdog.restart();
        var title = v.title;
        var pageUrl = v.url.toString();
        v.runJavaScript("document.body ? document.body.innerText : ''", WebEngineScript.ApplicationWorld, function(res) {
            if (seq !== scamSeq || !scamBusy)
                return;
            // The tab went to another page while its text was read: that text is not this page's.
            if (v.url.toString() !== pageUrl) {
                cancelScamCheck();
                scamOutput.text += "\nThe page changed before it was read. Run the check again.\n";
                return;
            }
            backend.checkScam(title, pageUrl, res || "");
        });
    }

    function toggleAsk() {
        showOnlyPanel(askVisible ? "" : "ask");
        if (askVisible) {
            if (backend.hasDeepSeekKey)
                askInput.forceActiveFocus();
        }
    }

    function resetAskConversation() {
        askSeq++;
        var wasBusy = askBusy;
        askBusy = false;
        askPending = "";
        askMessages = [];
        askUrl = "";
        askTurnsModel.clear();
        if (wasBusy)
            backend.cancelAsk();
    }

    // Ends the current answer, keeping what streamed in so far (or dropping the question if
    // nothing did).
    function finishAsk() {
        if (!askBusy)
            return;
        if (askPending.length > 0) {
            let next = askMessages.slice();
            next.push({ role: "assistant", content: askPending });
            askMessages = next;
        } else {
            if (askMessages.length > 0 && askMessages[askMessages.length - 1].role === "user")
                askMessages = askMessages.slice(0, -1);
            if (askTurnsModel.count > 0 && askTurnsModel.get(askTurnsModel.count - 1).role === "assistant" &&
                askTurnsModel.get(askTurnsModel.count - 1).content === "…") {
                askTurnsModel.remove(askTurnsModel.count - 1);
            }
        }
        askPending = "";
        askBusy = false;
    }

    // Stop works while the page is still being read too, before any request exists.
    function stopAsk() {
        askSeq++;
        finishAsk();
        backend.cancelAsk();
    }

    function askAboutSelection() {
        var v = activeView;
        if (askBusy || !backend.hasDeepSeekKey || !v)
            return;
        var seq = askSeq;
        var pageUrl = v.url.toString();
        v.runJavaScript("window.getSelection ? window.getSelection().toString().trim() : ''", WebEngineScript.ApplicationWorld, function(sel) {
            // A selection from a tab or page that is no longer the one on screen is not asked about.
            if (seq !== askSeq || askBusy || activeView !== v || v.url.toString() !== pageUrl)
                return;
            if (!sel || sel.length === 0) {
                backend.notice("Select some text on the page first");
                return;
            }
            var snippet = sel.length > 4000 ? sel.slice(0, 4000) + "…" : sel;
            askAboutPage("Explain this selected text from the page:\n\n" + snippet);
        });
    }

    function askAboutPage(question) {
        var q = (question || "").trim();
        var v = activeView;
        if (q.length === 0 || askBusy || !backend.hasDeepSeekKey || !v)
            return false;
        var currentUrl = v.url.toString();
        if (currentUrl !== askUrl) {
            resetAskConversation();
            askUrl = currentUrl;
        }
        var next = askMessages.slice();
        next.push({ role: "user", content: q });
        askMessages = next;
        askPending = "";
        askTurnsModel.append({ role: "user", content: q });
        askTurnsModel.append({ role: "assistant", content: "…" });
        askList.positionViewAtEnd();
        askBusy = true;
        var seq = ++askSeq;
        var title = v.title;
        v.runJavaScript("document.body ? document.body.innerText : ''", WebEngineScript.ApplicationWorld, function(res) {
            if (seq !== askSeq || !askBusy)
                return;
            if (activeView !== v || v.url.toString() !== currentUrl) {
                resetAskConversation();
                return;
            }
            backend.askPage(title, currentUrl, res || "", askMessages);
        });
        return true;
    }

    function isBookmarkableUrl(url) {
        const norm = (url || "").trim().toLowerCase();
        return norm.length > 0 && !norm.startsWith("qrc:") && !norm.startsWith("about:");
    }

    // Ctrl+D and the star. Says what happened, and a removal can be undone from the toast.
    function toggleCurrentBookmark() {
        var v = activeView;
        if (!v)
            return;
        var url = v.url.toString();
        if (!isBookmarkableUrl(url))
            return;
        if (backend.privateSession) {
            backend.notice("Bookmarks cannot be changed in a private window");
            return;
        }
        if (backend.isBookmarked(url)) {
            backend.removeBookmark(url);
            showUndo("Bookmark removed", function () { backend.undoRemoveBookmark(); });
            return;
        }
        backend.toggleBookmark(v.title, url);
        if (backend.isBookmarked(url))
            backend.notice("Bookmark added");
    }

    function reloadCrashedTab() {
        var v = activeView;
        if (!v)
            return;
        v.crashed = false;
        v.reload();
        Qt.callLater(focusPage);
    }

    function formatBytes(bytes) {
        if (!bytes || bytes <= 0)
            return "unknown size";
        if (bytes < 1024)
            return bytes + " B";
        if (bytes < 1024 * 1024)
            return (bytes / 1024).toFixed(1) + " KB";
        if (bytes < 1024 * 1024 * 1024)
            return (bytes / (1024 * 1024)).toFixed(1) + " MB";
        return (bytes / (1024 * 1024 * 1024)).toFixed(2) + " GB";
    }

    // Nothing is written to disk until Save: a page cannot drop files on its own.
    function requestDownload(download) {
        const owner = download.view ? windows.windowOf(download.view) : windows.lastUsed;
        if (owner && owner !== appWindow)
            return;
        downloads = downloads.concat([{ req: download, origin: download.url.toString() }]);
    }

    function acceptDownload(item) {
        item.req.downloadDirectory = backend.downloadDir();
        item.req.accept();
    }

    function dismissDownload(item) {
        if (item && item.req && (item.req.state === WebEngineDownloadRequest.DownloadRequested ||
                                 item.req.state === WebEngineDownloadRequest.DownloadInProgress)) {
            item.req.cancel();
        } else if (item && item.req && item.req.state === WebEngineDownloadRequest.DownloadInterrupted) {
            // QtWebEngine deletes the partial only when a running download is cancelled; a failed
            // one keeps its temp file ("<name>.download", or a renamed "<name> (N).download" when
            // a partial of that name already existed) in the folder for good. Find this download's
            // own temp file by name and received size, so two downloads of one name never delete
            // each other's, then remove it.
            const dir = item.req.downloadDirectory || backend.downloadDir();
            const partial = backend.partialDownloadFor(dir, item.req.downloadFileName, item.req.receivedBytes);
            item.req.cancel();
            if (partial.length > 0)
                backend.removePartialDownload(dir, partial);
        }
        // The Repeater hands its delegate a copy of the entry: compare the request, not the entry.
        downloads = downloads.filter(function (d) { return !item || d.req !== item.req; });
        if (downloads.length === 0)
            Qt.callLater(focusPage);
    }

    // Only an interrupted download that Chromium can still continue (isFinished false) is
    // retried, by resuming the same request. QtWebEngine's QML API has no way to start a URL
    // again as a download, and loading it in a tab would show the file instead of saving it,
    // so a download that cannot be continued keeps its failure on the shelf with Dismiss only.
    function canRetryDownload(req) {
        return !!req && req.state === WebEngineDownloadRequest.DownloadInterrupted && !req.isFinished;
    }

    // The reason is shown only when it is one QtWebEngine knows. For a Chromium reason outside
    // its list (a server that cut the body short, say) QtWebEngine's text is wrong: such a
    // download read "canceled by the user", which nobody did.
    function downloadFailureReason(req) {
        if (!req || !req.interruptReasonString)
            return "";
        const R = WebEngineDownloadRequest;
        const known = [R.FileFailed, R.FileAccessDenied, R.FileNoSpace, R.FileNameTooLong, R.FileTooLarge,
                       R.FileVirusInfected, R.FileTransientError, R.FileBlocked, R.FileSecurityCheckFailed,
                       R.FileTooShort, R.FileHashMismatch, R.NetworkFailed, R.NetworkTimeout,
                       R.NetworkDisconnected, R.NetworkServerDown, R.NetworkInvalidRequest, R.ServerFailed,
                       R.ServerBadContent, R.ServerUnauthorized, R.ServerCertProblem, R.ServerForbidden,
                       R.ServerUnreachable];
        if (known.indexOf(req.interruptReason) < 0 || /cancel/i.test(req.interruptReasonString))
            return "";
        return "  ·  " + req.interruptReasonString;
    }

    function retryDownload(item) {
        if (item && canRetryDownload(item.req))
            item.req.resume();
    }

    function copyCurrentCleanUrl() {
        var v = activeView;
        if (!v)
            return;
        var u = v.url.toString();
        if (!u || u === "about:blank" || u === backend.homeUrl)
            return;
        backend.copyText(backend.cleanUrl(u));
        backend.notice("Clean link copied");
    }

    function canViewSource(url) {
        return /^https?:\/\//i.test(url) || /^file:\/\//i.test(url);
    }

    function viewPageSource(view) {
        var v = view || activeView;
        if (!v)
            return;
        var u = v.url.toString();
        if (!canViewSource(u))
            return;
        newTab("view-source:" + u);
    }

    function printPage() {
        var v = activeView;
        if (v) v.printToPdf(backend.pdfPath(v.title));
    }

    function reopenTab() {
        if (closedTabs.length === 0)
            return;
        newTab(closedTabs[closedTabs.length - 1]);
        closedTabs = closedTabs.slice(0, -1);
    }

    // Zoom belongs to the site: every open tab on the host follows, and the next visit opens
    // at it. Pages with no host (start page, files) zoom on their own and forget it.
    function zoomBy(step) {
        var v = activeView;
        if (!v) return;
        const next = step === 0 ? 1.0 : Math.round(Math.max(0.25, Math.min(5.0, v.zoomFactor + step)) * 100) / 100;
        const url = v.url.toString();
        const host = prefs.zoomHost(url);
        const kept = prefs.setZoomFor(url, next);
        v.zoomFactor = kept;
        if (!host)
            return;
        // qmllint disable missing-property
        for (let i = 0; i < webViewRepeater.count; ++i) {
            const other = webViewRepeater.itemAt(i);
            if (other && other !== v && prefs.zoomHost(other.url.toString()) === host)
                other.zoomFactor = kept;
        }
        // qmllint enable missing-property
        const allRoots = windows.roots;
        for (let r = 0; r < allRoots.length; ++r) {
            const w = allRoots[r];
            if (w && w !== appWindow && w.applyZoomToHost)
                w.applyZoomToHost(host, kept);
        }
    }

    function applyZoomToHost(host, factor) {
        // qmllint disable missing-property
        for (let i = 0; i < webViewRepeater.count; ++i) {
            const v = webViewRepeater.itemAt(i);
            if (v && prefs.zoomHost(v.url.toString()) === host)
                v.zoomFactor = factor;
        }
        // qmllint enable missing-property
    }

    // Chromium keeps a tab's zoom across navigations, so a stored zoom is put back, or the
    // last site's taken off, whenever the tab commits to a new address.
    function applySiteZoom(view) {
        const z = prefs.zoomFor(view.url.toString());
        if (Math.abs(view.zoomFactor - z) > 0.001)
            view.zoomFactor = z;
    }

    function runFind(backwards) {
        var v = activeView;
        if (!v) return;
        if (findInput.text.length === 0) {
            v.findText("");
            findStatus = "";
            return;
        }
        var flags = (backwards ? WebEngineView.FindBackward : 0)
            | (findCaseSensitive ? WebEngineView.FindCaseSensitively : 0);
        v.findText(findInput.text, flags);
    }

    function openFind() {
        findVisible = true;
        findInput.forceActiveFocus();
        findInput.selectAll();
        if (findInput.text.length > 0)
            runFind(false);
    }

    function closeFind() {
        findVisible = false;
        findStatus = "";
        // Highlights stay on every tab that was searched, not only this one.
        // qmllint disable missing-property
        for (let i = 0; i < webViewRepeater.count; ++i) {
            const view = webViewRepeater.itemAt(i);
            if (view)
                view.findText("");
        }
        // qmllint enable missing-property
        var v = activeView;
        if (v) v.forceActiveFocus();
    }

    // Same scheme rule as the link context menu: a web page cannot open file: or internal
    // addresses in a browser-created tab, and javascript: never opens a new tab.
    function canOpenHintUrl(url, pageUrl) {
        if (!url || url.length === 0)
            return false;
        if (/^https?:\/\//i.test(url))
            return true;
        if (/^file:\/\//i.test(url) && pageUrl.startsWith("file://"))
            return true;
        return false;
    }

    function startHints(mode) {
        if (quitPromptVisible || tabSwitcher.visible || shortcutsOverlay.visible || activeMenu !== null)
            return;
        var v = activeView;
        if (!v || v.crashed)
            return;
        if (siteInfoPopup.visible)
            siteInfoPopup.close();
        if (hintsActive && hintsView === v && hintsMode === mode) {
            // The F or Y of this Alt+F / Alt+Shift+F / Alt+Y is still down: its release must not reach the page.
            closeHints(true, mode === "yank" ? Qt.Key_Y : Qt.Key_F);
            return;
        }
        // Switching mode (Alt+F, then Alt+Shift+F or Alt+Y) or starting again while the last hints
        // wait for a key's release: the keyboard stays with the catcher, the page is never focused
        // in between (a queued focusPage would take it and cancel the new hints).
        if (hintsActive)
            resetHints(true);
        endHintDrain(false);
        var seq = ++hintsSeq;
        hintsView = v;
        hintsMode = mode;
        hintsReady = false;
        hintsCount = 0;
        hintsPrefix = "";
        hintsPendingKeys = [];
        hintKeyCatcher.forceActiveFocus();
        if (!hintKeyCatcher.activeFocus) {
            hintsView = null;
            return;
        }
        hintsActive = true;
        // The nonce and seq come back on the console channel if the page takes the overlay away.
        // hints.js is pre-injected via pageScripts; fall back to inline injection if needed.
        var opts = JSON.stringify({ mode: mode, nonce: vault.nonce, seq: seq });
        var fastScript = "typeof window.__ndHints !== 'undefined' ? window.__ndHints.start(" + opts + ") : { needInject: true };";
        v.runJavaScript(fastScript, WebEngineScript.ApplicationWorld, function(res) {
            if (seq !== hintsSeq || !hintsActive || hintsView !== v)
                return;
            if (res && res.needInject) {
                const fallbackScript = "if (!window.__ndHints) {\n" + hintsSource + "\n}\nwindow.__ndHints.start(" + opts + ");";
                v.runJavaScript(fallbackScript, WebEngineScript.ApplicationWorld, function(res2) {
                    onHintsStarted(seq, v, res2);
                });
                return;
            }
            onHintsStarted(seq, v, res);
        });
    }

    function onHintsStarted(seq, v, res) {
        if (seq !== hintsSeq || !hintsActive || hintsView !== v)
            return;
        if (!res || !res.count) {
            closeHints(true);
            backend.notice("No clickable elements in view");
            return;
        }
        hintsReady = true;
        hintsCount = res.count;
        var queued = hintsPendingKeys;
        hintsPendingKeys = [];
        for (let i = 0; i < queued.length; ++i) {
            if (!hintsActive || seq !== hintsSeq)
                break;
            const item = queued[i];
            if (item === "BACKSPACE")
                hintBackspace();
            else if (item === "ENTER")
                hintConfirm();
            else
                hintKey(item);
        }
    }

    function hintKey(ch) {
        if (!hintsActive || !hintsView || hintsChosen)
            return;
        if (!hintsReady) {
            hintsPendingKeys = hintsPendingKeys.concat([ch]);
            return;
        }
        var seq = hintsSeq;
        var v = hintsView;
        v.runJavaScript("window.__ndHints ? window.__ndHints.key(" + JSON.stringify(ch) + ") : null",
                        WebEngineScript.ApplicationWorld, function(res) {
            handleHintResult(seq, v, res);
        });
    }

    function hintBackspace() {
        if (!hintsActive || !hintsView || hintsChosen)
            return;
        if (!hintsReady) {
            hintsPendingKeys = hintsPendingKeys.concat(["BACKSPACE"]);
            return;
        }
        var seq = hintsSeq;
        var v = hintsView;
        v.runJavaScript("window.__ndHints ? window.__ndHints.backspace() : null",
                        WebEngineScript.ApplicationWorld, function(res) {
            handleHintResult(seq, v, res);
        });
    }

    function hintConfirm() {
        if (!hintsActive || !hintsView || hintsChosen)
            return;
        if (!hintsReady) {
            hintsPendingKeys = hintsPendingKeys.concat(["ENTER"]);
            return;
        }
        var seq = hintsSeq;
        var v = hintsView;
        v.runJavaScript("window.__ndHints ? window.__ndHints.confirm() : null",
                        WebEngineScript.ApplicationWorld, function(res) {
            handleHintResult(seq, v, res);
        });
    }

    // Results of a letter, Backspace or Enter. A complete label is only chosen here; it is
    // committed (clicked, focused, opened) once every key held on the catcher is released, so no
    // key-up of the label letter or Enter reaches the page.
    function handleHintResult(seq, view, res) {
        if (seq !== hintsSeq || !hintsActive || hintsView !== view)
            return;
        if (!res || res.status === "inactive" || res.status === "ignored") {
            closeHints(true);
            return;
        }
        if (res.status === "busy")
            return;
        if (res.status === "filter") {
            hintsPrefix = res.typed || "";
            hintsCount = res.remaining || 0;
            return;
        }
        if (res.status === "chosen") {
            hintsChosen = true;
            hintsPendingKeys = [];
            if (Object.keys(hintsHeld).length === 0)
                commitHint();
            else
                hintReleaseTimer.restart();
        }
    }

    function commitHint() {
        if (!hintsActive || !hintsChosen || !hintsView || hintsCommitSeq === hintsSeq)
            return;
        hintReleaseTimer.stop();
        hintsCommitSeq = hintsSeq;
        var seq = hintsSeq;
        var v = hintsView;
        v.runJavaScript("window.__ndHints ? window.__ndHints.commit() : null",
                        WebEngineScript.ApplicationWorld, function(res) {
            finishHint(seq, v, res);
        });
    }

    function hintRefusal(reason) {
        if (reason === "covered")
            return "That link is covered";
        if (reason === "offscreen")
            return "That link is out of view";
        return "That link is gone";
    }

    function finishHint(seq, view, res) {
        if (seq !== hintsSeq || !hintsActive || hintsView !== view)
            return;
        var status = res ? res.status : "inactive";
        var pageUrl = view.url.toString();
        var targetUrl = (res && res.url) || "";
        var queuedReplay = hintsReplayQueue;
        // The page script cleared its overlay itself, or clears it once the click below arrives.
        resetHints(false);
        if (status === "openNewTab" && canOpenHintUrl(targetUrl, pageUrl)) {
            endHintDrain(false);
            newTab(targetUrl);
            return;
        }
        if (status === "yankUrl") {
            const contact = SafeText.contactFromLink(targetUrl);
            if (canOpenHintUrl(targetUrl, pageUrl)) {
                backend.copyText(backend.cleanUrl(targetUrl));
                backend.notice("Clean link copied");
            } else if (contact) {
                backend.copyText(contact.text);
                backend.notice(contact.kind === "email" ? "Email address copied" : "Phone number copied");
            } else {
                backend.notice("That link has no web address to copy");
            }
            drainThenFocusPage();
            return;
        }
        if (status === "noUrl") {
            backend.notice(res.reason === "scheme" ? "That link has no web address to copy" : "That element has no link");
            drainThenFocusPage();
            return;
        }
        if (status === "refused") {
            backend.notice(hintRefusal(res.reason));
            drainThenFocusPage();
            return;
        }
        if (status !== "activated" || view !== activeView) {
            if (!view.crashed)
                view.runJavaScript("if (window.__ndHints) window.__ndHints.clear();", WebEngineScript.ApplicationWorld);
            drainThenFocusPage();
            return;
        }
        const commitKind = res.kind === "point" ? "point" : "focus";
        if (commitKind === "point") {
            // Zoom scales CSS pixels to the view's own. Deliver the trusted click directly to the
            // page's input item without handing keyboard focus back until drainThenFocusPage() finishes.
            const sent = backend.clickAt(view, res.x * view.zoomFactor, res.y * view.zoomFactor);
            if (sent === "noinput") {
                view.runJavaScript("window.__ndHints && window.__ndHints.clickPending()", WebEngineScript.ApplicationWorld);
            } else if (sent !== "clicked") {
                view.runJavaScript("if (window.__ndHints) window.__ndHints.clear();", WebEngineScript.ApplicationWorld);
                backend.notice(hintRefusal("offscreen"));
                drainThenFocusPage();
                return;
            }
        } else if (Object.keys(hintsHeld).length === 0) {
            endHintDrain(false);
            view.forceActiveFocus();
            replayHintsQueue(view, commitKind, queuedReplay);
            return;
        }
        hintsReplayQueue = queuedReplay;
        hintsCommitKind = commitKind;
        hintsCommitView = view;
        drainThenFocusPage();
    }

    function replayHintsQueue(view, kind, queue) {
        if ((kind !== "focus" && kind !== "point") || !queue || queue.length === 0)
            return;
        if (!view || view !== activeView || view.crashed)
            return;
        for (let i = 0; i < queue.length; ++i) {
            const item = queue[i];
            backend.sendKey(view, item.key, item.modifiers, item.text);
        }
    }

    // Ends the hints session without touching the keyboard focus.
    function resetHints(clearPage) {
        var v = hintsView;
        var wasActive = hintsActive;
        hintsSeq++;
        hintsActive = false;
        hintsReady = false;
        hintsChosen = false;
        hintsCount = 0;
        hintsPrefix = "";
        hintsPendingKeys = [];
        hintsReplayQueue = [];
        hintsCommitKind = "";
        hintsCommitView = null;
        hintsView = null;
        hintReleaseTimer.stop();
        if (clearPage && v && wasActive && !v.crashed)
            v.runJavaScript("if (window.__ndHints) window.__ndHints.clear();", WebEngineScript.ApplicationWorld);
    }

    // heldKey: a key whose press ended hints through a Shortcut (Escape, the F of Alt+F), so the
    // catcher never saw it go down; its release is waited for like the others.
    function closeHints(refocusPage, heldKey) {
        var hadFocus = hintKeyCatcher.activeFocus;
        resetHints(true);
        if (!refocusPage && !hadFocus) {
            endHintDrain(false);
            return;
        }
        if (heldKey && hadFocus)
            hintsHeld[heldKey] = true;
        drainThenFocusPage();
    }

    // The catcher keeps the keyboard until every key pressed on it is released (or 500 ms
    // pass), then the page gets it: the page never sees a key-up whose key-down it did not get.
    function drainThenFocusPage() {
        if (hintKeyCatcher.activeFocus && Object.keys(hintsHeld).length > 0) {
            hintsDraining = true;
            hintReleaseTimer.restart();
            return;
        }
        endHintDrain(true);
    }

    function endHintDrain(refocusPage) {
        const replayKind = hintsCommitKind;
        const replayView = hintsCommitView;
        const replayQueue = hintsReplayQueue;
        hintsDraining = false;
        hintsHeld = ({});
        hintsReplayQueue = [];
        hintsCommitKind = "";
        hintsCommitView = null;
        if (!hintsActive)
            hintReleaseTimer.stop();
        if (refocusPage) {
            Qt.callLater(function() {
                focusPage();
                replayHintsQueue(replayView, replayKind, replayQueue);
            });
        }
    }

    function permissionLabel(type) {
        switch (type) {
        case WebEnginePermission.PermissionType.Geolocation: return "your location";
        case WebEnginePermission.PermissionType.MediaAudioCapture: return "your microphone";
        case WebEnginePermission.PermissionType.MediaVideoCapture: return "your camera";
        case WebEnginePermission.PermissionType.MediaAudioVideoCapture: return "your camera and microphone";
        case WebEnginePermission.PermissionType.Notifications: return "notifications";
        case WebEnginePermission.PermissionType.ClipboardReadWrite: return "your clipboard";
        case WebEnginePermission.PermissionType.DesktopVideoCapture:
        case WebEnginePermission.PermissionType.DesktopAudioVideoCapture: return "your screen";
        default: return "a browser feature";
        }
    }

    function answerPermission(allow) {
        var permission = currentPermission;
        if (!permission || !activeView)
            return;
        if (allow) {
            permission.grant();
        } else {
            permission.deny();
            permission.reset();
        }
        activeView.permissionRequest = null;
        Qt.callLater(focusPage);
    }

    function cycleTab(step) {
        if (tabsModel.count > 1)
            currentTabIndex = (currentTabIndex + step + tabsModel.count) % tabsModel.count;
    }

    function openDevTools(view, inspectElement) {
        if (!view)
            return;
        // qmllint disable missing-property
        if (!view.devToolsWindow) {
            const win = devToolsComponent.createObject(appWindow, { inspectedView: view });
            if (!win)
                return;
            view.devToolsWindow = win;
            view.devToolsView = win.dtView;
        } else {
            view.devToolsWindow.raise();
            view.devToolsWindow.requestActivate();
        }
        if (inspectElement)
            view.triggerWebAction(WebEngineView.InspectElement);
        // qmllint enable missing-property
    }

    function toggleDevTools(view) {
        if (!view)
            return;
        // qmllint disable missing-property
        if (view.devToolsWindow)
            view.devToolsWindow.close();
        else
            openDevTools(view, false);
        // qmllint enable missing-property
    }

    function closeDevToolsForView(view) {
        // qmllint disable missing-property
        if (view && view.devToolsWindow)
            view.devToolsWindow.close();
        // qmllint enable missing-property
    }

    Component {
        id: devToolsComponent
        Window {
            id: dtWin
            property var inspectedView: null
            property alias dtView: dtWebView
            transientParent: appWindow
            width: 960
            height: 640
            visible: true
            color: theme.background
            title: {
                const u = inspectedView ? inspectedView.url.toString() : "";
                const m = u.match(/^https?:\/\/([^/:]+)/i);
                return m && m[1] ? "DevTools — " + m[1] : "DevTools";
            }
            onClosing: function(close) {
                close.accepted = true;
                // qmllint disable missing-property
                if (inspectedView) {
                    inspectedView.devToolsView = null;
                    inspectedView.devToolsWindow = null;
                    inspectedView = null;
                }
                // qmllint enable missing-property
                dtWin.destroy();
            }
            Shortcut {
                sequences: ["F12", "Ctrl+Shift+I"]
                enabled: dtWin.active
                onActivated: dtWin.close()
            }
            WebEngineView {
                id: dtWebView
                anchors.fill: parent
                profile: appProfile
                onWindowCloseRequested: dtWin.close()
            }
        }
    }

    Component {
        id: popupComponent
        Window {
            id: popupWin
            width: 580
            height: 680
            visible: true
            color: theme.background
            title: {
                const app = backend.privateSession ? "nodaysidle (Private)" : "nodaysidle";
                return popupView.title && popupView.title.length > 0 ? popupView.title + " | " + app : app;
            }
            // A popup closed by the window manager must be destroyed, not just hidden.
            // A sign-in popup's save or account prompt goes with it.
            function clearPopupState() {
                if (accountChoices && accountChoices.view === popupView)
                    accountChoices = null;
                if (pendingLogin && pendingLogin.view === popupView)
                    pendingLogin = null;
            }
            onClosing: {
                clearPopupState();
                destroy();
            }

            property alias webView: popupView
            // The tab whose page opened this popup.
            property Item openerView: null

            // Guard against ambiguity with appWindow's Ctrl+W: Qt WindowShortcut walks
            // transientParent, and Window.active stays true across transient families, while
            // activeFocusItem is non-null only on the window holding keyboard focus.
            Shortcut {
                sequence: "Ctrl+W"
                enabled: popupWin.activeFocusItem !== null
                onActivated: popupWin.close()
            }

            Shortcut {
                sequence: "Escape"
                enabled: accountChoices !== null && accountChoices.view === popupView
                onActivated: accountChoices = null
            }

            // Read-only address line, so a popup cannot hide which site it shows.
            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                Rectangle {
                    id: popupBar
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    color: theme.chrome
                    RowLayout {
                        anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                        spacing: 8
                        Text {
                            Layout.fillWidth: true
                            verticalAlignment: Text.AlignVCenter
                            text: popupView.url.toString()
                            textFormat: Text.PlainText
                            color: theme.text
                            font.pixelSize: 14
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            visible: backend.privateSession
                            Layout.preferredHeight: 20
                            Layout.preferredWidth: popupPrivateLabel.implicitWidth + 14
                            radius: 10
                            color: theme.text
                            Accessible.role: Accessible.StaticText
                            Accessible.name: "Private window"
                            Text {
                                id: popupPrivateLabel
                                anchors.centerIn: parent
                                text: "Private"
                                color: theme.background
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }

                // Multi-account login picker for sign-in popups
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    visible: accountChoices !== null && accountChoices.view === popupView
                    color: theme.surface
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: "Choose a saved account to fill"

                    Rectangle {
                        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                        width: 3
                        color: theme.accent
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 8

                        Text {
                            color: theme.textStrong
                            font.pixelSize: 14
                            text: "Fill saved login:"
                        }

                        Repeater {
                            model: accountChoices && accountChoices.view === popupView ? accountChoices.accounts.slice(0, 5) : []

                            IconButton {
                                required property var modelData
                                buttonSize: 24
                                label: modelData.username.length > 0 ? modelData.username : "Saved login"
                                active: true
                                cornerRadius: appWindow.cornerRadius
                                accessibleName: "Fill login for " + (modelData.username.length > 0 ? modelData.username : "this site")
                                onClicked: pickAccount(modelData.id)
                            }
                        }

                        Item { Layout.fillWidth: true }

                        IconButton {
                            icon: "close"
                            buttonSize: 24
                            accessibleName: "Dismiss account choices"
                            cornerRadius: appWindow.cornerRadius
                            onClicked: accountChoices = null
                        }
                    }
                }

                // Save/update password prompt for sign-in popups
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    visible: pendingLogin !== null && pendingLogin.ready && pendingLogin.view === popupView
                    color: theme.surface
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: pendingLogin && pendingLogin.ready ? appWindow.loginOfferText(pendingLogin) : ""

                    Rectangle {
                        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                        width: 3
                        color: theme.accent
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: theme.textStrong
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                            text: appWindow.loginOfferText(pendingLogin)
                        }

                        Repeater {
                            model: [
                                { label: pendingLogin && pendingLogin.state === "update" ? "Update" : "Save", action: "save", primary: true },
                                { label: "Never", action: "never", primary: false },
                                { label: "Not now", action: "dismiss", primary: false }
                            ]

                            IconButton {
                                required property var modelData
                                buttonSize: 24
                                label: modelData.label
                                active: modelData.primary
                                accessibleName: modelData.label + " this login"
                                onClicked: answerLogin(modelData.action)
                            }
                        }
                    }
                }

                WebEngineView {
                    id: popupView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    profile: appProfile
                    userScripts.collection: pageScripts
                    // Popup blocker: windows open only from a click or key press.
                    settings.javascriptCanOpenWindows: false
                    settings.localContentCanAccessFileUrls: false
                    settings.playbackRequiresUserGesture: prefs.blockAutoplay
                    settings.webRTCPublicInterfacesOnly: prefs.webrtcPublicOnly
                    settings.webGLEnabled: true
                    settings.accelerated2dCanvasEnabled: true

                    onLoadingChanged: function(loadRequest) {
                        if (loadRequest.status === WebEngineView.LoadStartedStatus) {
                            if (pendingLogin && pendingLogin.view === popupView)
                                pendingLogin = Object.assign({}, pendingLogin, { navigated: true });
                            if (accountChoices && accountChoices.view === popupView)
                                accountChoices = null;
                        }
                    }
                    onJavaScriptConsoleMessage: function(level, message, line, source) { loginMessage(popupView, message, true); }
                    onNewWindowRequested: function(req) {
                        req.openIn(popupView);
                    }
                    // The page closed its own window (a sign-in popup does so right after the
                    // submit): its login offer moves to the opener first. close() runs onClosing,
                    // which destroys the window.
                    onWindowCloseRequested: {
                        appWindow.handOffPopupLogin(popupView, popupWin.openerView);
                        popupWin.close();
                    }
                }
            }
        }
    }

    // Keyboard Shortcuts
    Shortcut { sequence: "Ctrl+T"; onActivated: newTab(backend.homeUrl) }
    // In the tab switcher, Ctrl+W closes the highlighted tab instead.
    // Guard against ambiguity with popupWin's Ctrl+W (Qt WindowShortcut walks transientParent,
    // and Window.active stays true across transient families; activeFocusItem tracks focus).
    Shortcut {
        sequence: "Ctrl+W"
        enabled: appWindow.activeFocusItem !== null
        onActivated: tabSwitcher.visible ? tabSwitcher.closeSelected() : closeTab(currentTabIndex)
    }
    Shortcut { sequence: "Ctrl+K"; onActivated: tabSwitcher.visible ? tabSwitcher.close() : tabSwitcher.openSwitcher() }
    Shortcut { sequences: ["Ctrl+R", "F5"]; onActivated: { var v = currentView(); if (v) v.reload(); } }
    Shortcut { sequences: ["Ctrl+Shift+R", "Ctrl+F5"]; onActivated: { var v = currentView(); if (v) v.reloadAndBypassCache(); } }
    Shortcut { sequence: "Ctrl+Shift+T"; onActivated: reopenTab() }
    Shortcut { sequence: "Ctrl+N"; onActivated: windows.open() }
    Shortcut {
        sequences: ["F12", "Ctrl+Shift+I"]
        // Guard against ambiguity with dtWin's shortcut (Qt WindowShortcut walks transientParent).
        enabled: !(activeView && activeView.devToolsWindow && activeView.devToolsWindow.active)
        onActivated: toggleDevTools(activeView)
    }
    Shortcut { sequence: "Ctrl+Shift+N"; onActivated: backend.openPrivateWindow() }
    Shortcut { sequence: "Ctrl+F"; onActivated: openFind() }
    Shortcut { sequence: "Ctrl+H"; onActivated: toggleHistory() }
    Shortcut { sequence: "Ctrl+Shift+K"; onActivated: togglePasswords() }
    Shortcut { sequence: "Ctrl+P"; onActivated: printPage() }
    Shortcut { sequences: ["Ctrl+G", "F3"]; enabled: findVisible; onActivated: runFind(false) }
    Shortcut { sequences: ["Ctrl+Shift+G", "Shift+F3"]; enabled: findVisible; onActivated: runFind(true) }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; onActivated: zoomBy(0.1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: zoomBy(-0.1) }
    Shortcut { sequence: "Ctrl+0"; onActivated: zoomBy(0) }
    Shortcut { sequence: "F6"; enabled: !pageFullScreen; onActivated: { urlInput.forceActiveFocus(); urlInput.selectAll(); } }
    Shortcut { sequence: "F11"; enabled: !pageFullScreen; onActivated: appWindow.visibility = appWindow.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }
    Shortcut { sequence: "Ctrl+L"; enabled: !pageFullScreen; onActivated: { urlInput.forceActiveFocus(); urlInput.selectAll(); } }
    Shortcut { sequence: "Alt+D"; enabled: !pageFullScreen; onActivated: { urlInput.forceActiveFocus(); urlInput.selectAll(); } }
    Shortcut { sequence: "Alt+F"; autoRepeat: false; onActivated: startHints("open") }
    Shortcut { sequence: "Alt+Shift+F"; autoRepeat: false; onActivated: startHints("newTab") }
    Shortcut { sequence: "Alt+Y"; autoRepeat: false; onActivated: startHints("yank") }
    Shortcut { sequence: "Ctrl+Shift+C"; onActivated: copyCurrentCleanUrl() }
    Shortcut { sequence: "Ctrl+U"; onActivated: viewPageSource(null) }
    Shortcut { sequences: ["F1", "Ctrl+?", "Ctrl+Shift+/"]; onActivated: shortcutsOverlay.visible ? shortcutsOverlay.close() : shortcutsOverlay.openOverlay() }
    Shortcut { sequence: "Ctrl+D"; onActivated: toggleCurrentBookmark() }
    Shortcut { sequence: "Ctrl+B"; onActivated: bookmarksBarVisible = !bookmarksBarVisible }
    Shortcut { sequence: "Ctrl+Shift+A"; onActivated: toggleScam() }
    Shortcut { sequence: "Ctrl+,"; onActivated: toggleSettings() }
    Shortcut { sequence: "Ctrl+Shift+E"; onActivated: toggleAsk() }
    Shortcut { sequence: "Alt+Left"; onActivated: { var v = currentView(); if (v && v.canGoBack) v.goBack(); } }
    Shortcut { sequence: "Alt+Right"; onActivated: { var v = currentView(); if (v && v.canGoForward) v.goForward(); } }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: cycleTab(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; onActivated: cycleTab(-1) }
    Shortcut { sequence: "Alt+1"; onActivated: jumpToTab(0) }
    Shortcut { sequence: "Alt+2"; onActivated: jumpToTab(1) }
    Shortcut { sequence: "Alt+3"; onActivated: jumpToTab(2) }
    Shortcut { sequence: "Alt+4"; onActivated: jumpToTab(3) }
    Shortcut { sequence: "Alt+5"; onActivated: jumpToTab(4) }
    Shortcut { sequence: "Alt+6"; onActivated: jumpToTab(5) }
    Shortcut { sequence: "Alt+7"; onActivated: jumpToTab(6) }
    Shortcut { sequence: "Alt+8"; onActivated: jumpToTab(7) }
    Shortcut { sequence: "Alt+9"; onActivated: jumpToTab(-1) }
    Shortcut { sequence: "Ctrl+Q"; onActivated: requestQuit() }
    // The one Escape handler. Escape goes to the first of these that is open, so two things
    // never compete for it. With none open the shortcut is off and the page gets the key.
    readonly property string escapeTarget: pageFullScreen ? "fullscreen"
        : quitPromptVisible ? "quit"
        : activeMenu !== null ? "menu"
        : shortcutsOverlay.visible ? "shortcuts"
        : tabSwitcher.visible ? "tabSwitcher"
        : siteInfoPopup.visible ? "siteInfo"
        : hintsActive ? "hints"
        : (accountChoices !== null && accountChoices.view === activeView) ? "accounts"
        : urlInput.activeFocus ? "address"
        : currentPermission !== null ? "permission"
        : findVisible ? "find"
        : passwordsVisible ? "passwords"
        : settingsVisible ? "settings"
        : historyVisible ? "history"
        : scamVisible ? "scam"
        : askVisible ? "ask"
        : ""

    function handleEscape() {
        var view = currentView();
        switch (escapeTarget) {
        case "fullscreen":
            exitPageFullScreen();
            break;
        case "menu": if (activeMenu) activeMenu.close(); break;
        case "quit": quitPromptVisible = false; break;
        case "shortcuts": shortcutsOverlay.close(); break;
        case "tabSwitcher": tabSwitcher.close(); break;
        case "siteInfo": siteInfoPopup.close(); break;
        case "hints": closeHints(true, Qt.Key_Escape); break;
        case "accounts": accountChoices = null; break;
        case "address": leaveAddressField(); break;
        // No, and the page may ask again.
        case "permission": answerPermission(false); break;
        case "find": closeFind(); break;
        // The panel first cancels a delete that is waiting for its second press.
        case "passwords": passwordsPanel.handleEscape(); break;
        case "settings": settingsPanel.handleEscape(); break;
        case "history": historyVisible = false; break;
        case "scam": scamVisible = false; break;
        case "ask": askVisible = false; break;
        }
    }

    // Drops what was typed in the address field and goes back to the page.
    function leaveAddressField() {
        suggestions = [];
        suggestIndex = -1;
        urlInput.focus = false;
        syncUrlField();
        var v = currentView();
        if (v)
            v.forceActiveFocus();
    }

    Shortcut { sequence: "Escape"; enabled: escapeTarget.length > 0; onActivated: handleEscape() }

    TabSwitcher {
        id: tabSwitcher
        parent: Overlay.overlay
        tabs: tabsModel
        currentIndex: appWindow.currentTabIndex
        cornerRadius: appWindow.cornerRadius
        onActivate: function(index) { appWindow.currentTabIndex = index; }
        onCloseTab: function(index) { appWindow.closeTab(index); }
        onClosed: Qt.callLater(appWindow.focusPage)
    }

    ShortcutsOverlay {
        id: shortcutsOverlay
        parent: Overlay.overlay
        cornerRadius: appWindow.cornerRadius
        onClosed: Qt.callLater(appWindow.focusPage)
    }

    // Shared window-level context menus (hoisted out of per-tab/per-bookmark/per-view delegates).
    ThemedMenu {
        id: tabContextMenu
        property int tabIndex: -1
        property int openTick: 0
        readonly property bool tabValid: tabIndex >= 0 && tabIndex < tabsModel.count
        readonly property bool tabMuted: openTick >= 0 && tabValid ? tabsModel.get(tabIndex).muted === true : false
        readonly property bool tabUnloaded: openTick >= 0 && tabValid ? tabsModel.get(tabIndex).unloaded === true : false
        onAboutToShow: openTick++
        onClosed: Qt.callLater(function() { if (!tabContextMenu.visible) tabContextMenu.tabIndex = -1; })

        ThemedMenuItem {
            text: "Duplicate Tab"
            enabled: tabContextMenu.tabValid
            onTriggered: duplicateTab(tabContextMenu.tabIndex)
        }
        ThemedMenuItem {
            text: "Move to New Window"
            enabled: tabContextMenu.tabValid
            onTriggered: {
                const idx = tabContextMenu.tabIndex;
                if (idx >= 0 && idx < tabsModel.count) {
                    const url = tabsModel.get(idx).url || backend.homeUrl;
                    windows.open([url]);
                    closeTab(idx);
                }
            }
        }
        ThemedMenuItem {
            text: tabContextMenu.tabMuted ? "Unmute Tab" : "Mute Tab"
            enabled: tabContextMenu.tabValid
            onTriggered: toggleTabMute(tabContextMenu.tabIndex)
        }
        ThemedMenuItem {
            text: "Unload Tab"
            enabled: tabContextMenu.tabValid && tabContextMenu.tabIndex !== currentTabIndex && !tabContextMenu.tabUnloaded
            onTriggered: unloadTab(tabContextMenu.tabIndex)
        }
        MenuSeparator {
            contentItem: Rectangle { implicitHeight: 1; color: theme.line }
        }
        ThemedMenuItem {
            text: "Close Tab"
            enabled: tabContextMenu.tabValid
            onTriggered: closeTab(tabContextMenu.tabIndex)
        }
        ThemedMenuItem {
            text: "Close Other Tabs"
            enabled: tabContextMenu.tabValid && tabsModel.count > 1
            onTriggered: closeOtherTabs(tabContextMenu.tabIndex)
        }
        ThemedMenuItem {
            text: "Close Tabs to Right"
            enabled: tabContextMenu.tabValid && tabContextMenu.tabIndex < tabsModel.count - 1
            onTriggered: closeTabsToRight(tabContextMenu.tabIndex)
        }
        ThemedMenuItem {
            text: "Reopen Closed Tab"
            enabled: closedTabs.length > 0
            onTriggered: reopenTab()
        }
    }

    ThemedMenu {
        id: bookmarkContextMenu
        property string bookmarkUrl: ""

        ThemedMenuItem {
            text: "Open in New Tab"
            onTriggered: newTab(bookmarkContextMenu.bookmarkUrl)
        }
        ThemedMenuItem {
            text: "Delete Bookmark"
            enabled: !backend.privateSession
            onTriggered: appWindow.removeBookmarkWithUndo(bookmarkContextMenu.bookmarkUrl)
        }
    }

    FontMetrics {
        id: bookmarkFolderMetrics
        font.pixelSize: 14
    }

    ThemedMenu {
        id: bookmarkFolderMenu
        property var folderItems: []
        width: {
            let maxText = 0;
            const items = folderItems || [];
            for (let i = 0; i < items.length; ++i) {
                const title = (items[i] && items[i].title) ? String(items[i].title) : "";
                const measured = Math.max(bookmarkFolderMetrics.advanceWidth(title),
                                          bookmarkFolderMetrics.boundingRect(title).width);
                maxText = Math.max(maxText, Math.ceil(measured));
            }
            // Menu left/rightPadding + ThemedMenuItem padding (12) + Text left/rightPadding (12) + 2px buffer.
            return Math.min(320, Math.max(200, maxText + leftPadding + rightPadding + 26));
        }

        Repeater {
            model: bookmarkFolderMenu.folderItems

            ThemedMenuItem {
                id: folderEntry
                required property var modelData
                property bool openedInNewTab: false
                text: modelData.title
                onTriggered: {
                    if (openedInNewTab) {
                        openedInNewTab = false;
                        return;
                    }
                    var v = currentView();
                    if (v) v.url = modelData.url;
                }
                TapHandler {
                    acceptedButtons: Qt.MiddleButton
                    onTapped: {
                        bookmarkFolderMenu.close();
                        newTab(folderEntry.modelData.url);
                    }
                }
                TapHandler {
                    acceptedButtons: Qt.LeftButton
                    acceptedModifiers: Qt.ControlModifier
                    onTapped: {
                        const entry = folderEntry;
                        entry.openedInNewTab = true;
                        bookmarkFolderMenu.close();
                        newTab(entry.modelData.url);
                        Qt.callLater(function() { if (entry) entry.openedInNewTab = false; });
                    }
                }
            }
        }
    }

    ThemedMenu {
        id: pageContextMenu
        property var targetView: null
        property string linkUrl: ""
        property string mediaUrl: ""
        property int mediaType: ContextMenuRequest.MediaTypeNone
        property string selectedText: ""
        property bool hasSelection: false
        property bool canCut: false
        property bool canPaste: false

        readonly property string pageUrl: targetView ? targetView.url.toString() : ""
        // A browser-opened tab skips the renderer's check that stops a web page linking to
        // file: or internal pages, so only web links (or file links from a local page) are offered.
        readonly property bool canOpenLink: /^https?:\/\//i.test(linkUrl)
            || (/^file:\/\//i.test(linkUrl) && pageUrl.startsWith("file://"))
        readonly property bool hasImage: mediaType === ContextMenuRequest.MediaTypeImage && mediaUrl.length > 0
        readonly property bool canOpenImage: hasImage && (/^https?:\/\//i.test(mediaUrl)
            || (/^file:\/\//i.test(mediaUrl) && pageUrl.startsWith("file://")))
        readonly property string trimmedSelection: selectedText.trim().replace(/\s+/g, " ")
        readonly property string selectionLabel: trimmedSelection.length > 28
            ? trimmedSelection.slice(0, 28) + "…" : trimmedSelection
        readonly property string searchEngineLabel: prefs.searchEngine === "custom" ? "web" : appWindow.activeSearchEngineName
        readonly property bool hasTopSection: canCut || hasSelection || canPaste || linkUrl.length > 0 || hasImage

        ThemedMenuItem {
            text: "Cut"
            visible: pageContextMenu.canCut
            onTriggered: if (pageContextMenu.targetView) pageContextMenu.targetView.triggerWebAction(WebEngineView.Cut)
        }
        ThemedMenuItem {
            text: "Copy"
            visible: pageContextMenu.hasSelection
            onTriggered: if (pageContextMenu.targetView) pageContextMenu.targetView.triggerWebAction(WebEngineView.Copy)
        }
        ThemedMenuItem {
            text: "Paste"
            visible: pageContextMenu.canPaste
            onTriggered: if (pageContextMenu.targetView) pageContextMenu.targetView.triggerWebAction(WebEngineView.Paste)
        }
        ThemedMenuItem {
            text: "Search " + pageContextMenu.searchEngineLabel + " for \"" + pageContextMenu.selectionLabel + "\""
            visible: pageContextMenu.hasSelection && pageContextMenu.trimmedSelection.length > 0
            onTriggered: {
                const q = pageContextMenu.trimmedSelection;
                if (q.length > 0)
                    newTab(prefs.searchTemplate.replace("%s", encodeURIComponent(q)));
            }
        }
        ThemedMenuItem {
            text: "Open Link in New Tab"
            visible: pageContextMenu.canOpenLink
            onTriggered: if (pageContextMenu.canOpenLink) newTab(pageContextMenu.linkUrl)
        }
        ThemedMenuItem {
            text: "Open Link in New Window"
            visible: pageContextMenu.canOpenLink
            onTriggered: if (pageContextMenu.canOpenLink) windows.open([pageContextMenu.linkUrl])
        }
        ThemedMenuItem {
            text: "Open Link in Background Tab"
            visible: pageContextMenu.canOpenLink
            onTriggered: if (pageContextMenu.canOpenLink) newTabBackground(pageContextMenu.linkUrl)
        }
        ThemedMenuItem {
            text: "Open Link in Private Window"
            readonly property bool canOpen: /^https?:\/\//i.test(pageContextMenu.linkUrl)
            visible: canOpen
            onTriggered: if (canOpen) backend.openPrivateWindow(pageContextMenu.linkUrl)
        }
        ThemedMenuItem {
            text: "Copy Link Address"
            visible: pageContextMenu.linkUrl.length > 0
            onTriggered: backend.copyText(pageContextMenu.linkUrl)
        }
        ThemedMenuItem {
            text: "Copy Clean Link"
            visible: pageContextMenu.linkUrl.length > 0
            onTriggered: {
                backend.copyText(backend.cleanUrl(pageContextMenu.linkUrl));
                backend.notice("Clean link copied");
            }
        }
        ThemedMenuItem {
            text: "Open Image in New Tab"
            visible: pageContextMenu.canOpenImage
            onTriggered: if (pageContextMenu.canOpenImage) newTab(pageContextMenu.mediaUrl)
        }
        ThemedMenuItem {
            text: "Copy Image Address"
            visible: pageContextMenu.hasImage
            onTriggered: backend.copyText(pageContextMenu.mediaUrl)
        }
        ThemedMenuItem {
            text: "Save Image As..."
            visible: pageContextMenu.hasImage
            onTriggered: if (pageContextMenu.targetView) pageContextMenu.targetView.triggerWebAction(WebEngineView.DownloadImageToDisk)
        }
        MenuSeparator {
            visible: pageContextMenu.hasTopSection
            height: visible ? implicitHeight : 0
            contentItem: Rectangle { implicitHeight: 1; color: theme.line }
        }
        ThemedMenuItem {
            text: "Back"
            enabled: pageContextMenu.targetView !== null && pageContextMenu.targetView.canGoBack
            onTriggered: if (pageContextMenu.targetView) pageContextMenu.targetView.goBack()
        }
        ThemedMenuItem {
            text: "Forward"
            enabled: pageContextMenu.targetView !== null && pageContextMenu.targetView.canGoForward
            onTriggered: if (pageContextMenu.targetView) pageContextMenu.targetView.goForward()
        }
        ThemedMenuItem {
            text: "Reload"
            enabled: pageContextMenu.targetView !== null
            onTriggered: if (pageContextMenu.targetView) pageContextMenu.targetView.reload()
        }
        ThemedMenuItem {
            text: "View Page Source"
            visible: canViewSource(pageContextMenu.pageUrl)
            onTriggered: viewPageSource(pageContextMenu.targetView)
        }
        ThemedMenuItem {
            text: "Inspect"
            enabled: pageContextMenu.targetView !== null
            onTriggered: openDevTools(pageContextMenu.targetView, true)
        }
    }

    // Holds keyboard focus while link hints are shown so typed letters never reach the page.
    Item {
        id: hintKeyCatcher
        width: 0
        height: 0
        focus: false
        Accessible.role: Accessible.AlertMessage
        Accessible.name: hintsActive && hintsReady
            ? (hintsCount + (hintsCount === 1 ? " link hint" : " link hints")
               + (hintsMode === "newTab" ? ", new tab" : (hintsMode === "yank" ? ", copy link" : ""))
               + (hintsPrefix.length > 0 ? ", typed " + hintsPrefix : ""))
            : ""
        onActiveFocusChanged: {
            if (activeFocus)
                return;
            if (hintsActive)
                closeHints(false);
            else if (hintsDraining)
                endHintDrain(false);
        }
        Keys.onPressed: function(event) {
            // Auto-repeat for a key already in hintsHeld proves the key is still physically down
            // (not a lost key-up): restart the fallback timer so repeats never leak to the page.
            if (event.isAutoRepeat && hintsHeld[event.key]) {
                hintReleaseTimer.restart();
                event.accepted = true;
                return;
            }
            const isModifier = event.key === Qt.Key_Shift || event.key === Qt.Key_Control
                || event.key === Qt.Key_Alt || event.key === Qt.Key_Meta;
            // Gate hintsHeld tracking on active pre-commit hints so a second key pressed while
            // draining or after commit is not swallowed into hintsHeld and never prolongs the drain.
            if (!event.isAutoRepeat && !isModifier && hintsActive && !hintsChosen)
                hintsHeld[event.key] = true;
            if (hintsChosen || hintsDraining) {
                if (hintsHeld[event.key]) {
                    event.accepted = true;
                    return;
                }
                const hasShortcutMod = (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) !== 0;
                if (!event.isAutoRepeat && !isModifier && !hasShortcutMod && event.key !== Qt.Key_Escape) {
                    const isReplayable = (event.text && event.text.length > 0)
                        || event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete
                        || event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                        || event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab
                        || event.key === Qt.Key_Space
                        || event.key === Qt.Key_Left || event.key === Qt.Key_Right
                        || event.key === Qt.Key_Up || event.key === Qt.Key_Down
                        || event.key === Qt.Key_Home || event.key === Qt.Key_End;
                    if (isReplayable) {
                        event.accepted = true;
                        if (hintsReplayQueue.length < 16)
                            hintsReplayQueue = hintsReplayQueue.concat([{ key: event.key, modifiers: event.modifiers, text: event.text }]);
                    }
                }
                return;
            }
            if (!hintsActive)
                return;
            // Browser shortcuts using Ctrl, Alt or Meta stay active.
            if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
                return;
            if (event.key === Qt.Key_Escape)
                return;
            if (event.key === Qt.Key_Backspace) {
                event.accepted = true;
                hintBackspace();
                return;
            }
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                event.accepted = true;
                hintConfirm();
                return;
            }
            const ch = event.text ? event.text.toLowerCase() : "";
            if (ch.length === 1 && ch >= "a" && ch <= "z") {
                event.accepted = true;
                if (!event.isAutoRepeat)
                    hintKey(ch);
                return;
            }
            if (!isModifier)
                event.accepted = true;
        }
        Keys.onReleased: function(event) {
            if (!hintsActive && !hintsDraining)
                return;
            if (!hintsHeld[event.key]) {
                event.accepted = true;
                return;
            }
            event.accepted = true;
            if (event.isAutoRepeat)
                return;
            delete hintsHeld[event.key];
            if (Object.keys(hintsHeld).length > 0)
                return;
            if (hintsActive && hintsChosen)
                commitHint();
            else if (hintsDraining)
                endHintDrain(true);
        }
    }

    // The fallback when a key's release never arrives (held down, or released elsewhere).
    Timer {
        id: hintReleaseTimer
        interval: 500
        onTriggered: {
            appWindow.hintsHeld = ({});
            if (appWindow.hintsActive && appWindow.hintsChosen)
                appWindow.commitHint();
            else if (appWindow.hintsDraining)
                appWindow.endHintDrain(true);
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Chrome: Tab Strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            visible: !pageFullScreen
            color: theme.chrome

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 4

                // Tab Pills List
                ListView {
                    id: tabsList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    orientation: ListView.Horizontal
                    model: tabsModel
                    spacing: 4
                    clip: true
                    Accessible.role: Accessible.PageTabList
                    Accessible.name: "Open tabs"

                    delegate: Rectangle {
                        id: tabPill
                        // Below ~90 px a pill shows only its icon and close button.
                        readonly property bool compact: width < 90
                        width: Math.max(72, Math.min(260, (tabsList.width - 40) / Math.max(1, tabsModel.count)))
                        height: 34
                        y: Math.round((tabsList.height - height) / 2)
                        radius: appWindow.cornerRadius
                        color: index === currentTabIndex ? theme.surface : (pillHover.hovered ? Qt.alpha(theme.surface, 0.5) : "transparent")
                        border.color: activeFocus ? theme.focusRing : (index === currentTabIndex ? theme.line : "transparent")

                        activeFocusOnTab: true
                        Accessible.role: Accessible.PageTab
                        Accessible.name: model.title && model.title.length > 0 ? model.title : "New tab"
                        Accessible.onPressAction: currentTabIndex = index
                        Keys.onPressed: function(event) {
                            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                currentTabIndex = index;
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Delete) {
                                closeTab(index);
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                                // A menu opened from the keyboard hangs under its pill, not at the mouse.
                                tabContextMenu.tabIndex = index;
                                tabContextMenu.popup(tabPill, 0, tabPill.height);
                                event.accepted = true;
                            }
                        }

                        // Active accent indicator bar at bottom
                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 2
                            radius: 1
                            color: theme.accent
                            visible: index === currentTabIndex
                        }

                        HoverHandler { id: pillHover }

                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.MiddleButton) {
                                    closeTab(index);
                                } else if (mouse.button === Qt.RightButton) {
                                    tabContextMenu.tabIndex = index;
                                    tabContextMenu.popup();
                                } else {
                                    currentTabIndex = index;
                                }
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: tabPill.compact ? 6 : 10
                            anchors.rightMargin: tabPill.compact ? 4 : 8
                            spacing: tabPill.compact ? 3 : 6

                            // Site icon; the accent dot shows while loading or when the site has none
                            Image {
                                id: favicon
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                                sourceSize: Qt.size(28, 28)
                                source: model.icon
                                visible: !model.loading && model.icon !== "" && status === Image.Ready && !(tabPill.compact && pillHover.hovered)
                            }
                            Rectangle {
                                Layout.preferredWidth: 6
                                Layout.preferredHeight: 6
                                radius: 3
                                color: model.loading ? theme.accent : theme.mutedText
                                visible: !favicon.visible && (model.loading || index === currentTabIndex) && !(tabPill.compact && pillHover.hovered)
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: !tabPill.compact
                                text: model.title && model.title.length > 0 ? model.title : "Loading..."
                                textFormat: Text.PlainText
                                color: index === currentTabIndex ? theme.textStrong
                                       : (model.unloaded ? theme.mutedText : theme.text)
                                font.pixelSize: 14
                                elide: Text.ElideRight
                            }

                            // Audio / Mute button when a tab is audible or muted
                            IconButton {
                                icon: model.muted ? "muted" : "volume"
                                buttonSize: 24
                                cornerRadius: 10
                                accessibleName: model.muted ? "Unmute tab" : "Mute tab"
                                visible: (model.audible || model.muted) && !tabPill.compact
                                onClicked: toggleTabMute(index)
                            }

                            // Close Button
                            IconButton {
                                icon: "close"
                                buttonSize: 24
                                cornerRadius: 12
                                accessibleName: "Close tab"
                                visible: pillHover.hovered || index === currentTabIndex || activeFocus
                                onClicked: closeTab(index)
                            }
                        }
                    }

                    // Fade the end of the strip when the pills overflow it.
                    Rectangle {
                        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                        z: 2
                        width: 20
                        visible: tabsList.contentWidth > tabsList.width
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: "transparent" }
                            GradientStop { position: 1.0; color: theme.chrome }
                        }
                    }
                }

                // New Tab Button (+)
                IconButton {
                    icon: "plus"
                    accessibleName: "New tab"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: newTab(backend.homeUrl)
                }
            }
        }

        // Toolbar: Navigation buttons & URL Address Bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            visible: !pageFullScreen
            color: theme.chrome

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                IconButton {
                    icon: "back"
                    accessibleName: "Back"
                    cornerRadius: appWindow.cornerRadius
                    enabled: activeView !== null && activeView.canGoBack
                    opacity: enabled ? 1.0 : 0.4
                    onClicked: { var v = currentView(); if (v && v.canGoBack) v.goBack(); }
                }

                IconButton {
                    icon: "forward"
                    accessibleName: "Forward"
                    cornerRadius: appWindow.cornerRadius
                    enabled: activeView !== null && activeView.canGoForward
                    opacity: enabled ? 1.0 : 0.4
                    onClicked: { var v = currentView(); if (v && v.canGoForward) v.goForward(); }
                }

                IconButton {
                    icon: (activeView && activeView.loading) ? "stop" : "reload"
                    accessibleName: (activeView && activeView.loading) ? "Stop loading" : "Reload"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: {
                        var v = currentView();
                        if (v) {
                            if (v.loading) v.stop();
                            else v.reload();
                        }
                    }
                }

                IconButton {
                    icon: "home"
                    accessibleName: "Home"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: { var v = currentView(); if (v) v.url = backend.homeUrl; }
                }

                // URL Address Bar
                Rectangle {
                    id: addressBar
                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    radius: appWindow.cornerRadius
                    color: theme.surface
                    border.color: urlInput.activeFocus ? theme.focusRing : theme.inputBorder
                    border.width: 1

                    readonly property string activeUrlStr: activeView ? activeView.url.toString() : ""
                    readonly property bool isHttps: activeUrlStr.startsWith("https://")
                    readonly property bool isHttp: activeUrlStr.startsWith("http://")
                    // An https address whose certificate was rejected is not a secure connection,
                    // and one that never connected (Chromium's error page) is no connection at all.
                    readonly property bool loadFailed: activeView !== null && activeView.loadFailed
                    readonly property bool secure: isHttps && certificateProblem === null && !loadFailed
                    readonly property bool insecure: isHttp || certificateProblem !== null
                    readonly property var urlParts: backend.splitUrl(urlInput.text)
                    readonly property int blockedHere: {
                        // Reference adBlockTick so QML refreshes when trackers are blocked or toggled.
                        var _tick = appWindow.adBlockTick;
                        return activeUrlStr.length > 0 ? adBlocker.blockedCount(activeUrlStr) : 0;
                    }
                    readonly property bool adBlockPausedHere: {
                        var _tick = appWindow.adBlockTick;
                        return activeUrlStr.length > 0 ? adBlocker.isHostAllowed(activeUrlStr) : false;
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 6

                        // Clickable security & tracker info badge
                        Rectangle {
                            id: siteInfoBadge
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                            radius: Math.min(appWindow.cornerRadius, 4)
                            color: badgeHover.containsMouse || siteInfoPopup.visible ? Qt.alpha(theme.text, 0.1) : "transparent"
                            border.width: 1
                            border.color: activeFocus ? theme.focusRing : "transparent"
                            activeFocusOnTab: true
                            Accessible.role: Accessible.Button
                            Accessible.name: addressBar.secure ? "Site security and tracker info, secure HTTPS"
                                             : (certificateProblem ? "Site security and tracker info, certificate problem"
                                                                   : "Site security and tracker info")
                            Accessible.onPressAction: siteInfoPopup.visible ? siteInfoPopup.close() : siteInfoPopup.open()
                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                    siteInfoPopup.visible ? siteInfoPopup.close() : siteInfoPopup.open();
                                    event.accepted = true;
                                }
                            }

                            Rectangle {
                                anchors.centerIn: parent
                                width: 14
                                height: 14
                                radius: 3
                                color: "transparent"
                                border.color: addressBar.secure ? theme.green : (addressBar.insecure ? theme.red : theme.mutedText)
                                border.width: 1

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 6
                                    height: 6
                                    radius: 1
                                    color: addressBar.secure ? theme.green : (addressBar.insecure ? theme.red : theme.mutedText)
                                }
                            }

                            MouseArea {
                                id: badgeHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: siteInfoPopup.visible ? siteInfoPopup.close() : siteInfoPopup.open()
                            }

                            ToolTip.visible: badgeHover.containsMouse && !siteInfoPopup.visible
                            ToolTip.delay: 500
                            ToolTip.text: (addressBar.secure ? "Secure connection (HTTPS)"
                                           : (certificateProblem ? "Not secure (certificate problem)"
                                              : (addressBar.isHttp ? "Not secure (HTTP)" : "Internal page")))
                                          + (addressBar.blockedHere > 0 ? " · " + addressBar.blockedHere + " blocked" : "")
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            TextField {
                                id: urlInput
                                anchors.fill: parent
                                Accessible.name: "Address and search bar"
                                placeholderText: prefs.searchEngine === "custom"
                                                 ? "Search or enter address..."
                                                 : ("Search with " + appWindow.activeSearchEngineName + " or enter address...")
                                placeholderTextColor: theme.mutedText
                                color: (!activeFocus && addressBar.urlParts.host && addressBar.urlParts.host.length > 0) ? "transparent" : theme.textStrong
                                selectionColor: theme.accent
                                selectedTextColor: theme.accentForeground
                                font.pixelSize: 14
                                selectByMouse: true
                                clip: true
                                background: null

                                onActiveFocusChanged: if (!activeFocus) { suggestions = []; suggestIndex = -1; syncUrlField(); }
                                Keys.onDownPressed: if (suggestions.length > 0) suggestIndex = Math.min(suggestions.length - 1, suggestIndex + 1)
                                Keys.onUpPressed: if (suggestions.length > 0) suggestIndex = Math.max(-1, suggestIndex - 1)
                                Keys.onPressed: function(event) {
                                    if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                            && (event.modifiers & Qt.AltModifier)) {
                                        event.accepted = true;
                                        const target = suggestIndex >= 0 && suggestIndex < suggestions.length
                                            ? suggestions[suggestIndex].url : backend.normalizeUrl(text);
                                        suggestions = [];
                                        suggestIndex = -1;
                                        focus = false;
                                        newTab(target);
                                    }
                                }
                                onTextEdited: {
                                    suggestions = backend.suggest(text, 6);
                                    suggestIndex = -1;
                                }

                                onAccepted: {
                                    var target = suggestIndex >= 0 && suggestIndex < suggestions.length
                                        ? suggestions[suggestIndex].url : backend.normalizeUrl(text);
                                    suggestions = [];
                                    suggestIndex = -1;
                                    var v = currentView();
                                    if (v) {
                                        v.url = target;
                                        // Hand the keyboard back to the page: Space and arrows should scroll.
                                        v.forceActiveFocus();
                                    }
                                    focus = false;
                                }
                            }

                            // Domain-highlighted read-only overlay when not editing
                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: urlInput.leftPadding
                                anchors.rightMargin: urlInput.rightPadding
                                visible: !urlInput.activeFocus && addressBar.urlParts.host && addressBar.urlParts.host.length > 0
                                clip: true

                                Text {
                                    text: addressBar.urlParts.scheme || ""
                                    textFormat: Text.PlainText
                                    color: theme.mutedText
                                    font.pixelSize: 14
                                }
                                Text {
                                    text: addressBar.urlParts.host || ""
                                    textFormat: Text.PlainText
                                    color: theme.textStrong
                                    font.pixelSize: 14
                                }
                                Text {
                                    text: addressBar.urlParts.rest || ""
                                    textFormat: Text.PlainText
                                    color: theme.mutedText
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                    width: Math.max(0, parent.width - x)
                                }
                            }
                        }

                        // Transient zoom indicator (hidden at 100%)
                        IconButton {
                            visible: activeView !== null && Math.abs(activeView.zoomFactor - 1.0) > 0.01
                            label: activeView ? Math.round(activeView.zoomFactor * 100) + "%" : ""
                            buttonSize: 24
                            cornerRadius: appWindow.cornerRadius
                            accessibleName: "Reset zoom to 100 percent"
                            onClicked: zoomBy(0)
                        }

                        // Star Bookmark Button (vector canvas)
                        Rectangle {
                            id: bookmarkStarButton
                            readonly property bool canBookmark: activeView !== null && appWindow.isBookmarkableUrl(addressBar.activeUrlStr)
                            enabled: canBookmark
                            opacity: enabled ? 1.0 : 0.4
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                            radius: appWindow.cornerRadius
                            color: enabled && starHover.containsMouse ? Qt.alpha(theme.text, 0.1) : "transparent"
                            border.width: 1
                            border.color: activeFocus ? theme.focusRing : "transparent"

                            activeFocusOnTab: enabled
                            Accessible.role: Accessible.Button
                            // bookmarksTick is read so this is worked out again when the list changes,
                            // without copying every bookmark into JavaScript to find that out.
                            readonly property bool starred: (canBookmark && appWindow.bookmarksTick >= 0) ? backend.isBookmarked(addressBar.activeUrlStr) : false
                            Accessible.name: !enabled ? "This page cannot be bookmarked"
                                             : (starred ? "Remove bookmark" : "Bookmark this page")
                            Accessible.onPressAction: if (enabled) toggleCurrentBookmark()
                            Keys.onPressed: function(event) {
                                if (enabled && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
                                    toggleCurrentBookmark();
                                    event.accepted = true;
                                }
                            }

                            Canvas {
                                anchors.centerIn: parent
                                width: 14
                                height: 14
                                property color starColor: parent.starred ? theme.linkText : theme.mutedText
                                onStarColorChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.reset();
                                    ctx.fillStyle = starColor;
                                    var rot = Math.PI / 2 * 3;
                                    var cx = 7;
                                    var cy = 7;
                                    var step = Math.PI / 5;
                                    var outer = 6.5;
                                    var inner = 2.8;
                                    ctx.beginPath();
                                    ctx.moveTo(cx, cy - outer);
                                    for (let i = 0; i < 5; i++) {
                                        ctx.lineTo(cx + Math.cos(rot) * outer, cy + Math.sin(rot) * outer);
                                        rot += step;
                                        ctx.lineTo(cx + Math.cos(rot) * inner, cy + Math.sin(rot) * inner);
                                        rot += step;
                                    }
                                    ctx.lineTo(cx, cy - outer);
                                    ctx.closePath();
                                    ctx.fill();
                                }
                            }

                            MouseArea {
                                id: starHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: bookmarkStarButton.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: if (bookmarkStarButton.enabled) toggleCurrentBookmark()
                            }

                            ToolTip.visible: bookmarkStarButton.enabled && starHover.containsMouse
                            ToolTip.delay: 600
                            ToolTip.text: starred ? "Remove bookmark (Ctrl+D)" : "Bookmark this page (Ctrl+D)"
                        }
                    }

                    // Site security & per-site adblock popover
                    Popup {
                        id: siteInfoPopup
                        x: 0
                        y: addressBar.height + 4
                        width: 280
                        padding: 12
                        // Takes the keyboard while open, so Tab reaches its button, and stays
                        // inside a narrow window.
                        focus: true
                        margins: 8
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                        // The registrable domain (mail.example.co.uk -> example.co.uk) a clear covers.
                        readonly property string site: siteData.siteFor(addressBar.activeUrlStr)
                        readonly property int cookies: site.length > 0 && visible ? siteData.cookieCount(site) + appWindow.siteDataTick * 0 : 0
                        readonly property string clearNotice: "Signs you out of " + site
                            + " and its subdomains and removes their cookies, site storage and permissions. "
                            + "Session storage stays until each tab is closed. "
                            + "Open tabs unload, losing unsaved form input, and reload when shown. "
                            + "The HTTP cache is kept, so a cached page can still show signed-in content until reloaded from the network."
                        // Clearing signs the person out: the first press only says so.
                        property bool clearConfirm: false
                        onClosed: clearConfirm = false

                        background: Rectangle {
                            color: theme.surface
                            border.color: theme.line
                            radius: appWindow.cornerRadius
                        }

                        contentItem: ColumnLayout {
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: addressBar.secure ? "Connection is secure (HTTPS)"
                                      : (certificateProblem ? "Connection is not secure (certificate problem)"
                                         : (addressBar.isHttp ? "Connection is not secure (HTTP)"
                                            : (addressBar.loadFailed ? "The page did not load" : "Internal page")))
                                color: addressBar.secure ? theme.green : (addressBar.insecure ? theme.red : theme.textStrong)
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                wrapMode: Text.WordWrap
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: addressBar.urlParts.host && addressBar.urlParts.host.length > 0
                                text: addressBar.urlParts.host || ""
                                textFormat: Text.PlainText
                                color: theme.text
                                font.pixelSize: 14
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: certificateProblem !== null
                                text: certificateProblem ? "Certificate error: " + certificateProblem.description : ""
                                textFormat: Text.PlainText
                                color: theme.red
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: theme.line
                                visible: addressBar.isHttps || addressBar.isHttp
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: addressBar.isHttps || addressBar.isHttp
                                text: addressBar.adBlockPausedHere
                                      ? "Ad and tracker blocker is paused on this site."
                                      : "Ad and tracker blocker active (" + addressBar.blockedHere + " blocked on this site)."
                                color: theme.mutedText
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                            }

                            IconButton {
                                visible: addressBar.isHttps || addressBar.isHttp
                                Layout.fillWidth: true
                                label: addressBar.adBlockPausedHere ? "Resume blocker on this site" : "Pause blocker on this site"
                                accessibleName: addressBar.adBlockPausedHere ? "Resume ad blocker on this site" : "Pause ad blocker on this site"
                                active: addressBar.adBlockPausedHere
                                cornerRadius: appWindow.cornerRadius
                                onClicked: {
                                    adBlocker.toggleHostAllowed(addressBar.activeUrlStr);
                                    siteInfoPopup.close();
                                    var v = currentView();
                                    if (v) v.reload();
                                }
                            }

                            // Filter lists are files the person puts in a folder: no download
                            // happens behind their back, and any hosts or Adblock Plus list works.
                            Text {
                                Layout.fillWidth: true
                                visible: addressBar.isHttps || addressBar.isHttp
                                text: adBlocker.listFiles > 0
                                      ? "Filter lists: " + adBlocker.listFiles + (adBlocker.listFiles === 1 ? " file, " : " files, ")
                                        + adBlocker.listDomains.toLocaleString(Qt.locale(), "f", 0) + " domains, plus the built-in list."
                                      : "Built-in list only. Drop hosts files or Adblock Plus lists in the filter list folder to block more."
                                textFormat: Text.PlainText
                                color: theme.mutedText
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                            }

                            IconButton {
                                visible: addressBar.isHttps || addressBar.isHttp
                                Layout.fillWidth: true
                                label: "Open filter list folder"
                                accessibleName: "Open the folder the ad blocker reads filter lists from"
                                cornerRadius: appWindow.cornerRadius
                                onClicked: {
                                    siteInfoPopup.close();
                                    backend.openPath(adBlocker.listsDirectory);
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: theme.line
                                visible: siteInfoPopup.site.length > 0
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: siteInfoPopup.site.length > 0
                                text: siteInfoPopup.clearConfirm
                                      ? siteInfoPopup.clearNotice
                                      : siteInfoPopup.cookies + (siteInfoPopup.cookies === 1 ? " cookie" : " cookies") + " stored by " + siteInfoPopup.site + "."
                                textFormat: Text.PlainText
                                color: siteInfoPopup.clearConfirm ? theme.textStrong : theme.mutedText
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                            }

                            IconButton {
                                visible: siteInfoPopup.site.length > 0
                                Layout.fillWidth: true
                                label: siteInfoPopup.clearConfirm ? "Press again to clear" : "Clear cookies and site data"
                                accessibleName: siteInfoPopup.clearConfirm
                                                ? "Confirm: clear cookies and site data for " + siteInfoPopup.site
                                                : "Clear cookies and site data for " + siteInfoPopup.site
                                accessibleDescription: siteInfoPopup.clearConfirm
                                                       ? siteInfoPopup.clearNotice
                                                       : siteInfoPopup.cookies + (siteInfoPopup.cookies === 1 ? " cookie" : " cookies") + " stored. Asks once more before clearing."
                                active: siteInfoPopup.clearConfirm
                                enabled: appWindow.siteClear === null
                                cornerRadius: appWindow.cornerRadius
                                onClicked: {
                                    if (!siteInfoPopup.clearConfirm) {
                                        siteInfoPopup.clearConfirm = true;
                                        clearConfirmTimer.restart();
                                        return;
                                    }
                                    var site = siteInfoPopup.site;
                                    siteInfoPopup.close();
                                    appWindow.clearSiteData(site);
                                }
                            }

                            Timer {
                                id: clearConfirmTimer
                                interval: 5000
                                onTriggered: siteInfoPopup.clearConfirm = false
                            }
                        }
                    }

                    // Omnibox suggestions popup aligned flush with the address bar
                    Popup {
                        x: 0
                        y: addressBar.height + 4
                        width: addressBar.width
                        padding: 4
                        visible: suggestions.length > 0 && urlInput.activeFocus
                        closePolicy: Popup.NoAutoClose
                        focus: false

                        background: Rectangle {
                            color: theme.surface
                            border.color: theme.line
                            radius: appWindow.cornerRadius
                        }

                        contentItem: ListView {
                            implicitHeight: contentHeight
                            model: suggestions
                            interactive: false

                            delegate: Rectangle {
                                id: sugRow
                                required property var modelData
                                required property int index
                                width: ListView.view.width
                                height: 42
                                radius: Math.min(appWindow.cornerRadius, 6)
                                // The row Enter opens is the one picked with Up or Down. The pointer only
                                // marks a row more lightly: it can rest there by accident while typing.
                                readonly property bool tinted: index === suggestIndex || sugMouse.containsMouse
                                color: index === suggestIndex ? Qt.alpha(theme.accent, 0.22)
                                                              : (sugMouse.containsMouse ? Qt.alpha(theme.accent, 0.12) : "transparent")

                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 8

                                    Text {
                                        width: parent.width
                                        text: modelData.title
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: sugRow.tinted ? theme.onTintStrong : theme.textStrong
                                        font.pixelSize: 14
                                    }
                                    Text {
                                        width: parent.width
                                        text: modelData.url
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: sugRow.tinted ? theme.onTintMuted : theme.mutedText
                                        font.pixelSize: 14
                                    }
                                }

                                MouseArea {
                                    id: sugMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var v = currentView();
                                        if (v) {
                                            v.url = modelData.url;
                                            v.forceActiveFocus();
                                        }
                                        suggestions = [];
                                        suggestIndex = -1;
                                        urlInput.focus = false;
                                    }
                                }
                            }
                        }
                    }
                }

                // Says, in the toolbar of every private window, that nothing here is kept.
                Rectangle {
                    visible: backend.privateSession
                    Layout.preferredHeight: 26
                    Layout.preferredWidth: privateLabel.implicitWidth + 20
                    radius: 13
                    color: theme.text
                    Accessible.role: Accessible.StaticText
                    Accessible.name: "Private window: no history, cookies or site data are kept after it closes"
                    Text {
                        id: privateLabel
                        anchors.centerIn: parent
                        text: "Private"
                        color: theme.background
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                }

                IconButton {
                    icon: "sliders"
                    accessibleName: "Settings"
                    accessibleDescription: "Search engine, HTTPS-only, WebRTC, autoplay and filter lists (Ctrl+,)"
                    active: settingsVisible
                    cornerRadius: appWindow.cornerRadius
                    onClicked: toggleSettings()
                }

                IconButton {
                    icon: "key"
                    accessibleName: "Saved passwords"
                    active: passwordsVisible
                    cornerRadius: appWindow.cornerRadius
                    onClicked: togglePasswords()
                }

                // Scam check (TypeSafe) toggles the side panel
                IconButton {
                    icon: "shield"
                    accessibleName: "Scam check with TypeSafe"
                    active: scamVisible
                    cornerRadius: appWindow.cornerRadius
                    onClicked: toggleScam()
                }

                // Ask this page (DeepSeek) toggles the side panel
                IconButton {
                    icon: "chat"
                    accessibleName: "Ask DeepSeek about this page"
                    active: askVisible
                    cornerRadius: appWindow.cornerRadius
                    onClicked: toggleAsk()
                }
            }
        }

        // Subtle 2 px page load progress hairline under the toolbar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 2
            visible: !pageFullScreen
            color: theme.chrome

            Rectangle {
                height: parent.height
                width: (activeView && activeView.loading && activeView.loadProgress > 0 && activeView.loadProgress < 100)
                       ? parent.width * (activeView.loadProgress / 100.0) : 0
                color: theme.accent
                Behavior on width { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
            }
        }

        // Bookmarks Bar (Toggleable with Ctrl+B)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 34 : 0
            visible: bookmarksBarVisible && bookmarkBarItems.length > 0 && !pageFullScreen
            color: theme.chrome

            ListView {
                id: bookmarksBarList
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                orientation: ListView.Horizontal
                spacing: 8
                model: bookmarkBarItems
                clip: true

                delegate: Item {
                    id: bmDelegate
                    required property var modelData
                    height: bookmarksBarList.height
                    width: bmItem.width

                    Rectangle {
                        id: bmItem
                        readonly property var itemData: bmDelegate.modelData
                        readonly property bool isFolder: itemData.children !== undefined
                        anchors.verticalCenter: parent.verticalCenter
                        height: 28
                        width: Math.min(220, bmText.implicitWidth + 18)
                        radius: appWindow.cornerRadius
                        color: bmHover.containsMouse ? theme.surface : "transparent"
                        border.color: activeFocus ? theme.focusRing : (bmHover.containsMouse ? theme.line : "transparent")
                        activeFocusOnTab: true
                        Accessible.role: isFolder ? Accessible.Button : Accessible.Link
                        Accessible.name: (isFolder ? "Bookmark folder " : "Bookmark ") + itemData.title
                        Accessible.onPressAction: {
                            if (isFolder) openFolder();
                            else { let v = currentView(); if (v) v.url = itemData.url; }
                        }
                        // A folder's list hangs under its chip, also when opened from the keyboard.
                        function openFolder() {
                            bookmarkFolderMenu.folderItems = itemData.children || [];
                            bookmarkFolderMenu.popup(bmItem, 0, bmItem.height);
                        }
                        Keys.onPressed: function(event) {
                            if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                                if (isFolder) {
                                    openFolder();
                                } else {
                                    bookmarkContextMenu.bookmarkUrl = itemData.url;
                                    bookmarkContextMenu.popup(bmItem, 0, bmItem.height);
                                }
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Delete && !isFolder) {
                                event.accepted = true;
                                // Last: this chip is gone once the call returns.
                                appWindow.removeBookmarkWithUndo(itemData.url);
                            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                if (isFolder) {
                                    openFolder();
                                } else if (event.modifiers & Qt.ControlModifier) {
                                    newTab(itemData.url);
                                } else {
                                    let v = currentView();
                                    if (v) { v.url = itemData.url; v.forceActiveFocus(); }
                                }
                                event.accepted = true;
                            }
                        }

                        Text {
                            id: bmText
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: bmItem.isFolder ? bmItem.itemData.title + " ▾" : bmItem.itemData.title
                            textFormat: Text.PlainText
                            color: bmHover.containsMouse || bmItem.activeFocus ? theme.textStrong : theme.text
                            font.pixelSize: 14
                        }

                        MouseArea {
                            id: bmHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                            onClicked: function(mouse) {
                                if (bmItem.isFolder) {
                                    if (mouse.button === Qt.LeftButton) bmItem.openFolder();
                                } else if (mouse.button === Qt.MiddleButton || (mouse.button === Qt.LeftButton && (mouse.modifiers & Qt.ControlModifier))) {
                                    newTab(bmItem.itemData.url);
                                } else if (mouse.button === Qt.LeftButton) {
                                    let v = currentView();
                                    if (v) v.url = bmItem.itemData.url;
                                } else if (mouse.button === Qt.RightButton) {
                                    bookmarkContextMenu.bookmarkUrl = bmItem.itemData.url;
                                    bookmarkContextMenu.popup();
                                }
                            }
                        }

                        ToolTip.visible: bmHover.containsMouse && (bmText.truncated || (!bmItem.isFolder && bmItem.itemData.url))
                        ToolTip.delay: 600
                        ToolTip.text: bmItem.isFolder ? bmItem.itemData.title : (bmItem.itemData.title + "\n" + bmItem.itemData.url)
                        Component.onCompleted: {
                            const tipText = ToolTip.toolTip.contentItem as Text;
                            if (tipText)
                                tipText.textFormat = Text.PlainText;
                        }
                    }
                }
            }
        }

        // Download shelf: one row per download, with the origin, the size, and an explicit Save.
        Column {
            id: downloadsCol
            Layout.fillWidth: true
            visible: downloads.length > 0 && !pageFullScreen

            Repeater {
                model: downloads

                Rectangle {
                    id: dlRow
                    required property var modelData
                    width: downloadsCol.width
                    height: 34
                    color: theme.surface
                    border.color: theme.line

                    readonly property var req: modelData.req
                    readonly property int dlState: req.state
                    readonly property bool pending: dlState === WebEngineDownloadRequest.DownloadRequested
                    readonly property bool running: dlState === WebEngineDownloadRequest.DownloadInProgress
                    readonly property bool done: dlState === WebEngineDownloadRequest.DownloadCompleted
                    readonly property bool failed: dlState === WebEngineDownloadRequest.DownloadInterrupted
                    // The page chose the name: shown without invisible or bidi characters, left
                    // to right, elided in the middle, so its real ending is always on screen.
                    readonly property string displayName: SafeText.displayFileName(req.downloadFileName)
                    readonly property string savedPath: (req.downloadDirectory || backend.downloadDir()) + "/" + req.downloadFileName
                    // Open is offered only for a file that cannot run code or launch anything,
                    // judged from the saved file (see Backend::canOpenDownload).
                    readonly property bool openable: done && backend.canOpenDownload(savedPath)
                    readonly property string detail: {
                        if (pending)
                            return "from " + SafeText.cleanLabel(modelData.origin) + "  ·  " + appWindow.formatBytes(req.totalBytes);
                        if (running) {
                            if (req.totalBytes > 0)
                                return "downloading  ·  " + (req.receivedBytes > 0 ? appWindow.formatBytes(req.receivedBytes) : "0 B") + " of " + appWindow.formatBytes(req.totalBytes);
                            return req.receivedBytes > 0
                                   ? "downloading  ·  " + appWindow.formatBytes(req.receivedBytes)
                                   : "downloading  ·  starting…";
                        }
                        if (done)
                            return openable ? "saved to Downloads" : "saved to Downloads  ·  it can run code, so open it from the folder";
                        if (failed)
                            return "download failed" + appWindow.downloadFailureReason(req);
                        return "cancelled";
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 8

                        Text {
                            id: dlName
                            Layout.fillWidth: true
                            Layout.maximumWidth: implicitWidth
                            Layout.minimumWidth: Math.min(implicitWidth, 140)
                            elide: Text.ElideMiddle
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: theme.textStrong
                            textFormat: Text.PlainText
                            // A left-to-right mark first: the name is laid out left to right
                            // whatever script it starts with.
                            text: "\u200e" + dlRow.displayName
                            Accessible.role: Accessible.StaticText
                            Accessible.name: dlRow.displayName + ", " + dlRow.detail
                        }

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.pixelSize: 14
                            color: theme.mutedText
                            textFormat: Text.PlainText
                            text: dlRow.detail
                            Accessible.ignored: true
                        }

                        IconButton {
                            visible: dlRow.pending
                            label: "Save"
                            accessibleName: "Save this file to Downloads"
                            cornerRadius: appWindow.cornerRadius
                            onClicked: acceptDownload(dlRow.modelData)
                        }

                        IconButton {
                            visible: dlRow.running
                            label: "Cancel"
                            accessibleName: "Cancel this download"
                            cornerRadius: appWindow.cornerRadius
                            onClicked: dlRow.req.cancel()
                        }

                        IconButton {
                            visible: dlRow.openable
                            label: "Open"
                            accessibleName: "Open downloaded file " + dlRow.displayName
                            cornerRadius: appWindow.cornerRadius
                            onClicked: {
                                if (!backend.openDownload(dlRow.savedPath))
                                    backend.notice("Not opened: this file can run code. Open it from the Downloads folder.");
                            }
                        }

                        IconButton {
                            visible: dlRow.done
                            label: "Show in folder"
                            accessibleName: "Show the file in the Downloads folder"
                            cornerRadius: appWindow.cornerRadius
                            onClicked: backend.openPath(backend.downloadDir())
                        }

                        IconButton {
                            visible: dlRow.failed && appWindow.canRetryDownload(dlRow.req)
                            label: "Retry"
                            accessibleName: "Retry downloading " + dlRow.displayName
                            cornerRadius: appWindow.cornerRadius
                            onClicked: retryDownload(dlRow.modelData)
                        }

                        IconButton {
                            icon: "close"
                            buttonSize: 24
                            accessibleName: "Dismiss this download"
                            cornerRadius: appWindow.cornerRadius
                            onClicked: dismissDownload(dlRow.modelData)
                        }
                    }

                    // Thin bottom progress hairline while a download is running
                    Rectangle {
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        height: 2
                        visible: dlRow.running && dlRow.req.totalBytes > 0
                        width: dlRow.req.totalBytes > 0
                               ? parent.width * Math.max(0, Math.min(1, dlRow.req.receivedBytes / dlRow.req.totalBytes))
                               : 0
                        color: theme.accent
                        Behavior on width { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
                    }
                }
            }
        }

        // Certificate failure: the connection stays rejected, and this says which host and why.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            visible: certificateProblem !== null && activeView !== null && !activeView.certificateDismissed && !pageFullScreen
            color: theme.surface
            Accessible.role: Accessible.AlertMessage
            Accessible.name: certificateProblem ? "Certificate problem on " + certificateProblem.host : ""

            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 3
                color: theme.red
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    color: theme.textStrong
                    textFormat: Text.PlainText
                    text: certificateProblem
                          ? "Not secure: " + certificateProblem.host + " has a certificate problem ("
                            + (certificateProblem.description.length > 0 ? certificateProblem.description : "rejected") + ")."
                          : ""
                }

                IconButton {
                    icon: "close"
                    buttonSize: 24
                    accessibleName: "Dismiss the certificate warning"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: if (activeView) activeView.certificateDismissed = true
                }
            }
        }

        // HTTPS-only: the site's https failed. Nothing is loaded over http until asked.
        Rectangle {
            id: httpFallbackBar
            readonly property string fallbackUrl: activeView ? activeView.httpFallbackUrl : ""
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            visible: fallbackUrl.length > 0 && !pageFullScreen
            color: theme.surface
            Accessible.role: Accessible.AlertMessage
            Accessible.name: visible ? backend.splitUrl(fallbackUrl).host + " has no secure version" : ""

            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 3
                color: theme.red
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    color: theme.textStrong
                    textFormat: Text.PlainText
                    text: httpFallbackBar.visible
                          ? backend.splitUrl(httpFallbackBar.fallbackUrl).host + " has no secure (HTTPS) version. Over HTTP, others on the network can read and change the page."
                          : ""
                }

                IconButton {
                    label: "Continue over HTTP"
                    accessibleName: "Load " + backend.splitUrl(httpFallbackBar.fallbackUrl).host + " over HTTP for this session"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: {
                        const v = activeView;
                        if (!v)
                            return;
                        const target = v.httpFallbackUrl;
                        adBlocker.allowHttp(target);
                        v.httpFallbackUrl = "";
                        v.url = target;
                        Qt.callLater(focusPage);
                    }
                }

                IconButton {
                    icon: "close"
                    buttonSize: 24
                    accessibleName: "Dismiss"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: {
                        if (activeView)
                            activeView.httpFallbackUrl = "";
                        Qt.callLater(focusPage);
                    }
                }
            }
        }

        // Permission prompt for the current tab only
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            visible: currentPermission !== null && !pageFullScreen
            color: theme.surface
            Accessible.role: Accessible.AlertMessage
            Accessible.name: currentPermission ? currentPermission.origin.toString().replace(/\/$/, "") + " wants access to " + permissionLabel(currentPermission.permissionType) : ""

            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 3
                color: theme.accent
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: theme.textStrong
                    font.pixelSize: 14
                    text: currentPermission ? currentPermission.origin.toString().replace(/\/$/, "") + " wants access to " + permissionLabel(currentPermission.permissionType) : ""
                    textFormat: Text.PlainText
                }

                IconButton {
                    Layout.preferredHeight: 24
                    label: "Allow"
                    accessibleName: "Allow this site the requested access"
                    onClicked: answerPermission(true)
                }

                IconButton {
                    Layout.preferredHeight: 24
                    label: "Deny"
                    accessibleName: "Deny this site the requested access"
                    onClicked: answerPermission(false)
                }
            }
        }

        // Multi-account login picker bar when more than one saved login matches this site
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            visible: accountChoices !== null && accountChoices.view === activeView && !pageFullScreen
            color: theme.surface
            Accessible.role: Accessible.AlertMessage
            Accessible.name: "Choose a saved account to fill"

            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 3
                color: theme.accent
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 8

                Text {
                    color: theme.textStrong
                    font.pixelSize: 14
                    text: "Fill saved login:"
                }

                Repeater {
                    model: accountChoices ? accountChoices.accounts.slice(0, 5) : []

                    IconButton {
                        required property var modelData
                        buttonSize: 24
                        label: modelData.username.length > 0 ? modelData.username : "Saved login"
                        active: true
                        cornerRadius: appWindow.cornerRadius
                        accessibleName: "Fill login for " + (modelData.username.length > 0 ? modelData.username : "this site")
                        onClicked: pickAccount(modelData.id)
                    }
                }

                Item { Layout.fillWidth: true }

                IconButton {
                    icon: "close"
                    buttonSize: 24
                    accessibleName: "Dismiss account choices"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: accountChoices = null
                }
            }
        }

        // Offer to save the login that was just used
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            visible: pendingLogin !== null && pendingLogin.ready && pendingLogin.view === activeView && !pageFullScreen
            color: theme.surface
            Accessible.role: Accessible.AlertMessage
            Accessible.name: pendingLogin && pendingLogin.ready ? appWindow.loginOfferText(pendingLogin) : ""

            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: 3
                color: theme.accent
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: theme.textStrong
                    font.pixelSize: 14
                    textFormat: Text.PlainText
                    text: appWindow.loginOfferText(pendingLogin)
                }

                Repeater {
                    model: [
                        { label: pendingLogin && pendingLogin.state === "update" ? "Update" : "Save", action: "save", primary: true },
                        { label: "Never", action: "never", primary: false },
                        { label: "Not now", action: "dismiss", primary: false }
                    ]

                    IconButton {
                        required property var modelData
                        buttonSize: 24
                        label: modelData.label
                        active: modelData.primary
                        accessibleName: modelData.label + " this login"
                        onClicked: answerLogin(modelData.action)
                    }
                }
            }
        }

        // Find in page (Ctrl+F)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            visible: findVisible && !pageFullScreen
            color: theme.chrome

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 6

                TextField {
                    id: findInput
                    Accessible.name: "Find in page"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 260
                    Layout.maximumWidth: 260
                    Layout.minimumWidth: 100
                    placeholderText: "Find in page"
                    placeholderTextColor: theme.mutedText
                    color: theme.textStrong
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 14
                    selectByMouse: true
                    background: Rectangle {
                        radius: appWindow.cornerRadius
                        color: theme.surface
                        border.color: findStatus === "No matches" ? theme.red : (findInput.activeFocus ? theme.focusRing : theme.inputBorder)
                    }
                    onTextChanged: runFind(false)
                    onAccepted: runFind(false)
                    Keys.onPressed: function(event) {
                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && (event.modifiers & Qt.ShiftModifier)) {
                            runFind(true);
                            event.accepted = true;
                        }
                    }
                }

                IconButton {
                    label: "Aa"
                    buttonSize: 24
                    active: findCaseSensitive
                    accessibleName: findCaseSensitive ? "Match case, on" : "Match case, off"
                    accessibleDescription: "Toggle case-sensitive search in page"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: {
                        findCaseSensitive = !findCaseSensitive;
                        if (findInput.text.length > 0)
                            runFind(false);
                    }
                }

                IconButton {
                    icon: "up"
                    buttonSize: 24
                    accessibleName: "Previous match"
                    cornerRadius: appWindow.cornerRadius
                    enabled: findInput.text.length > 0
                    opacity: enabled ? 1.0 : 0.4
                    onClicked: runFind(true)
                }

                IconButton {
                    icon: "down"
                    buttonSize: 24
                    accessibleName: "Next match"
                    cornerRadius: appWindow.cornerRadius
                    enabled: findInput.text.length > 0
                    opacity: enabled ? 1.0 : 0.4
                    onClicked: runFind(false)
                }

                Text {
                    text: findStatus
                    textFormat: Text.PlainText
                    Accessible.role: Accessible.StaticText
                    Accessible.name: findStatus === "" ? "" : "Find: " + findStatus
                    color: findStatus === "No matches" ? theme.red : theme.text
                    font.pixelSize: 14
                }

                Item { Layout.fillWidth: true }

                IconButton {
                    icon: "close"
                    accessibleName: "Close find bar"
                    cornerRadius: appWindow.cornerRadius
                    onClicked: closeFind()
                }
            }
        }

        // Main Content Area: WebEngine Views & Side Assistant Panel
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            RowLayout {
                anchors.fill: parent
                spacing: 0

                // WebEngine Views Container
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Repeater {
                        id: webViewRepeater
                        model: tabsModel

                        WebEngineView {
                            id: webView
                            anchors.fill: parent
                            visible: index === currentTabIndex && !clearing
                            // Clear site data discards the tab (no unload handler runs, so the
                            // page cannot write its data back) while its site is cleared.
                            property bool clearing: false
                            // Kept running (even hidden) while its service workers are removed.
                            property bool unregistering: false
                            // Non-active restored tabs defer loading until first shown (plain flags, not bindings).
                            property bool deferredLoad: false
                            // Discarded by a clear, manual unload, or deferred startup: reloads when shown.
                            property bool discarded: false
                            onVisibleChanged: {
                                if (visible) {
                                    discarded = false;
                                    if (deferredLoad) {
                                        deferredLoad = false;
                                        url = model.url;
                                    }
                                    if (index < tabsModel.count && model.unloaded)
                                        tabsModel.setProperty(index, "unloaded", false);
                                }
                            }
                            // This tab's last find answer, shown again when the tab is shown: { text, status, caseSensitive }.
                            property var findResult: null
                            // This tab's own permission request, if the page is asking.
                            property var permissionRequest: null
                            // Set when QtWebEngine rejected a certificate while this tab was loading.
                            property var certificateProblem: null
                            // The banner can be closed; the lock stays red until the next load.
                            property bool certificateDismissed: false
                            // Set when the renderer died; the overlay below explains it.
                            property bool crashed: false
                            // HTTPS-only: the http address this tab asked for, when its https try
                            // failed. The bar above the page offers to load it anyway.
                            property string httpFallbackUrl: ""
                            // The last load ended in a network or certificate error (Chromium's error page).
                            property bool loadFailed: false
                            property int crashStatus: 0
                            property int crashExitCode: 0
                            property var devToolsWindow: null
                            // Hidden tabs freeze so memory and CPU do not grow with tab count,
                            // but a tab that has been making sound or has DevTools open stays Active.
                            // QtWebEngine refuses to discard a page that is still shown, so the
                            // discard waits on `visible` itself, not on the flag that hides it.
                            lifecycleState: (clearing || discarded) && !visible ? WebEngineView.LifecycleState.Discarded
                                            : visible || recentlyAudible || unregistering || devToolsWindow !== null ? WebEngineView.LifecycleState.Active
                                            : WebEngineView.LifecycleState.Frozen
                            // Load the first address once; a binding would re-fetch (as GET) every page the tab reaches.
                            Component.onCompleted: {
                                if (model.unloaded === true && index !== currentTabIndex) {
                                    deferredLoad = true;
                                    discarded = true;
                                } else {
                                    url = model.url;
                                }
                            }
                            profile: appProfile
                            userScripts.collection: pageScripts.concat(homeThemeScript)

                            // Popup blocker: windows open only from a click or key press.
                            settings.javascriptCanOpenWindows: false
                            settings.localContentCanAccessFileUrls: false
                            settings.playbackRequiresUserGesture: prefs.blockAutoplay
                            settings.webRTCPublicInterfacesOnly: prefs.webrtcPublicOnly
                            // Off by default in QtWebEngine: without it a video's fullscreen button does nothing.
                            settings.fullScreenSupportEnabled: true
                            settings.webGLEnabled: true
                            settings.accelerated2dCanvasEnabled: true
                            settings.dnsPrefetchEnabled: true

                            onUrlChanged: {
                                const u = url.toString();
                                if (u.length > 0 && index < tabsModel.count)
                                    tabsModel.setProperty(index, "url", u);
                                if (index === currentTabIndex)
                                    syncUrlField();
                                applySiteZoom(webView);
                                sessionSaveTimer.restart();
                            }

                            onLinkHovered: function(hoveredUrl) {
                                if (index === currentTabIndex)
                                    appWindow.hoveredLinkUrl = hoveredUrl ? hoveredUrl.toString() : "";
                            }

                            onJavaScriptConsoleMessage: function(level, message, line, source) { loginMessage(webView, message, false); }

                            onIconChanged: {
                                if (index < tabsModel.count)
                                    tabsModel.setProperty(index, "icon", icon.toString());
                            }

                            onTitleChanged: {
                                if (!loading)
                                    backend.recordVisit(url.toString(), title);
                                if (index < tabsModel.count)
                                    tabsModel.setProperty(index, "title", title);
                            }

                            onLoadingChanged: function(loadRequest) {
                                if (loadRequest.status === WebEngineView.LoadStartedStatus) {
                                    if (index === currentTabIndex)
                                        appWindow.hoveredLinkUrl = "";
                                    // A reload by any route brings a crashed tab back: drop its overlay.
                                    webView.crashed = false;
                                    // The last find answer was about the page that is going away.
                                    webView.findResult = null;
                                    // A conversation is about one page: loading another starts over. Only
                                    // a real load counts; pushState and #anchors do not come through here.
                                    if (index === currentTabIndex && askUrl.length > 0
                                            && loadRequest.url.toString().split("#")[0] !== askUrl.split("#")[0])
                                        resetAskConversation();
                                    webView.certificateProblem = null;
                                    webView.certificateDismissed = false;
                                    webView.httpFallbackUrl = "";
                                    webView.loadFailed = false;
                                    // A question the last page asked must not be answered for the next one.
                                    if (webView.permissionRequest) {
                                        webView.permissionRequest.deny();
                                        webView.permissionRequest.reset();
                                        webView.permissionRequest = null;
                                    }
                                    adBlocker.resetBlockedCount(loadRequest.url.toString());
                                    if (pendingLogin && pendingLogin.view === webView)
                                        pendingLogin = Object.assign({}, pendingLogin, { navigated: true });
                                    // The account chooser belongs to the page that asked; the next page asks again.
                                    if (accountChoices && accountChoices.view === webView)
                                        accountChoices = null;
                                    if (hintsActive && hintsView === webView)
                                        closeHints(false);
                                }
                                // An upgraded page whose https did not answer, or answered with a bad
                                // certificate or a redirect back to http: offer the http page.
                                if (loadRequest.status === WebEngineView.LoadFailedStatus
                                        && loadRequest.errorDomain !== WebEngineView.HttpErrorDomain) {
                                    // A stopped load (Esc, or a new address typed) is not a broken page.
                                    if (loadRequest.errorCode !== -3)
                                        webView.loadFailed = true;
                                    const fallback = adBlocker.httpFallback(loadRequest.url.toString());
                                    if (fallback.length > 0)
                                        webView.httpFallbackUrl = fallback;
                                }
                                if (loadRequest.status === WebEngineView.LoadSucceededStatus) {
                                    applyHomeTheme(webView);
                                    applySiteZoom(webView);
                                    backend.recordVisit(url.toString(), title);
                                }
                                if (index < tabsModel.count) {
                                    tabsModel.setProperty(index, "loading", loadRequest.status === WebEngineView.LoadStartedStatus);
                                }
                            }

                            onNavigationRequested: function(request) {
                                if (webView.url.toString() === backend.homeUrl) {
                                    const targetStr = request.url.toString();
                                    if (targetStr.indexOf("nd_home=1") >= 0) {
                                        const qMatch = targetStr.match(/[?&]q=([^&]*)/);
                                        if (qMatch) {
                                            request.reject();
                                            let raw = qMatch[1].replace(/\+/g, " ");
                                            try { raw = decodeURIComponent(raw); } catch (e) {}
                                            const normalized = backend.normalizeUrl(raw);
                                            Qt.callLater(function() { webView.url = normalized; });
                                        }
                                    }
                                }
                            }

                            onRecentlyAudibleChanged: {
                                if (index < tabsModel.count)
                                    tabsModel.setProperty(index, "audible", recentlyAudible);
                            }

                            onAudioMutedChanged: {
                                if (index < tabsModel.count)
                                    tabsModel.setProperty(index, "muted", audioMuted);
                            }

                            onPdfPrintingFinished: function(filePath, success) {
                                backend.notice(success ? "Saved " + filePath.split("/").pop() + " to Downloads" : "Could not save the PDF");
                            }

                            onFindTextFinished: function(result) {
                                // Clearing the search answers too, with 0 matches: that is not "No matches".
                                if (index === currentTabIndex && findVisible && findInput.text.length > 0) {
                                    findStatus = result.numberOfMatches > 0
                                        ? result.activeMatch + " of " + result.numberOfMatches
                                        : "No matches";
                                    findResult = { text: findInput.text, status: findStatus, caseSensitive: findCaseSensitive };
                                }
                            }

                            // Keep rejecting a bad certificate, but say so instead of failing silently.
                            onCertificateError: function(error) {
                                error.rejectCertificate();
                                var failedUrl = error.url.toString();
                                // The person asked for http and the browser tried https: this is the
                                // https try failing, not a site whose certificate went bad.
                                const fallback = adBlocker.httpFallback(failedUrl);
                                if (fallback.length > 0) {
                                    webView.httpFallbackUrl = fallback;
                                    return;
                                }
                                webView.certificateDismissed = false;
                                webView.certificateProblem = { host: backend.splitUrl(failedUrl).host || failedUrl,
                                                               description: error.description };
                            }

                            onRenderProcessTerminated: function(status, exitCode) {
                                webView.crashed = status !== WebEngineView.NormalTerminationStatus;
                                webView.crashStatus = status;
                                webView.crashExitCode = exitCode;
                                if (hintsView === webView) {
                                    hintsView = null;
                                    closeHints(false);
                                }
                            }

                            onPermissionRequested: function(permission) {
                                // QtWebEngine has no location service key, so a grant could never produce a position.
                                if (permission.permissionType === WebEnginePermission.PermissionType.Geolocation) {
                                    permission.deny();
                                    permission.reset();
                                    return;
                                }
                                // One live request per tab: a newer one answers the older one No.
                                if (webView.permissionRequest) {
                                    webView.permissionRequest.deny();
                                    webView.permissionRequest.reset();
                                }
                                webView.permissionRequest = permission;
                            }

                            onFullScreenRequested: function(request) {
                                // Only the tab on screen may take the whole screen.
                                if (request.toggleOn && index !== currentTabIndex) {
                                    request.reject();
                                    return;
                                }
                                request.accept();
                                fullScreenView = request.toggleOn ? webView : null;
                                pageFullScreen = request.toggleOn;
                                appWindow.visibility = request.toggleOn ? Window.FullScreen : Window.Windowed;
                            }

                            onNewWindowRequested: function(request) {
                                if (request.destination === WebEngineNewWindowRequest.InNewDialog ||
                                    request.destination === WebEngineNewWindowRequest.InNewWindow) {
                                    let w = popupComponent.createObject(appWindow, {
                                        width: request.requestedGeometry.width > 200 ? request.requestedGeometry.width : 580,
                                        height: request.requestedGeometry.height > 200 ? request.requestedGeometry.height : 680,
                                        openerView: webView
                                    });
                                    if (w) {
                                        request.openIn(w.webView);
                                        w.show();
                                        return;
                                    }
                                }
                                // Keep window.opener, postMessage and POST bodies: hand the
                                // request to a real new view instead of re-navigating by URL.
                                openRequestInTab(request,
                                                 request.destination === WebEngineNewWindowRequest.InNewBackgroundTab,
                                                 webView);
                            }

                            // Custom Right-Click Context Menu for Native Wayland Link Handling
                            onContextMenuRequested: function(request) {
                                request.accepted = true;
                                pageContextMenu.targetView = webView;
                                pageContextMenu.linkUrl = request.linkUrl.toString();
                                pageContextMenu.mediaUrl = request.mediaUrl.toString();
                                pageContextMenu.mediaType = request.mediaType;
                                pageContextMenu.selectedText = request.selectedText || "";
                                pageContextMenu.hasSelection = request.selectedText.length > 0;
                                pageContextMenu.canCut = (request.editFlags & ContextMenuRequest.CanCut) !== 0;
                                pageContextMenu.canPaste = (request.editFlags & ContextMenuRequest.CanPaste) !== 0;
                                // The page's own position: right for the Menu key as well as the mouse.
                                pageContextMenu.popup(webView, request.position.x, request.position.y);
                            }
                        }
                    }

                    // A dead renderer used to leave a blank tab with no explanation.
                    Rectangle {
                        anchors.fill: parent
                        id: crashOverlay
                        visible: activeView !== null && activeView.crashed
                        color: theme.background
                        focus: visible
                        Keys.onReturnPressed: appWindow.reloadCrashedTab()

                        ColumnLayout {
                            anchors.centerIn: parent
                            width: Math.min(420, parent.width - 40)
                            spacing: 12

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                color: theme.textStrong
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                text: "This page stopped"
                            }

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                color: theme.text
                                font.pixelSize: 14
                                text: activeView
                                      ? "The renderer behind this tab ended (status " + activeView.crashStatus
                                        + ", exit code " + activeView.crashExitCode + "). Reload to try again."
                                      : ""
                            }

                            IconButton {
                                Layout.alignment: Qt.AlignHCenter
                                label: "Reload"
                                accessibleName: "Reload this page"
                                cornerRadius: appWindow.cornerRadius
                                onClicked: appWindow.reloadCrashedTab()
                            }
                        }
                    }

                    // Quiet bottom-left hovered link URL preview (zero layout shift, below popups/panels).
                    Rectangle {
                        id: linkHoverPill
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.leftMargin: 8
                        anchors.bottomMargin: 8
                        z: 5
                        visible: appWindow.hoveredLinkUrl.length > 0 && !pageFullScreen && !(activeView && activeView.crashed)
                        width: Math.min(parent.width * 0.65, linkHoverText.implicitWidth + 16)
                        height: 24
                        radius: Math.min(appWindow.cornerRadius, 6)
                        color: theme.surface
                        border.color: theme.line
                        border.width: 1

                        Text {
                            id: linkHoverText
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            verticalAlignment: Text.AlignVCenter
                            text: appWindow.hoveredLinkUrl
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            color: theme.text
                            font.pixelSize: 14
                        }
                    }
                }

                // History side panel (Ctrl+H)
                Rectangle {
                    Layout.preferredWidth: Math.min(360, parent.width * 0.4)
                    Layout.fillHeight: true
                    visible: historyVisible && !pageFullScreen
                    color: theme.surface
                    border.color: theme.line

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: "History"
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                color: theme.textStrong
                                Layout.fillWidth: true
                            }

                            Text {
                                text: "Clear all"
                                Accessible.role: Accessible.Button
                                Accessible.name: "Clear all history"
                                Accessible.onPressAction: appWindow.clearHistoryWithUndo()
                                activeFocusOnTab: true
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                font.underline: activeFocus
                                color: theme.linkText
                                visible: historyItems.length > 0
                                Keys.onPressed: function(event) {
                                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                        appWindow.clearHistoryWithUndo();
                                        event.accepted = true;
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    anchors.margins: -6
                                    onClicked: appWindow.clearHistoryWithUndo()
                                }
                            }

                            // Stays while any clear can be undone, after the toast is gone.
                            IconButton {
                                visible: backend.canUndoClearHistory
                                label: "Undo clear"
                                buttonSize: 24
                                accessibleName: "Undo the last clear of the history"
                                cornerRadius: appWindow.cornerRadius
                                onClicked: appWindow.undoHistoryClear()
                            }

                            IconButton {
                                icon: "close"
                                buttonSize: 24
                                accessibleName: "Close history"
                                cornerRadius: appWindow.cornerRadius
                                onClicked: historyVisible = false
                            }
                        }

                        TextField {
                            id: historySearch
                            Accessible.name: "Search history"
                            Layout.fillWidth: true
                            placeholderText: "Search history"
                            placeholderTextColor: theme.mutedText
                            color: theme.textStrong
                            selectionColor: theme.accent
                            selectedTextColor: theme.accentForeground
                            font.pixelSize: 14
                            selectByMouse: true
                            background: Rectangle {
                                radius: appWindow.cornerRadius
                                color: theme.chrome
                                border.color: historySearch.activeFocus ? theme.focusRing : theme.inputBorder
                            }
                            onTextChanged: refreshHistory()
                            Keys.onDownPressed: {
                                if (historyItems.length > 0) {
                                    historyList.currentIndex = 0;
                                    historyList.forceActiveFocus();
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: historyItems.length === 0
                            text: historySearch.text.length > 0 ? "Nothing matches."
                                : (backend.canUndoClearHistory ? "History cleared. Undo clear brings it back." : "No history yet.")
                            color: theme.mutedText
                            font.pixelSize: 14
                        }

                        ListView {
                            id: historyList
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            model: historyItems
                            spacing: 2
                            currentIndex: -1
                            Accessible.role: Accessible.List
                            Accessible.name: "History entries"
                            Keys.onUpPressed: {
                                if (currentIndex > 0) {
                                    currentIndex--;
                                } else {
                                    currentIndex = -1;
                                    historySearch.forceActiveFocus();
                                }
                            }
                            Keys.onDownPressed: if (currentIndex < historyItems.length - 1) currentIndex++
                            // Ctrl+Enter opens the entry in a new tab. These two handlers run before
                            // Keys.onPressed, so the modifier has to be read here.
                            Keys.onReturnPressed: function(event) { openHistory(currentIndex, (event.modifiers & Qt.ControlModifier) !== 0); }
                            Keys.onEnterPressed: function(event) { openHistory(currentIndex, (event.modifiers & Qt.ControlModifier) !== 0); }

                            delegate: Rectangle {
                                id: histRow
                                readonly property bool tinted: histHover.containsMouse || ListView.isCurrentItem
                                width: ListView.view.width
                                height: 46
                                radius: Math.min(appWindow.cornerRadius, 6)
                                color: tinted ? Qt.alpha(theme.accent, 0.18) : "transparent"

                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 8

                                    Text {
                                        width: parent.width
                                        text: modelData.title
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: histRow.tinted ? theme.onTintStrong : theme.textStrong
                                        font.pixelSize: 14
                                    }
                                    Text {
                                        width: parent.width
                                        text: Qt.formatDateTime(new Date(modelData.time * 1000), "MMM d, HH:mm") + "  " + modelData.url
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: histRow.tinted ? theme.onTintMuted : theme.mutedText
                                        font.pixelSize: 14
                                    }
                                }

                                MouseArea {
                                    id: histHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                    onClicked: function(mouse) {
                                        var inNewTab = mouse.button === Qt.MiddleButton || (mouse.modifiers & Qt.ControlModifier);
                                        openHistory(index, inNewTab);
                                    }
                                }
                            }
                        }
                    }
                }

                PasswordsPanel {
                    id: passwordsPanel
                    Layout.preferredWidth: Math.min(360, parent.width * 0.4)
                    Layout.fillHeight: true
                    visible: passwordsVisible && !pageFullScreen
                    cornerRadius: appWindow.cornerRadius
                    onCloseRequested: passwordsVisible = false
                }

                SettingsPanel {
                    id: settingsPanel
                    Layout.preferredWidth: Math.min(360, parent.width * 0.4)
                    Layout.fillHeight: true
                    visible: settingsVisible && !pageFullScreen
                    cornerRadius: appWindow.cornerRadius
                    onCloseRequested: settingsVisible = false
                }

                // Scam check side panel: TypeSafe Jev.
                // The badge names the destination, because page text leaves the machine.
                Rectangle {
                    Layout.preferredWidth: Math.min(360, parent.width * 0.4)
                    Layout.fillHeight: true
                    visible: scamVisible && !pageFullScreen
                    color: theme.surface
                    border.color: theme.line
                    border.width: 1
                    Accessible.role: Accessible.Pane
                    Accessible.name: "Scam check"

                    // In a short window the content scrolls as a whole.
                    PanelScroller {
                        id: scamScroller
                        anchors.fill: parent
                        anchors.margins: 14
                        content: scamContent
                    }

                    ColumnLayout {
                        id: scamContent
                        parent: scamScroller.contentItem
                        width: scamScroller.width
                        height: scamScroller.contentHeight
                        spacing: 12

                        // Header
                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: "Scam check"
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                color: theme.textStrong
                                Layout.fillWidth: true
                            }

                            IconButton {
                                icon: "close"
                                buttonSize: 24
                                accessibleName: "Close scam check"
                                cornerRadius: appWindow.cornerRadius
                                onClicked: scamVisible = false
                            }
                        }

                        // What leaves the machine, and where it goes.
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(28, scamBadgeText.implicitHeight + 12)
                            radius: appWindow.cornerRadius
                            color: Qt.alpha(theme.chrome, 0.7)

                            Text {
                                id: scamBadgeText
                                anchors.centerIn: parent
                                width: parent.width - 16
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: backend.hasJevKey
                                      ? "Sends this page's text to TypeSafe (api.typesafe.ai, jev-latest)"
                                      : "TYPESAFE_API_KEY is not set, so the check is off"
                                font.pixelSize: 14
                                color: theme.text
                            }
                        }

                        // Check / Cancel button (keyboard accessible)
                        Rectangle {
                            id: scamActionBtn
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            visible: backend.hasJevKey
                            radius: appWindow.cornerRadius
                            color: checkHover.pressed
                                   ? Qt.alpha(theme.accent, 0.3)
                                   : (checkHover.containsMouse ? theme.chrome : Qt.alpha(theme.chrome, 0.6))
                            border.color: activeFocus ? theme.focusRing : theme.line
                            activeFocusOnTab: true
                            Accessible.role: Accessible.Button
                            Accessible.name: scamBusy ? "Cancel scam check" : "Check this page for scam signals"
                            Accessible.onPressAction: scamBusy ? cancelScamCheck() : runScamCheck()
                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                    if (scamBusy) cancelScamCheck(); else runScamCheck();
                                    event.accepted = true;
                                }
                            }

                            Text {
                                anchors.centerIn: parent
                                text: scamBusy ? "Cancel check" : "Check this page"
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                color: checkHover.pressed ? theme.onTintStrong : (scamBusy ? theme.red : theme.textStrong)
                            }

                            MouseArea {
                                id: checkHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: if (scamBusy) cancelScamCheck(); else runScamCheck()
                            }
                        }

                        // Structured risk meter bars for the latest verdict
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: scamScoresCol.implicitHeight + 16
                            visible: scamScores !== null
                            radius: appWindow.cornerRadius
                            color: theme.chrome
                            border.color: theme.line

                            ColumnLayout {
                                id: scamScoresCol
                                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    color: scamScores && (scamScores.imp >= 70 || scamScores.press >= 70) ? theme.red : theme.green
                                    text: scamScores ? scamScores.verdict : ""
                                }

                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    font.pixelSize: 14
                                    color: theme.mutedText
                                    text: scamScores ? scamScores.host : ""
                                    textFormat: Text.PlainText
                                }

                                Repeater {
                                    model: scamScores ? [
                                        { label: "Impersonation", pct: scamScores.imp },
                                        { label: "Credentials", pct: scamScores.cred },
                                        { label: "Pressure / urgency", pct: scamScores.press }
                                    ] : []

                                    ColumnLayout {
                                        id: meterRow
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: 3

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                Layout.fillWidth: true
                                                text: meterRow.modelData.label
                                                color: theme.text
                                                font.pixelSize: 14
                                            }
                                            Text {
                                                text: meterRow.modelData.pct + "%"
                                                color: meterRow.modelData.pct >= 70 ? theme.red : (meterRow.modelData.pct >= 40 ? theme.linkText : theme.green)
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 5
                                            radius: 2
                                            color: theme.surface

                                            Rectangle {
                                                height: parent.height
                                                width: parent.width * Math.max(0, Math.min(100, meterRow.modelData.pct)) / 100.0
                                                radius: 2
                                                color: meterRow.modelData.pct >= 70 ? theme.red : (meterRow.modelData.pct >= 40 ? theme.accent : theme.green)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Verdict log
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 96
                            radius: appWindow.cornerRadius
                            color: theme.chrome
                            border.color: theme.line
                            clip: true

                            ScrollView {
                                anchors.fill: parent
                                anchors.margins: 8

                                TextArea {
                                    id: scamOutput
                                    Accessible.name: "Scam check result"
                                    readOnly: true
                                    wrapMode: TextArea.Wrap
                                    textFormat: TextEdit.PlainText
                                    color: theme.textStrong
                                    font.pixelSize: 14
                                    text: ""
                                    onTextChanged: cursorPosition = length
                                }
                            }
                        }
                    }
                }

                // Ask this page side panel (DeepSeek)
                Rectangle {
                    Layout.preferredWidth: Math.min(360, parent.width * 0.4)
                    Layout.fillHeight: true
                    visible: askVisible && !pageFullScreen
                    color: theme.surface
                    border.color: theme.line
                    border.width: 1
                    Accessible.role: Accessible.Pane
                    Accessible.name: "Ask this page"

                    // In a short window the content scrolls as a whole.
                    PanelScroller {
                        id: askScroller
                        anchors.fill: parent
                        anchors.margins: 14
                        content: askContent
                    }

                    ColumnLayout {
                        id: askContent
                        parent: askScroller.contentItem
                        width: askScroller.width
                        height: askScroller.contentHeight
                        spacing: 12

                        // Header
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                text: "Ask this page"
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                color: theme.textStrong
                                Layout.fillWidth: true
                            }

                            IconButton {
                                label: "New chat"
                                buttonSize: 24
                                accessibleName: "New chat"
                                cornerRadius: appWindow.cornerRadius
                                enabled: askMessages.length > 0 || askTurnsModel.count > 0 || askBusy
                                opacity: enabled ? 1.0 : 0.4
                                onClicked: resetAskConversation()
                            }

                            IconButton {
                                icon: "close"
                                buttonSize: 24
                                accessibleName: "Close ask panel"
                                cornerRadius: appWindow.cornerRadius
                                onClicked: askVisible = false
                            }
                        }

                        // What leaves the machine, and where it goes.
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.max(28, askBadgeText.implicitHeight + 12)
                            radius: appWindow.cornerRadius
                            color: Qt.alpha(theme.chrome, 0.7)

                            Text {
                                id: askBadgeText
                                anchors.centerIn: parent
                                width: parent.width - 16
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: backend.hasDeepSeekKey
                                      ? "Sends this page's text and your question to DeepSeek (api.deepseek.com, deepseek-flash)."
                                      : "Set DEEPSEEK_API_KEY in your shell to use this."
                                font.pixelSize: 14
                                color: theme.text
                            }
                        }

                        // Quick prompts
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    {
                                        label: "Summarize",
                                        name: "Summarize this page",
                                        action: "prompt",
                                        prompt: "Summarize this page in a few short paragraphs, then list the key points."
                                    },
                                    {
                                        label: "Key points",
                                        name: "List key points of this page",
                                        action: "prompt",
                                        prompt: "List the key points of this page as short bullet lines starting with -."
                                    },
                                    {
                                        label: "Selection",
                                        name: "Explain selected text on this page",
                                        action: "selection",
                                        prompt: ""
                                    }
                                ]

                                Rectangle {
                                    id: quickBtn
                                    required property var modelData
                                    Layout.fillWidth: true
                                    height: 34
                                    enabled: backend.hasDeepSeekKey && !askBusy
                                    opacity: enabled ? 1.0 : 0.4
                                    radius: appWindow.cornerRadius
                                    color: quickHover.pressed && enabled
                                           ? Qt.alpha(theme.accent, 0.3)
                                           : (quickHover.containsMouse && enabled ? theme.chrome : Qt.alpha(theme.chrome, 0.6))
                                    border.color: activeFocus ? theme.focusRing : theme.line

                                    activeFocusOnTab: enabled
                                    Accessible.role: Accessible.Button
                                    Accessible.name: quickBtn.modelData.name
                                    Accessible.onPressAction: {
                                        if (!quickBtn.enabled) return;
                                        if (quickBtn.modelData.action === "selection") askAboutSelection();
                                        else askAboutPage(quickBtn.modelData.prompt);
                                    }
                                    Keys.onPressed: function(event) {
                                        if (quickBtn.enabled && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
                                            if (quickBtn.modelData.action === "selection") askAboutSelection();
                                            else askAboutPage(quickBtn.modelData.prompt);
                                            event.accepted = true;
                                        }
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        text: quickBtn.modelData.label
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        color: quickHover.pressed && quickBtn.enabled ? theme.onTintStrong : theme.textStrong
                                    }

                                    MouseArea {
                                        id: quickHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: quickBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        onClicked: {
                                            if (quickBtn.modelData.action === "selection") askAboutSelection();
                                            else askAboutPage(quickBtn.modelData.prompt);
                                        }
                                    }
                                }
                            }
                        }

                        // Structured conversation list with per-reply Copy button
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 120
                            radius: appWindow.cornerRadius
                            color: theme.chrome
                            border.color: theme.line
                            clip: true

                            ListView {
                                id: askList
                                anchors.fill: parent
                                anchors.margins: 8
                                model: askTurnsModel
                                spacing: 8
                                clip: true
                                Accessible.role: Accessible.List
                                Accessible.name: "Conversation"

                                delegate: Rectangle {
                                    id: turnCard
                                    required property string role
                                    required property string content
                                    width: ListView.view.width
                                    height: turnCol.implicitHeight + 16
                                    radius: Math.min(appWindow.cornerRadius, 6)
                                    color: turnCard.role === "user"
                                           ? Qt.alpha(theme.accent, 0.14)
                                           : (turnCard.role === "error" ? Qt.alpha(theme.red, 0.14) : theme.surface)
                                    border.color: turnCard.role === "error" ? theme.red : theme.line

                                    ColumnLayout {
                                        id: turnCol
                                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
                                        spacing: 4

                                        RowLayout {
                                            Layout.fillWidth: true

                                            Text {
                                                Layout.fillWidth: true
                                                text: turnCard.role === "user" ? "You" : (turnCard.role === "error" ? "Error" : "DeepSeek")
                                                // The question and the error card are tinted; the answer card is not.
                                                color: turnCard.role === "error" ? theme.onTintRed
                                                       : (turnCard.role === "user" ? theme.onTintMuted : theme.mutedText)
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }

                                            IconButton {
                                                visible: turnCard.role === "assistant" && turnCard.content.length > 0 && turnCard.content !== "…"
                                                icon: "copy"
                                                buttonSize: 24
                                                cornerRadius: appWindow.cornerRadius
                                                accessibleName: "Copy answer"
                                                onClicked: {
                                                    backend.copyText(turnCard.content);
                                                    backend.notice("Answer copied");
                                                }
                                            }
                                        }

                                        TextEdit {
                                            Layout.fillWidth: true
                                            readOnly: true
                                            selectByMouse: true
                                            wrapMode: TextEdit.Wrap
                                            textFormat: TextEdit.PlainText
                                            color: turnCard.role === "error" ? theme.onTintRed
                                                   : (turnCard.role === "user" ? theme.onTintStrong : theme.textStrong)
                                            selectionColor: theme.accent
                                            selectedTextColor: theme.accentForeground
                                            font.pixelSize: 14
                                            text: turnCard.content
                                        }
                                    }
                                }
                            }
                        }

                        // Question input and Send/Stop button
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            TextField {
                                id: askInput
                                Layout.fillWidth: true
                                implicitHeight: 32
                                Accessible.name: "Question"
                                enabled: backend.hasDeepSeekKey
                                opacity: enabled ? 1.0 : 0.4
                                placeholderText: "Ask about this page…"
                                placeholderTextColor: theme.mutedText
                                color: theme.textStrong
                                selectionColor: theme.accent
                                selectedTextColor: theme.accentForeground
                                font.pixelSize: 14
                                selectByMouse: true
                                background: Rectangle {
                                    radius: appWindow.cornerRadius
                                    color: theme.chrome
                                    border.color: askInput.activeFocus ? theme.focusRing : theme.inputBorder
                                }
                                onAccepted: {
                                    if (askAboutPage(text))
                                        text = "";
                                }
                            }

                            IconButton {
                                label: askBusy ? "Stop" : "Send"
                                accessibleName: askBusy ? "Stop answer" : "Send question"
                                active: enabled
                                enabled: askBusy || (backend.hasDeepSeekKey && askInput.text.trim().length > 0)
                                opacity: enabled ? 1.0 : 0.4
                                buttonSize: 32
                                cornerRadius: appWindow.cornerRadius
                                onClicked: {
                                    if (askBusy)
                                        stopAsk();
                                    else if (askAboutPage(askInput.text))
                                        askInput.text = "";
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Tabs are written to session.json shortly after they change, not only on quit.
    Timer {
        id: sessionSaveTimer
        interval: 500
        onTriggered: persistSession()
    }

    // A TypeSafe answer that never arrives must not leave the panel stuck on "Checking…".
    Timer {
        id: scamWatchdog
        interval: 30000
        onTriggered: {
            if (scamBusy) {
                cancelScamCheck();
                scamOutput.text += "\nError: TypeSafe did not answer within 30 s.\n";
            }
        }
    }

    // Ctrl+Q is easy to hit next to Ctrl+W, so many tabs ask first. Cancel keeps the default.
    FocusScope {
        anchors.fill: parent
        visible: quitPromptVisible
        focus: quitPromptVisible

        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.35)
            MouseArea { anchors.fill: parent }
        }

        Rectangle {
            anchors.centerIn: parent
            width: 340
            height: Math.max(138, quitPromptCol.implicitHeight + 32)
            radius: appWindow.cornerRadius
            color: theme.surface
            border.color: theme.line
            Accessible.role: Accessible.Dialog
            Accessible.name: windows.count > 1
                             ? "Close all " + quitTabCount + " tabs across " + windows.count + " windows?"
                             : "Close all " + quitTabCount + " tabs?"

            ColumnLayout {
                id: quitPromptCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    text: windows.count > 1
                          ? "Close all " + quitTabCount + " tabs across " + windows.count + " windows?"
                          : "Close all " + quitTabCount + " tabs?"
                    color: theme.textStrong
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }

                Text {
                    Layout.fillWidth: true
                    text: backend.privateSession
                          ? "Private tabs are not saved and will not reopen."
                          : "They reopen next time you start."
                    color: theme.mutedText
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    IconButton {
                        id: quitCancel
                        label: "Cancel"
                        accessibleName: "Keep the tabs open"
                        cornerRadius: appWindow.cornerRadius
                        onClicked: quitPromptVisible = false
                    }
                    IconButton {
                        label: "Quit"
                        accessibleName: windows.count > 1 ? "Close every window" : "Close the window"
                        cornerRadius: appWindow.cornerRadius
                        onClicked: windows.quit()
                    }
                }
            }
        }
    }

    // Transient message such as a finished download, with Undo when the action can be undone.
    Rectangle {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        // Never wider than the window: a long error or file name is cut, the Undo button is not.
        width: Math.min(parent.width - 32, toastRow.implicitWidth + 24)
        height: 38
        radius: appWindow.cornerRadius
        color: theme.surface
        border.color: theme.line
        visible: false
        Accessible.role: Accessible.AlertMessage
        Accessible.name: toastText.text

        RowLayout {
            id: toastRow
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 12

            Text {
                id: toastText
                // Carries page titles, file names and service error text.
                Layout.fillWidth: true
                elide: Text.ElideRight
                textFormat: Text.PlainText
                color: theme.textStrong
                font.pixelSize: 14
            }

            IconButton {
                visible: appWindow.undoAction !== null
                label: "Undo"
                accessibleName: "Undo the last action"
                cornerRadius: appWindow.cornerRadius
                onClicked: appWindow.runUndo()
            }
        }

        Timer {
            id: toastTimer
            interval: 6000
            onTriggered: {
                toast.visible = false;
                appWindow.undoAction = null;
            }
        }
    }

    Timer {
        id: swUnregisterPoll
        interval: 100
        repeat: true
        onTriggered: appWindow.pollSiteWorkers()
    }

    // The service-worker step of a site clear (workerclear.js): a hidden inspector attached to an
    // empty page speaks Chromium's DevTools protocol in process, with no debugging port. Made
    // for one clear and torn down after it, because the inspector is heavy.
    Loader {
        id: workerChannel
        active: false
        sourceComponent: Item {
            id: channel
            visible: false
            width: 1
            height: 1

            function send(messages) {
                inspector.runJavaScript(WorkerClear.sendScript(messages));
            }

            function detach() {
                hookPoll.stop();
                hookGrace.stop();
                inspected.devToolsView = null;
            }

            WebEngineView {
                id: inspected
                width: 1
                height: 1
                profile: appProfile
                settings.javascriptEnabled: false
                Component.onCompleted: loadHtml("<!doctype html><title></title>")
                onLoadingChanged: function(info) {
                    if (info.status === WebEngineView.LoadSucceededStatus && !devToolsView)
                        devToolsView = inspector;
                }
            }

            WebEngineView {
                id: inspector
                width: 1
                height: 1
                profile: appProfile
                onLoadingChanged: function(info) {
                    if (info.status === WebEngineView.LoadStartedStatus)
                        hookPoll.start();
                    else if (hookPoll.running)
                        hookGrace.start();
                }
                onJavaScriptConsoleMessage: function(level, message) {
                    appWindow.onWorkerChannelMessage(message);
                }
            }

            Timer {
                id: hookPoll
                interval: 15
                repeat: true
                onTriggered: inspector.runJavaScript(WorkerClear.hookScript(vault.nonce), function(ready) {
                    if (ready && hookPoll.running) {
                        hookPoll.stop();
                        hookGrace.stop();
                        appWindow.onWorkerChannelReady();
                    }
                })
            }

            // The hooks exist from the frontend's first script on. A loaded page without them
            // means an engine whose inspector works differently: fall back now, not at the timeout.
            Timer {
                id: hookGrace
                interval: 1000
                onTriggered: {
                    if (hookPoll.running) {
                        hookPoll.stop();
                        appWindow.onWorkerChannelTimeout();
                    }
                }
            }
        }
    }

    // Waits for each step of the inspector: being ready and answering, then the clear itself.
    Timer {
        id: workerChannelTimeout
        interval: 5000
        onTriggered: appWindow.onWorkerChannelTimeout()
    }

    // Dynamic parallel worker pool active only during F07 site clear (1 view for <=4 origins, up to 6).
    Repeater {
        id: siteClearPool
        model: appWindow.siteClearPoolCount

        WebEngineView {
            id: clearerView
            property string waitingFor: ""
            property int jobSeq: -1
            property bool alive: true
            visible: false
            width: 1
            height: 1
            profile: appProfile
            settings.javascriptCanOpenWindows: false

            function startOrigin(seq, token, html, baseUrl) {
                jobSeq = seq;
                waitingFor = token;
                workerWatchdog.restart();
                loadHtml(html, baseUrl);
            }

            function stopWatchdog() {
                waitingFor = "";
                workerWatchdog.stop();
            }

            Component.onCompleted: Qt.callLater(function() {
                if (clearerView && clearerView.alive)
                    appWindow.assignNextSiteClearOrigin(clearerView);
            })
            Component.onDestruction: alive = false

            onTitleChanged: {
                if (waitingFor.length > 0 && title === waitingFor) {
                    waitingFor = "";
                    appWindow.onSiteClearWorkerDone(clearerView);
                }
            }

            // An origin whose page never answers does not hold the rest up.
            Timer {
                id: workerWatchdog
                interval: 5000
                onTriggered: {
                    if (clearerView.waitingFor.length > 0) {
                        clearerView.waitingFor = "";
                        appWindow.onSiteClearWorkerDone(clearerView);
                    }
                }
            }
        }
    }

    Connections {
        target: siteData
        function onChanged() { appWindow.siteDataTick++; }
    }

    // Connect Backend Signals to UI
    Connections {
        target: backend

        function onBookmarksChanged() { bookmarksTick++; }

        function onNotice(text) {
            if (windows.lastUsed !== appWindow)
                return;
            appWindow.undoAction = null;
            toastText.text = text;
            toast.visible = true;
            toastTimer.restart();
        }

        function onAssistantError(err) {
            // A check that was cancelled or timed out has already said so.
            if (!scamBusy)
                return;
            scamBusy = false;
            scamWatchdog.stop();
            scamOutput.text += "\nError: " + err + "\n";
            appWindow.undoAction = null;
            toastText.text = err.split("\n")[0];
            toast.visible = true;
            toastTimer.restart();
        }

        function onScamResult(verdict, imp, cred, press, host) {
            if (!scamBusy)
                return;
            scamBusy = false;
            scamWatchdog.stop();
            scamScores = { verdict: verdict, imp: imp, cred: cred, press: press, host: host };
            scamOutput.text += "\nScam Verdict: " + verdict + "\n";
            scamOutput.text += "  • Impersonation risk: " + imp + "%\n";
            scamOutput.text += "  • Credential harvest: " + cred + "%\n";
            scamOutput.text += "  • Pressure / urgency: " + press + "%\n";
            scamOutput.text += "  (Jev estimate for " + host + ")\n\n";
        }

        function onAskChunk(text) {
            if (!askBusy)
                return;
            askPending += text;
            if (askTurnsModel.count > 0 && askTurnsModel.get(askTurnsModel.count - 1).role === "assistant") {
                askTurnsModel.setProperty(askTurnsModel.count - 1, "content", askPending);
                askList.positionViewAtEnd();
            }
        }

        function onAskDone() { finishAsk(); }

        function onAskError(err) {
            if (!askBusy)
                return;
            askBusy = false;
            askPending = "";
            if (askMessages.length > 0 && askMessages[askMessages.length - 1].role === "user")
                askMessages = askMessages.slice(0, -1);
            if (askTurnsModel.count > 0 && askTurnsModel.get(askTurnsModel.count - 1).role === "assistant" &&
                askTurnsModel.get(askTurnsModel.count - 1).content === "…") {
                askTurnsModel.setProperty(askTurnsModel.count - 1, "role", "error");
                askTurnsModel.setProperty(askTurnsModel.count - 1, "content", err);
            } else {
                askTurnsModel.append({ role: "error", content: err });
            }
            askList.positionViewAtEnd();
            appWindow.undoAction = null;
            toastText.text = err.split("\n")[0];
            toast.visible = true;
            toastTimer.restart();
        }
    }
}
