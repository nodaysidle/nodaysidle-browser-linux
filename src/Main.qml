import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtWebEngine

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
    // The window close button must save the tabs too, not only Ctrl+Q.
    onClosing: persistSession()

    // Tabs Model
    ListModel {
        id: tabsModel
    }

    readonly property int cornerRadius: Math.min(theme.radius, 10)
    property int currentTabIndex: 0
    readonly property var chromeAppScripts: [{
        name: "chrome-app",
        injectionPoint: WebEngineScript.DocumentCreation,
        worldId: WebEngineScript.MainWorld,
        runsOnSubFrames: true,
        sourceCode: backend.readResource(":/chrome_app.js")
    }]
    // The login agent runs in its own world; the nonce proves its console lines came from it.
    readonly property var loginScripts: [{
        name: "login",
        injectionPoint: WebEngineScript.DocumentReady,
        worldId: WebEngineScript.ApplicationWorld,
        runsOnSubFrames: false,
        sourceCode: "var __ndNonce = '" + vault.nonce + "';\nvar __ndPrivate = " + backend.privateSession + ";\n"
            + backend.readResource(":/login.js")
    }]
    readonly property var pageScripts: chromeAppScripts.concat(loginScripts)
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
        if (askUrl.length > 0 && nextUrl !== askUrl)
            resetAskConversation();
        if (accountChoices && accountChoices.view !== activeView)
            accountChoices = null;
        if (hintsActive && hintsView !== activeView)
            closeHints(false);
        // The scam verdict and the find count belong to the tab that was left.
        if (scamBusy)
            cancelScamCheck();
        scamScores = null;
        if (findVisible) {
            const shown = activeView;
            // Searching again would move to the next match: show the tab's own last answer.
            if (findInput.text.length === 0)
                findStatus = "";
            else if (shown && shown.findResult && shown.findResult.text === findInput.text)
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
    property bool hintsActive: false
    property bool hintsReady: false
    property bool hintsNewTab: false
    property int hintsCount: 0
    property string hintsPrefix: ""
    property var hintsView: null
    property int hintsSeq: 0
    property var hintsPendingKeys: []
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
    // Set by showUndo(); the toast then carries an Undo button.
    property var undoAction: null

    // Clear site data. The site's tabs are discarded first, so nothing of theirs runs; then each
    // origin's page storage is cleared from an empty page made at that origin (no request is
    // sent and none of the site's scripts run), then the cookies go and the tabs reload.
    property var siteClear: null
    // Open popup windows' views: they hold sessionStorage too.
    property var popupViews: []
    property int siteDataTick: 0

    // Repeater items and the Loader item are typed QQuickItem/QObject to the linter.
    // qmllint disable missing-property
    function clearSiteData(site) {
        if (siteClear || !site)
            return;
        const open = [];
        const views = [];
        for (let i = 0; i < tabsModel.count; ++i) {
            const view = webViewRepeater.itemAt(i);
            if (view && siteData.inSite(view.url.toString(), site)) {
                open.push(view.url.toString());
                views.push(view);
                // A frozen page runs no script: wake it for the service worker step.
                view.unregistering = true;
                view.runJavaScript(swUnregisterScript, WebEngineScript.ApplicationWorld);
            }
        }
        siteClear = { site: site, origins: siteData.storageOrigins(site, open.concat(backend.visitedOrigins())), next: 0, views: views,
                      waiting: views.slice(), started: Date.now() };
        if (views.length > 0)
            swUnregisterPoll.start();
        else
            discardSiteTabs();
    }

    // Only a page loaded from the network can reach its origin's service workers (the empty
    // clearing page cannot), so the site's open pages unregister them, out of the page's reach.
    // The registration is gone once the discard leaves it no page.
    readonly property string swUnregisterScript: "(async () => { try { sessionStorage.clear(); } catch (e) {}"
        + " try {"
        + " for (const r of await navigator.serviceWorker.getRegistrations()) await r.unregister();"
        + " } catch (e) {} self.__ndWorkersGone = true; })(); true"

    function pollSiteWorkers() {
        const job = siteClear;
        if (!job)
            return;
        if (job.waiting.length === 0 || Date.now() - job.started > 3000) {
            swUnregisterPoll.stop();
            discardSiteTabs();
            return;
        }
        for (const view of job.waiting.slice()) {
            if (!view || view.unregistering === undefined) {
                job.waiting.splice(job.waiting.indexOf(view), 1);
                continue;
            }
            view.runJavaScript("self.__ndWorkersGone === true", WebEngineScript.ApplicationWorld, function(done) {
                const at = job.waiting.indexOf(view);
                if (done && at >= 0)
                    job.waiting.splice(at, 1);
            });
        }
    }

    function discardSiteTabs() {
        const job = siteClear;
        for (const view of job.views) {
            if (!view || view.unregistering === undefined)
                continue;
            view.clearing = true;
            view.unregistering = false;
        }
        siteClearer.active = true;
    }

    function nextSiteClearOrigin() {
        const job = siteClear;
        const clearer = siteClearer.item;
        if (!job || !clearer)
            return;
        if (job.next >= job.origins.length) {
            finishSiteClear();
            return;
        }
        const token = "nd-cleared-" + job.next;
        clearer.loadHtml(siteClearScript.replace("TOKEN", token), job.origins[job.next] + "/");
        job.next++;
        clearer.waitingFor = token;
        siteClearWatchdog.restart();
    }

    function finishSiteClear() {
        const job = siteClear;
        siteClearWatchdog.stop();
        const cookies = siteData.clearSite(job.site);
        const allowed = adBlocker.httpAllowedHosts();
        for (let i = 0; i < allowed.length; ++i)
            if (siteData.inSite(allowed[i], job.site))
                adBlocker.forgetHttp(allowed[i]);
        // Every tab, not only those showing the site: a tab that left the site still holds the
        // site's sessionStorage in its own namespace, and Back would bring it back.
        const token = "c" + Date.now().toString(36) + Math.floor(Math.random() * 1e9).toString(36);
        const holders = popupViews.slice();
        for (let t = 0; t < tabsModel.count; ++t)
            holders.push(webViewRepeater.itemAt(t));
        for (const holder of holders) {
            if (holder && holder.clearedSessions !== undefined)
                holder.clearedSessions = holder.clearedSessions.filter(e => e.site !== job.site)
                        .concat([{ site: job.site, token: token, done: [] }]);
        }
        for (let j = 0; j < job.views.length; ++j) {
            const view = job.views[j];
            // A tab closed meanwhile is already gone.
            if (!view || view.clearing === undefined)
                continue;
            view.discarded = true;
            view.clearing = false;
        }
        siteClear = null;
        siteClearer.active = false;
        showUndo("Cleared " + job.site + ": " + cookies + (cookies === 1 ? " cookie" : " cookies")
                 + " and the storage of " + job.origins.length + (job.origins.length === 1 ? " origin." : " origins."), null);
    }
    // qmllint enable missing-property

    // sessionStorage lives in each tab's own namespace, which no clearing page can reach, and
    // pagehide/visibilitychange can write to it during discard. So every tab and popup gets a
    // wipe of the cleared site's sessionStorage in ApplicationWorld at DocumentCreation, before
    // any page script runs, once per origin. An origin whose page then loads is marked done
    // (`sessionCleared`). A document that leaves before that (a script redirect while parsing)
    // writes the clear's token at pagehide, and the next document takes it away instead of
    // wiping, so what the first one wrote stays. The marker exists only between documents.
    readonly property string sessionClearKey: "__nodaysidle_cleared"
    function sessionClearScript(entries) {
        if (!entries || entries.length === 0)
            return [];
        const list = entries.map(e => ({ s: e.site, sub: siteData.inSite("a." + e.site, e.site),
                                         t: e.token, done: e.done }));
        return [{
            name: "nd-clear-session",
            injectionPoint: WebEngineScript.DocumentCreation,
            worldId: WebEngineScript.ApplicationWorld,
            runsOnSubFrames: true,
            sourceCode: "(function(){try{"
                + "if(location.protocol!=='http:'&&location.protocol!=='https:')return;"
                + "var L=" + JSON.stringify(list) + ",K=" + JSON.stringify(sessionClearKey) + ";"
                + "var h=location.hostname.toLowerCase().replace(/^\\[|\\]$/g,'').replace(/\\.+$/,'');"
                + "var o=location.protocol+'//'+location.host.toLowerCase();"
                + "for(var p=window;p!==window.top&&p.parent!==p;){p=p.parent;try{if(p.location.origin===location.origin)return;}catch(e){}}"
                + "for(var i=0;i<L.length;i++){var e=L[i];"
                + "if(!(h===e.s||(e.sub&&h.slice(-e.s.length-1)==='.'+e.s)))continue;"
                + "if(e.done.indexOf(o)>=0)return;"
                + "if(sessionStorage.getItem(K)===e.t)sessionStorage.removeItem(K);else sessionStorage.clear();"
                + "var t=e.t;addEventListener('pagehide',function(){try{if(!window.__ndSessionLoaded)sessionStorage.setItem(K,t);}catch(x){}});"
                + "return;}"
                + "}catch(e){}})();"
        }];
    }

    // The origin as the wipe script writes it: scheme://host[:port], lower case, no default port.
    function sessionOrigin(url) {
        const m = /^(https?):\/\/(?:[^@\/?#]*@)?([^\/?#]+)/i.exec(url);
        if (!m)
            return "";
        const scheme = m[1].toLowerCase();
        let host = m[2].toLowerCase();
        if ((scheme === "https" && host.endsWith(":443")) || (scheme === "http" && host.endsWith(":80")))
            host = host.slice(0, host.lastIndexOf(":"));
        return scheme + "://" + host;
    }

    // A page of a cleared site loaded: its origin's wipe is done for this tab.
    function sessionCleared(view, url) {
        const origin = sessionOrigin(url);
        if (!origin || view.clearedSessions.length === 0)
            return;
        let changed = false;
        const next = view.clearedSessions.map(function(e) {
            if (!siteData.inSite(url, e.site) || e.done.indexOf(origin) >= 0)
                return e;
            changed = true;
            // This document loaded: it leaves no marker at pagehide.
            view.runJavaScript("window.__ndSessionLoaded=true", WebEngineScript.ApplicationWorld);
            return { site: e.site, token: e.token, done: e.done.concat([origin]) };
        });
        if (changed)
            view.clearedSessions = next;
    }

    // The empty icon stops the page asking the site for /favicon.ico (with its cookies).
    readonly property string siteClearScript: "<!doctype html><title></title><link rel=icon href='data:,'><script>(async () => {"
        + "try { localStorage.clear(); } catch (e) {}"
        + "try { for (const k of await caches.keys()) await caches.delete(k); } catch (e) {}"
        + "try { for (const d of await indexedDB.databases()) await new Promise(done => {"
        + " const q = indexedDB.deleteDatabase(d.name); q.onsuccess = q.onerror = q.onblocked = done; }); } catch (e) {}"
        + "try { const root = await navigator.storage.getDirectory();"
        + " for await (const name of root.keys()) await root.removeEntry(name, { recursive: true }); } catch (e) {}"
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
        backend.removeBookmark(url);
        showUndo("Bookmark deleted", function () { backend.undoRemoveBookmark(); });
        Qt.callLater(focusPage);
    }

    function clearHistoryWithUndo() {
        backend.clearHistory();
        refreshHistory();
        showUndo("History cleared", function () { backend.undoClearHistory(); refreshHistory(); });
    }

    Component.onCompleted: {
        // The last session comes back even when the browser was started by a link from
        // another app; the link opens after it, in front. Opening only the link would save
        // over the session half a second later.
        if (backend.sessionTabs.length > 0) {
            let saved = backend.sessionTabs;
            for (let j = 0; j < saved.length; ++j)
                newTab(saved[j]);
            currentTabIndex = Math.max(0, Math.min(saved.length - 1, backend.sessionIndex));
        }
        for (let i = 0; i < backend.initialUrls.length; ++i)
            newTab(backend.initialUrls[i]);
        if (tabsModel.count === 0)
            newTab(backend.homeUrl);
        restoringSession = false;
    }

    function persistSession() {
        if (restoringSession)
            return;
        var urls = [];
        for (let i = 0; i < tabsModel.count; ++i)
            urls.push(tabsModel.get(i).url);
        backend.saveSession(urls, currentTabIndex);
    }

    function requestQuit() {
        if (tabsModel.count > 3) {
            quitPromptVisible = true;
            quitCancel.forceActiveFocus();
            return;
        }
        persistSession();
        Qt.quit();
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
            muted: false
        });
        currentTabIndex = tabsModel.count - 1;
        // Ctrl+T and the + button land on the start page; the keyboard should be able to
        // type an address straight away instead of being trapped in the page.
        if (url === backend.homeUrl) {
            urlInput.selectAll();
            urlInput.forceActiveFocus();
        }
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
            muted: false
        });
        var view = webViewRepeater.itemAt(newIndex);
        if (!view) {
            // Should not happen (the Repeater builds the view inside append): do not leave an empty tab.
            console.warn("nodaysidle: no view for a new-window request; dropped");
            tabsModel.remove(newIndex);
            return;
        }
        // The new page gets a copy of the opener's sessionStorage, and with it any wipe still due.
        if (opener && opener.clearedSessions !== undefined)
            view.clearedSessions = opener.clearedSessions;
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
        // qmllint enable missing-property
        if (accountChoices && accountChoices.view === closing)
            accountChoices = null;
        if (pendingLogin && pendingLogin.view === closing)
            pendingLogin = null;
        if (hintsView === closing) {
            hintsView = null;
            closeHints(false);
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
        if (quitPromptVisible || (held && held.visible && (held instanceof TextInput || held instanceof TextEdit || inSettings)))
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

    function loginMessage(view, message) {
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
        var pageUrl = view.url.toString();
        var mine =pendingLogin !== null && pendingLogin.view === view;
        // While a tab loads another site, view.url already names the destination but the old
        // page still runs. Its fill and save requests are dropped unless the document that
        // sent them (m.o, its own location.origin) is the site the tab shows.
        if ((m.t === "need" || m.t === "save") && (typeof m.o !== "string" || !vault.sameOrigin(m.o, pageUrl)))
            return;
        if (m.t === "need") {
            let js = vault.fillScript(m.o, m.user, !m.pw);
            if (js) {
                accountChoices = null;
                view.runJavaScript(js, WebEngineScript.ApplicationWorld);
            } else {
                let accounts = vault.accountsFor(pageUrl);
                if (accounts.length > 1 && view === activeView)
                    accountChoices = { view: view, origin: m.o, pw: !!m.pw, accounts: accounts };
            }
        } else if (m.t === "save") {
            // A private window never offers to save a login.
            if (backend.privateSession)
                return;
            let state = vault.offerState(pageUrl, m.user, m.pass);
            if (state === "new" || state === "update")
                pendingLogin = { view: view, url: pageUrl, user: m.user, pass: m.pass, state: state, ready: false, navigated: false };
            else if (mine)
                pendingLogin = null;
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

    // Ctrl+D and the star. Says what happened, and a removal can be undone from the toast.
    function toggleCurrentBookmark() {
        var v = activeView;
        if (!v)
            return;
        var url = v.url.toString();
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
        }
        // The Repeater hands its delegate a copy of the entry: compare the request, not the entry.
        downloads = downloads.filter(function (d) { return !item || d.req !== item.req; });
        if (downloads.length === 0)
            Qt.callLater(focusPage);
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
        v.findText(findInput.text, backwards ? WebEngineView.FindBackward : 0);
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

    function startHints(inNewTab) {
        if (quitPromptVisible || tabSwitcher.visible || activeMenu !== null)
            return;
        var v = activeView;
        if (!v || v.crashed)
            return;
        if (siteInfoPopup.visible)
            siteInfoPopup.close();
        if (hintsActive && hintsView === v && hintsNewTab === inNewTab) {
            // The F of this Alt+F is still down: its release must not reach the page.
            closeHints(true, Qt.Key_F);
            return;
        }
        // Switching mode (Alt+F, then Alt+Shift+F) or starting again while the last hints wait
        // for a key's release: the keyboard stays with the catcher, the page is never focused
        // in between (a queued focusPage would take it and cancel the new hints).
        if (hintsActive)
            resetHints(true);
        endHintDrain(false);
        var seq = ++hintsSeq;
        hintsView = v;
        hintsNewTab = inNewTab;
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
        var opts = JSON.stringify({ newTab: inNewTab, nonce: vault.nonce, seq: seq });
        var script = "if (!window.__ndHints) {\n" + hintsSource + "\n}\nwindow.__ndHints.start(" + opts + ");";
        v.runJavaScript(script, WebEngineScript.ApplicationWorld, function(res) {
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
        });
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
        // The page script cleared its overlay itself, or clears it once the click below arrives.
        resetHints(false);
        if (status === "openNewTab" && canOpenHintUrl(targetUrl, pageUrl)) {
            endHintDrain(false);
            newTab(targetUrl);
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
        endHintDrain(false);
        view.forceActiveFocus();
        if (res.kind !== "point")
            return;
        // Zoom scales CSS pixels to the view's own. Only a missing input item falls back to a
        // script click; a point clickAt refuses (outside the view) is not clicked at all.
        var sent = backend.clickAt(view, res.x * view.zoomFactor, res.y * view.zoomFactor);
        if (sent === "noinput") {
            view.runJavaScript("window.__ndHints && window.__ndHints.clickPending()", WebEngineScript.ApplicationWorld);
        } else if (sent !== "clicked") {
            view.runJavaScript("if (window.__ndHints) window.__ndHints.clear();", WebEngineScript.ApplicationWorld);
            backend.notice(hintRefusal("offscreen"));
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
        hintsDraining = false;
        hintsHeld = ({});
        if (!hintsActive)
            hintReleaseTimer.stop();
        if (refocusPage)
            Qt.callLater(focusPage);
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

    Component {
        id: popupComponent
        Window {
            id: popupWin
            width: 580
            height: 680
            visible: true
            color: theme.background
            title: popupView.title && popupView.title.length > 0 ? popupView.title + " | nodaysidle" : "nodaysidle"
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
                popupViews = popupViews.filter(v => v !== popupView);
                destroy();
            }

            property alias webView: popupView

            // Read-only address line, so a popup cannot hide which site it shows.
            Rectangle {
                id: popupBar
                anchors { top: parent.top; left: parent.left; right: parent.right }
                height: 28
                color: theme.chrome
                Text {
                    anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                    verticalAlignment: Text.AlignVCenter
                    text: popupView.url.toString()
                    textFormat: Text.PlainText
                    color: theme.text
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }

            WebEngineView {
                id: popupView
                anchors { top: popupBar.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
                profile: appProfile
                // Cleared sites whose sessionStorage this popup still holds (see sessionClearScript).
                property var clearedSessions: []
                userScripts.collection: pageScripts.concat(appWindow.sessionClearScript(clearedSessions))
                onLoadingChanged: function(loadRequest) {
                    if (loadRequest.status === WebEngineView.LoadSucceededStatus)
                        appWindow.sessionCleared(popupView, loadRequest.url.toString());
                }
                // Popup blocker: windows open only from a click or key press.
                settings.javascriptCanOpenWindows: false
                settings.localContentCanAccessFileUrls: false
                settings.playbackRequiresUserGesture: prefs.blockAutoplay
                settings.webRTCPublicInterfacesOnly: prefs.webrtcPublicOnly
                settings.webGLEnabled: true
                settings.accelerated2dCanvasEnabled: true

                onJavaScriptConsoleMessage: function(level, message, line, source) { loginMessage(popupView, message); }
                onNewWindowRequested: function(req) {
                    req.openIn(popupView);
                }
                // close() runs onClosing, which destroys the window.
                onWindowCloseRequested: popupWin.close()
            }
        }
    }

    // Keyboard Shortcuts
    Shortcut { sequence: "Ctrl+T"; onActivated: newTab(backend.homeUrl) }
    // In the tab switcher, Ctrl+W closes the highlighted tab instead.
    Shortcut { sequence: "Ctrl+W"; onActivated: tabSwitcher.visible ? tabSwitcher.closeSelected() : closeTab(currentTabIndex) }
    Shortcut { sequence: "Ctrl+K"; onActivated: tabSwitcher.visible ? tabSwitcher.close() : tabSwitcher.openSwitcher() }
    Shortcut { sequences: ["Ctrl+R", "F5"]; onActivated: { var v = currentView(); if (v) v.reload(); } }
    Shortcut { sequences: ["Ctrl+Shift+R", "Ctrl+F5"]; onActivated: { var v = currentView(); if (v) v.reloadAndBypassCache(); } }
    Shortcut { sequence: "Ctrl+Shift+T"; onActivated: reopenTab() }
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
    Shortcut { sequence: "F6"; onActivated: { urlInput.selectAll(); urlInput.forceActiveFocus(); } }
    Shortcut { sequence: "F11"; enabled: !pageFullScreen; onActivated: appWindow.visibility = appWindow.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }
    Shortcut { sequence: "Ctrl+L"; onActivated: { urlInput.selectAll(); urlInput.forceActiveFocus(); } }
    Shortcut { sequence: "Alt+D"; onActivated: { urlInput.selectAll(); urlInput.forceActiveFocus(); } }
    Shortcut { sequence: "Alt+F"; onActivated: startHints(false) }
    Shortcut { sequence: "Alt+Shift+F"; onActivated: startHints(true) }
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

    // Holds keyboard focus while link hints are shown so typed letters never reach the page.
    Item {
        id: hintKeyCatcher
        width: 0
        height: 0
        focus: false
        Accessible.role: Accessible.AlertMessage
        Accessible.name: hintsActive && hintsReady
            ? (hintsCount + (hintsCount === 1 ? " link hint" : " link hints")
               + (hintsNewTab ? ", new tab" : "")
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
            if (!event.isAutoRepeat)
                hintsHeld[event.key] = true;
            if (hintsDraining && !hintsActive) {
                event.accepted = true;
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
            if (event.key !== Qt.Key_Shift && event.key !== Qt.Key_Control
                    && event.key !== Qt.Key_Alt && event.key !== Qt.Key_Meta)
                event.accepted = true;
        }
        Keys.onReleased: function(event) {
            if (!hintsActive && !hintsDraining)
                return;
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
            Layout.preferredHeight: 38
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
                        width: Math.max(64, Math.min(220, (tabsList.width - 40) / Math.max(1, tabsModel.count)))
                        height: 30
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
                                tabMenu.popup(tabPill, 0, tabPill.height);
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
                                    tabMenu.popup();
                                } else {
                                    currentTabIndex = index;
                                }
                            }
                        }

                        ThemedMenu {
                            id: tabMenu
                            ThemedMenuItem {
                                text: "Duplicate Tab"
                                onTriggered: duplicateTab(index)
                            }
                            ThemedMenuItem {
                                text: model.muted ? "Unmute Tab" : "Mute Tab"
                                onTriggered: toggleTabMute(index)
                            }
                            MenuSeparator {
                                contentItem: Rectangle { implicitHeight: 1; color: theme.line }
                            }
                            ThemedMenuItem {
                                text: "Close Tab"
                                onTriggered: closeTab(index)
                            }
                            ThemedMenuItem {
                                text: "Close Other Tabs"
                                enabled: tabsModel.count > 1
                                onTriggered: closeOtherTabs(index)
                            }
                            ThemedMenuItem {
                                text: "Close Tabs to Right"
                                enabled: index < tabsModel.count - 1
                                onTriggered: closeTabsToRight(index)
                            }
                            ThemedMenuItem {
                                text: "Reopen Closed Tab"
                                enabled: closedTabs.length > 0
                                onTriggered: reopenTab()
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
                                color: index === currentTabIndex ? theme.textStrong : theme.text
                                font.pixelSize: 12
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
            Layout.preferredHeight: 42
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
                    opacity: (activeView && activeView.canGoBack) ? 1.0 : 0.4
                    onClicked: { var v = currentView(); if (v && v.canGoBack) v.goBack(); }
                }

                IconButton {
                    icon: "forward"
                    accessibleName: "Forward"
                    cornerRadius: appWindow.cornerRadius
                    opacity: (activeView && activeView.canGoForward) ? 1.0 : 0.4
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
                    Layout.preferredHeight: 32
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
                                placeholderText: "Search with DuckDuckGo or enter address..."
                                placeholderTextColor: theme.mutedText
                                color: (!activeFocus && addressBar.urlParts.host && addressBar.urlParts.host.length > 0) ? "transparent" : theme.textStrong
                                selectionColor: theme.accent
                                selectedTextColor: theme.accentForeground
                                font.pixelSize: 13
                                selectByMouse: true
                                clip: true
                                background: null

                                onActiveFocusChanged: if (!activeFocus) { suggestions = []; suggestIndex = -1; syncUrlField(); }
                                Keys.onDownPressed: if (suggestions.length > 0) suggestIndex = Math.min(suggestions.length - 1, suggestIndex + 1)
                                Keys.onUpPressed: if (suggestions.length > 0) suggestIndex = Math.max(-1, suggestIndex - 1)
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
                                    font.pixelSize: 13
                                }
                                Text {
                                    text: addressBar.urlParts.host || ""
                                    textFormat: Text.PlainText
                                    color: theme.textStrong
                                    font.pixelSize: 13
                                }
                                Text {
                                    text: addressBar.urlParts.rest || ""
                                    textFormat: Text.PlainText
                                    color: theme.mutedText
                                    font.pixelSize: 13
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
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                            radius: appWindow.cornerRadius
                            color: starHover.containsMouse ? Qt.alpha(theme.text, 0.1) : "transparent"
                            border.width: 1
                            border.color: activeFocus ? theme.focusRing : "transparent"

                            activeFocusOnTab: true
                            Accessible.role: Accessible.Button
                            // bookmarksTick is read so this is worked out again when the list changes,
                            // without copying every bookmark into JavaScript to find that out.
                            readonly property bool starred: (activeView && appWindow.bookmarksTick >= 0) ? backend.isBookmarked(activeView.url.toString()) : false
                            Accessible.name: starred ? "Remove bookmark" : "Bookmark this page"
                            Accessible.onPressAction: toggleCurrentBookmark()
                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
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
                                cursorShape: Qt.PointingHandCursor
                                onClicked: toggleCurrentBookmark()
                            }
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
                                font.pixelSize: 12
                                font.bold: true
                                wrapMode: Text.WordWrap
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: addressBar.urlParts.host && addressBar.urlParts.host.length > 0
                                text: addressBar.urlParts.host || ""
                                textFormat: Text.PlainText
                                color: theme.text
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: certificateProblem !== null
                                text: certificateProblem ? "Certificate error: " + certificateProblem.description : ""
                                textFormat: Text.PlainText
                                color: theme.red
                                font.pixelSize: 11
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
                                font.pixelSize: 11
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
                                font.pixelSize: 11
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
                                font.pixelSize: 11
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
                                height: 38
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
                                        font.pixelSize: 12
                                    }
                                    Text {
                                        width: parent.width
                                        text: modelData.url
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: sugRow.tinted ? theme.onTintMuted : theme.mutedText
                                        font.pixelSize: 11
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
                        font.pixelSize: 12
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
            Layout.preferredHeight: visible ? 28 : 0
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

                delegate: Rectangle {
                    id: bmItem
                    required property var modelData
                    readonly property bool isFolder: modelData.children !== undefined
                    height: 24
                    width: bmText.implicitWidth + 16
                    y: Math.round((bookmarksBarList.height - height) / 2)
                    radius: appWindow.cornerRadius
                    color: bmHover.containsMouse ? theme.surface : "transparent"
                    border.color: activeFocus ? theme.focusRing : (bmHover.containsMouse ? theme.line : "transparent")
                    activeFocusOnTab: true
                    Accessible.role: isFolder ? Accessible.Button : Accessible.Link
                    Accessible.name: (isFolder ? "Bookmark folder " : "Bookmark ") + modelData.title
                    Accessible.onPressAction: {
                        if (isFolder) openFolder();
                        else { let v = currentView(); if (v) v.url = modelData.url; }
                    }
                    // A folder's list hangs under its chip, also when opened from the keyboard.
                    function openFolder() {
                        folderMenu.popup(bmItem, 0, bmItem.height);
                    }
                    Keys.onPressed: function(event) {
                        if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                            if (isFolder)
                                openFolder();
                            else
                                bmMenu.popup(bmItem, 0, bmItem.height);
                            event.accepted = true;
                        } else if (event.key === Qt.Key_Delete && !isFolder) {
                            event.accepted = true;
                            // Last: this chip is gone once the call returns.
                            appWindow.removeBookmarkWithUndo(modelData.url);
                        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            if (isFolder) {
                                openFolder();
                            } else if (event.modifiers & Qt.ControlModifier) {
                                newTab(modelData.url);
                            } else {
                                let v = currentView();
                                if (v) { v.url = modelData.url; v.forceActiveFocus(); }
                            }
                            event.accepted = true;
                        }
                    }

                    Text {
                        id: bmText
                        anchors.centerIn: parent
                        text: bmItem.isFolder ? bmItem.modelData.title + " ▾" : bmItem.modelData.title
                        textFormat: Text.PlainText
                        color: bmHover.containsMouse || bmItem.activeFocus ? theme.textStrong : theme.text
                        font.pixelSize: 12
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
                                newTab(bmItem.modelData.url);
                            } else if (mouse.button === Qt.LeftButton) {
                                let v = currentView();
                                if (v) v.url = bmItem.modelData.url;
                            } else if (mouse.button === Qt.RightButton) {
                                bmMenu.popup();
                            }
                        }

                        ThemedMenu {
                            id: folderMenu
                            Repeater {
                                model: bmItem.isFolder ? bmItem.modelData.children : []
                                ThemedMenuItem {
                                    required property var modelData
                                    text: modelData.title
                                    onTriggered: { var v = currentView(); if (v) v.url = modelData.url; }
                                }
                            }
                        }

                        ThemedMenu {
                            id: bmMenu
                            ThemedMenuItem {
                                text: "Open in New Tab"
                                onTriggered: newTab(bmItem.modelData.url)
                            }
                            ThemedMenuItem {
                                text: "Delete Bookmark"
                                onTriggered: appWindow.removeBookmarkWithUndo(bmItem.modelData.url)
                            }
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

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.pixelSize: 12
                            color: theme.textStrong
                            textFormat: Text.PlainText
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text
                            text: {
                                const name = dlRow.req.downloadFileName;
                                if (dlRow.pending)
                                    return name + "  ·  from " + dlRow.modelData.origin + "  ·  " + appWindow.formatBytes(dlRow.req.totalBytes);
                                if (dlRow.running)
                                    return "Downloading " + name + "  ·  " + appWindow.formatBytes(dlRow.req.receivedBytes) + " of " + appWindow.formatBytes(dlRow.req.totalBytes);
                                if (dlRow.done)
                                    return "Saved " + name + " to Downloads";
                                if (dlRow.failed)
                                    return "Download failed: " + name;
                                return name;
                            }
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
                            visible: dlRow.done
                            label: "Show in folder"
                            accessibleName: "Show the file in the Downloads folder"
                            cornerRadius: appWindow.cornerRadius
                            onClicked: backend.openPath(backend.downloadDir())
                        }

                        IconButton {
                            icon: "close"
                            buttonSize: 24
                            accessibleName: "Dismiss this download"
                            cornerRadius: appWindow.cornerRadius
                            onClicked: dismissDownload(dlRow.modelData)
                        }
                    }
                }
            }
        }

        // Certificate failure: the connection stays rejected, and this says which host and why.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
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
                    font.pixelSize: 12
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
            Layout.preferredHeight: 36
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
                    font.pixelSize: 12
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
            Layout.preferredHeight: 36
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
                    font.pixelSize: 12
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
            Layout.preferredHeight: 36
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
                    font.pixelSize: 12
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
            Layout.preferredHeight: 36
            visible: pendingLogin !== null && pendingLogin.ready && pendingLogin.view === activeView && !pageFullScreen
            color: theme.surface
            Accessible.role: Accessible.AlertMessage
            Accessible.name: pendingLogin && pendingLogin.ready ? (pendingLogin.state === "update" ? "Update the saved password?" : "Save this password?") : ""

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
                    font.pixelSize: 12
                    textFormat: Text.PlainText
                    text: pendingLogin
                        ? (pendingLogin.state === "update" ? "Update the saved password for " : "Save the password for ")
                          + (pendingLogin.user.length > 0 ? pendingLogin.user + " on " : "") + pendingLogin.url.replace(/^https?:\/\//, "").split("/")[0] + "?"
                        : ""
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
            Layout.preferredHeight: 36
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
                    Layout.preferredWidth: 260
                    placeholderText: "Find in page"
                    placeholderTextColor: theme.mutedText
                    color: theme.textStrong
                    font.pixelSize: 12
                    selectByMouse: true
                    background: Rectangle {
                        radius: appWindow.cornerRadius
                        color: theme.surface
                        border.color: findStatus === "No matches" ? theme.red : (findInput.activeFocus ? theme.focusRing : theme.inputBorder)
                    }
                    onTextChanged: runFind(false)
                    onAccepted: runFind(false)
                    Keys.onPressed: function(event) {
                        if (event.key === Qt.Key_Return && (event.modifiers & Qt.ShiftModifier)) {
                            runFind(true);
                            event.accepted = true;
                        }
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
                    font.pixelSize: 12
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
                            // Discarded by a clear while in the background: it reloads when shown.
                            property bool discarded: false
                            onVisibleChanged: if (visible) discarded = false
                            // This tab's last find answer, shown again when the tab is shown: { text, status }.
                            property var findResult: null
                            // Cleared sites whose sessionStorage this tab still holds: [{ site, token, done }].
                            property var clearedSessions: []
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
                            // Hidden tabs freeze so memory and CPU do not grow with tab count,
                            // but a tab that has been making sound keeps running.
                            // QtWebEngine refuses to discard a page that is still shown, so the
                            // discard waits on `visible` itself, not on the flag that hides it.
                            lifecycleState: (clearing || discarded) && !visible ? WebEngineView.LifecycleState.Discarded
                                            : visible || recentlyAudible || unregistering ? WebEngineView.LifecycleState.Active
                                            : WebEngineView.LifecycleState.Frozen
                            // Load the first address once; a binding would re-fetch (as GET) every page the tab reaches.
                            Component.onCompleted: url = model.url
                            profile: appProfile
                            userScripts.collection: pageScripts.concat(homeThemeScript, appWindow.sessionClearScript(clearedSessions))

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
                                if (index < tabsModel.count)
                                    tabsModel.setProperty(index, "url", url.toString());
                                if (index === currentTabIndex)
                                    syncUrlField();
                                applySiteZoom(webView);
                                sessionSaveTimer.restart();
                            }

                            onJavaScriptConsoleMessage: function(level, message, line, source) { loginMessage(webView, message); }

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
                                    appWindow.sessionCleared(webView, loadRequest.url.toString());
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
                                            const raw = decodeURIComponent(qMatch[1].replace(/\+/g, " "));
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
                                    findResult = { text: findInput.text, status: findStatus };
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
                                        height: request.requestedGeometry.height > 200 ? request.requestedGeometry.height : 680
                                    });
                                    if (w) {
                                        // A popup gets a copy of the opener's sessionStorage.
                                        w.webView.clearedSessions = webView.clearedSessions;
                                        popupViews = popupViews.concat([w.webView]);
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
                                contextMenu.linkUrl = request.linkUrl.toString();
                                contextMenu.hasSelection = request.selectedText.length > 0;
                                contextMenu.canCut = (request.editFlags & ContextMenuRequest.CanCut) !== 0;
                                contextMenu.canPaste = (request.editFlags & ContextMenuRequest.CanPaste) !== 0;
                                // The page's own position: right for the Menu key as well as the mouse.
                                contextMenu.popup(webView, request.position.x, request.position.y);
                            }

                            ThemedMenu {
                                id: contextMenu
                                property string linkUrl: ""
                                property bool hasSelection: false
                                property bool canCut: false
                                property bool canPaste: false

                                ThemedMenuItem {
                                    text: "Cut"
                                    visible: contextMenu.canCut
                                    onTriggered: webView.triggerWebAction(WebEngineView.Cut)
                                }
                                ThemedMenuItem {
                                    text: "Copy"
                                    visible: contextMenu.hasSelection
                                    onTriggered: webView.triggerWebAction(WebEngineView.Copy)
                                }
                                ThemedMenuItem {
                                    text: "Paste"
                                    visible: contextMenu.canPaste
                                    onTriggered: webView.triggerWebAction(WebEngineView.Paste)
                                }

                                ThemedMenuItem {
                                    text: "Open Link in New Tab"
                                    // A browser-opened tab skips the renderer's check that stops a web
                                    // page linking to file: or internal pages, so only web links (or
                                    // file links from a local page) are offered.
                                    readonly property bool canOpen: /^https?:\/\//i.test(contextMenu.linkUrl)
                                        || (/^file:\/\//i.test(contextMenu.linkUrl) && webView.url.toString().startsWith("file://"))
                                    visible: canOpen
                                    onTriggered: if (canOpen) newTab(contextMenu.linkUrl)
                                }
                                ThemedMenuItem {
                                    text: "Open Link in Private Window"
                                    readonly property bool canOpen: /^https?:\/\//i.test(contextMenu.linkUrl)
                                    visible: canOpen
                                    onTriggered: if (canOpen) backend.openPrivateWindow(contextMenu.linkUrl)
                                }
                                ThemedMenuItem {
                                    text: "Copy Link Address"
                                    visible: contextMenu.linkUrl.length > 0
                                    onTriggered: backend.copyText(contextMenu.linkUrl)
                                }
                                MenuSeparator {
                                    visible: contextMenu.linkUrl.length > 0
                                    height: visible ? implicitHeight : 0
                                    contentItem: Rectangle { implicitHeight: 1; color: theme.line }
                                }
                                ThemedMenuItem {
                                    text: "Back"
                                    enabled: webView.canGoBack
                                    onTriggered: webView.goBack()
                                }
                                ThemedMenuItem {
                                    text: "Forward"
                                    enabled: webView.canGoForward
                                    onTriggered: webView.goForward()
                                }
                                ThemedMenuItem {
                                    text: "Reload"
                                    onTriggered: webView.reload()
                                }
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
                                font.bold: true
                                text: "This page stopped"
                            }

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                color: theme.text
                                font.pixelSize: 12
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
                                font.pixelSize: 15
                                font.bold: true
                                color: theme.textStrong
                                Layout.fillWidth: true
                            }

                            Text {
                                text: "Clear all"
                                Accessible.role: Accessible.Button
                                Accessible.name: "Clear all history"
                                Accessible.onPressAction: appWindow.clearHistoryWithUndo()
                                activeFocusOnTab: true
                                font.pixelSize: 12
                                font.bold: true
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
                            font.pixelSize: 12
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
                            text: historySearch.text.length > 0 ? "Nothing matches." : "No history yet."
                            color: theme.mutedText
                            font.pixelSize: 12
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
                            Keys.onUpPressed: if (currentIndex > 0) currentIndex--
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
                                        font.pixelSize: 12
                                    }
                                    Text {
                                        width: parent.width
                                        text: Qt.formatDateTime(new Date(modelData.time * 1000), "MMM d, HH:mm") + "  " + modelData.url
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: histRow.tinted ? theme.onTintMuted : theme.mutedText
                                        font.pixelSize: 11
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
                                font.pixelSize: 15
                                font.bold: true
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
                                font.pixelSize: 11
                                color: theme.text
                            }
                        }

                        // Check / Cancel button (keyboard accessible)
                        Rectangle {
                            id: scamActionBtn
                            Layout.fillWidth: true
                            Layout.preferredHeight: 32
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
                                font.pixelSize: 12
                                font.bold: true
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
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: scamScores && (scamScores.imp >= 70 || scamScores.press >= 70) ? theme.red : theme.green
                                    text: scamScores ? scamScores.verdict : ""
                                }

                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    font.pixelSize: 11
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
                                                font.pixelSize: 11
                                            }
                                            Text {
                                                text: meterRow.modelData.pct + "%"
                                                color: meterRow.modelData.pct >= 70 ? theme.red : (meterRow.modelData.pct >= 40 ? theme.linkText : theme.green)
                                                font.pixelSize: 11
                                                font.bold: true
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
                                    color: theme.textStrong
                                    font.pixelSize: 12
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
                                font.pixelSize: 15
                                font.bold: true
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
                                font.pixelSize: 11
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
                                    height: 30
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
                                        font.pixelSize: 12
                                        font.bold: true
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
                                                font.pixelSize: 11
                                                font.bold: true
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
                                            font.pixelSize: 12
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
                                font.pixelSize: 12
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
            height: 138
            radius: appWindow.cornerRadius
            color: theme.surface
            border.color: theme.line
            Accessible.role: Accessible.Dialog
            Accessible.name: "Close " + tabsModel.count + " tabs?"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    text: "Close all " + tabsModel.count + " tabs?"
                    color: theme.textStrong
                    font.pixelSize: 14
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                Text {
                    Layout.fillWidth: true
                    text: "They reopen next time you start."
                    color: theme.mutedText
                    font.pixelSize: 12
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
                        accessibleName: "Close the window"
                        cornerRadius: appWindow.cornerRadius
                        onClicked: { persistSession(); Qt.quit(); }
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
        height: 34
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
                font.pixelSize: 12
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

    Loader {
        id: siteClearer
        active: false
        sourceComponent: WebEngineView {
            property string waitingFor: ""
            visible: false
            width: 1
            height: 1
            profile: appProfile
            settings.javascriptCanOpenWindows: false
            onTitleChanged: {
                if (waitingFor.length > 0 && title === waitingFor) {
                    waitingFor = "";
                    appWindow.nextSiteClearOrigin();
                }
            }
        }
        onLoaded: appWindow.nextSiteClearOrigin()
    }

    // An origin whose page never answers does not hold the rest up.
    Timer {
        id: siteClearWatchdog
        interval: 5000
        onTriggered: appWindow.nextSiteClearOrigin()
    }

    Connections {
        target: siteData
        function onChanged() { appWindow.siteDataTick++; }
    }

    // Connect Backend Signals to UI
    Connections {
        target: backend

        function onBookmarksChanged() { bookmarksTick++; }

        function onOpenRequested(url) {
            newTab(url);
            appWindow.raise();
            appWindow.requestActivate();
        }

        function onNotice(text) {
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
