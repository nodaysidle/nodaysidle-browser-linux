---
title: "A new-window request must be answered inside its signal handler, and video fullscreen must be switched on"
author: Nodaysidle
date: 2026-12-07
branch: polish-2026-12-07
cost: { minutes: 191, tokens: 2506777 }
id: l-9594101d
scope: repo
status: active
src: agent
touches:
  - HANDOFF.2026-12-03.prev.md
  - HANDOFF.md
  - README.md
  - scripts/validate.sh
  - src/PasswordsPanel.qml
  - src/backend.cpp
  - src/backend.h
  - src/main.cpp
  - tests/checks.cpp
  - tests/checks.pro
---

## Decided
Answer `WebEngineNewWindowRequest.openIn(view)` synchronously, in the same handler that received it. The Repeater builds the new tab's view inside `tabsModel.append()`, so `webViewRepeater.itemAt(newIndex)` already exists right after the append.
The ad blocker reads a built-in list plus every hosts, domain or Adblock Plus list the user puts in `~/.local/share/nodaysidle-browser/blocklists/`. The browser never fetches lists itself. This keeps the zero-network-by-default privacy model: no request leaves the machine that the user did not cause. A download button would be a product decision for the owner.

From Adblock Plus syntax, only whole-host rules are used: `||host^`, optionally with `$third-party`, `$all` or `$important`. Rules tied to a path, a request type or a page are skipped and counted, because a host-level interceptor cannot honour them. Blocking the whole host for a `$script` rule would break sites.
Drive the real browser's QML (shortcuts, bars, panels) in a headless sway on its own Wayland socket, started by `scripts/ui-seat.sh`. Nothing appears on the owner's desktop or takes keys from it:
- Keys go in with `wtype`.
- Screenshots come from `grim -o HEADLESS-1`.
- Buttons are pressed by accessible name over AT-SPI (python `gi` Atspi, with `QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1`).
- Page state is read over DevTools (`QTWEBENGINE_REMOTE_DEBUGGING`, Node's global WebSocket).
QtWebEngine has no per-site storage clear, so this is the order:
1. Unregister the site's service workers from its open tabs, in ApplicationWorld.
2. Discard those tabs.
3. `loadHtml(script, origin)` in a hidden view clears localStorage, IndexedDB, Cache Storage and OPFS. The page gets that origin, sends no request and runs none of the site's scripts.
4. Delete the cookies and permissions, then reload the tabs.

A site is the registrable domain. Qt's Public Suffix List is reachable without a new dependency through `QNetworkCookieJar::validateCookie`. Apply the list's implicit `*` rule yourself, because Qt does not treat an unlisted ending (.lan, .internal, .example) as a suffix.
- At start, `SiteData` copies `<persistentStoragePath>/Cookies` (plus a non-empty journal or WAL) to a temp folder and reads host_key, name, path, is_secure and the expiry with QtSql (already linked). That seeds the cookie map used for site info counts and Clear cookies and site data. `QWebEngineCookieStore::deleteCookie` only needs name, domain, path and secure, never the value, so these rows are enough to delete exactly.
- Partitioned (third-party, CHIPS) rows are skipped (`top_frame_site_key = ''`): deleteCookie cannot reach them, so counting them would promise a clear that does not happen.
- `loadAllCookies()` is still called, so a fixed QtWebEngine keeps working.
- A cleared tab's sessionStorage is wiped by a one-shot DocumentCreation script in ApplicationWorld (`clearSessionSite` on the tab view), removed after the tab's first successful load of that site. The clearing page cannot reach it: sessionStorage belongs to the tab, and a discarded tab gets its namespace back on reload.
- `--private` starts a separate process on an off-the-record profile, outside the instance lock and socket. Backend, Preferences and Vault take a `privateSession` flag at construction that stops every write: history (also in memory), session, bookmarks, settings, the vault and its `used` stamp, keyring key creation, moving a damaged file aside. The filter-list folder is not created, and `QSG_RHI_DISABLE_DISK_CACHE` keeps Qt's pipeline cache off disk.
- Why: two processes share one data folder. Any write from the private one (even its stale in-memory copy of bookmarks or settings) would overwrite what the normal window saved meanwhile. "Write nothing at all" is the only rule that is safe and easy to test: snapshot everything under a scratch HOME before and after.
- Hints activate a control with a real mouse press and release (trusted, with user activation, so a popup the click opens is allowed), delivered with sendEvent to the WebEngineView's RenderWidgetHostViewQtDelegateItem (found by class name; there is no public accessor). The point is re-measured at activation and checked with elementFromPoint, scaled by zoomFactor, and refused outside the view. If the input item is missing, a script click on the same element is the fallback.
- sessionStorage belongs to each tab and no clearing page can reach it. After a clear, every tab and popup owes a wipe of the site's sessionStorage, done by a DocumentCreation script in ApplicationWorld before the page's own scripts, once per origin. An origin is marked done when a page of it finishes loading in that tab. A tab or popup opened from a tab inherits what that tab still owes, because Chromium copies sessionStorage into it.
- A page that leaves before it finishes loading (a script redirect while it parses) writes the clear's token at pagehide. The next document removes the token instead of wiping, so the first page's writes survive and no running page ever sees the key.
- The origins cleared also come from history (and, in memory, from this run's visits, private windows included), over https and http, because an http page or a subdomain with no cookies keeps its own storage.

## Tried and ruled out
Deferring `openIn` with `Qt.callLater` until the view "exists". QtWebEngine creates the request object on the stack in `adoptNewWindow` and destroys it when the signal returns. A deferred call acts on a dead object and leaves a blank tab.
- `QT_QPA_PLATFORM=offscreen`: the app never registers on the AT-SPI bus, and nothing outside it can send it a key.
- DevTools `Input.dispatchKeyEvent`: it reaches only the page. QML `Shortcut`s never see it.
- Plain `wtype -M ctrl -k k -m ctrl`: the headless seat has no keyboard. wtype's virtual keyboard is gone before the client reads its keymap, so the keys are lost. Keep it alive: `wtype -s 400 ... -s 400`.
- Clear first and then reload: the page's pagehide handler writes storage and cookies back during the reload.
- A service worker from the loadHtml page: getRegistrations throws InvalidStateError ("document is in an invalid state"), because only http(s) navigations get a container.
- Binding the discard to the flag that hides the tab: QtWebEngine refuses to discard a page that is still shown, and silently, so the binding must test `!visible`.
- `loadAllCookies()` at start, after the first page load, or again on a timer: in QtWebEngine 6.140 `CookieMonsterDelegateQt::getAllCookies` passes a null callback to Chromium's GetAllCookies, and Chromium does not fire change notifications for cookies loaded from disk. So `cookieAdded` never fires for cookies saved by an earlier run (found by an independent evaluator; site info said 0 cookies and Clear deleted none after a restart).
- Clearing sessionStorage only from the clearing page or only in the tab before the discard: the page's pagehide handler can write it again during the discard.
- A `WindowManager` that creates several Main.qml windows in one process (a worker's draft). It reworks window creation, quit, session save and the socket protocol for the normal window too, and the hard part is freeing an off-the-record profile while views still exist. A process exit frees it for free. Rejected after advisor review.
- `el.click()` from the isolated world: untrusted and without user activation, so `window.open` from the click is blocked and sites that check isTrusted ignore it.
- Sending the click to the QQuickWindow: it lands on whatever is on top at that point. A page put a link under the toast's Undo button and the hint would have pressed Undo (advisor finding).
- Arming only the tabs showing the site: a tab that had left the site brought the old storage back on Back.
- Writing the marker at wipe time: the page saw an extra key in sessionStorage on its first load (advisor review), and the key was left behind in sub-frames.

## Watch out
- `settings.fullScreenSupportEnabled` defaults to false in QtWebEngine. Without it a video's fullscreen button does nothing and `onFullScreenRequested` never fires.
- Fullscreen belongs to the tab that asked for it (`fullScreenView`). Leaving or closing that tab ends fullscreen. Otherwise the chrome stays hidden and Escape targets a view that is not fullscreen.
- The download request's property is `state`, not `downloadState`. Check `plugins.qmltypes`: an unknown property reads as undefined, with no error.

In the code: `src/Main.qml` `openRequestInTab`, `exitPageFullScreen`, `dismissDownload`, `dlRow`.
- The rules are one immutable `BlockRules` set behind a `shared_ptr`, swapped in whole after an off-thread parse. The IO-thread interceptor only copies the pointer under a mutex, so a list being parsed never stalls requests.
- `QFutureWatcher::waitForFinished()` does not deliver `finished()`: that signal arrives as a posted event. `AdBlocker::waitForLists` must call `QCoreApplication::sendPostedEvents(watcher)`, or a test sees the old rules.
- Strip trailing dots from hosts ("ads.example.com."). Otherwise the suffix walk misses every rule.

In the code: `src/adblock.{h,cpp}`, `tests/checks.cpp` `adblockChecks`.
- Background tabs are frozen (`lifecycleState`). DevTools reads stale page state, such as `devicePixelRatio`, until the tab is shown.
- `document.hasFocus()` is false in the headless seat even when the page has the keyboard. Test focus with a keydown listener instead.
- Map test host names to the local server with `QTWEBENGINE_CHROMIUM_FLAGS='--host-resolver-rules="MAP plain.example 127.0.0.1:<port>"'`. Its https then reaches a plain-HTTP server and fails the TLS handshake, which is how the HTTPS-only fallback was tested.
- Stop test servers by PID. `pkill -f <pattern>` matches the shell running it and kills that too.

In the code: `scripts/ui-seat.sh`; the F04, F05 and F06 contracts in `dev/` list the runs.
- The hidden page asks for /favicon.ico (with cookies) unless it declares `<link rel=icon href='data:,'>`.
- App logs go to the journal unless `QT_FORCE_STDERR_LOGGING=1` is set.
- A scratch XDG_RUNTIME_DIR also moves the Wayland socket, so give WAYLAND_DISPLAY an absolute path.

In the code: `src/sitedata.cpp`, and `clearSiteData` in `src/Main.qml`. The fixture is in artifacts (site.py, run.sh), and `dev/CONTRACT.md` is F07's contract.
- A discarded tab still runs pagehide and visibilitychange handlers, which can send a last request with the site's cookies. The sweep after the discard removes what they write; do not claim nothing is sent.

In the code: `src/sitedata.cpp` (`loadPersistedCookies`, constructor), `src/Main.qml` (`sessionClearScript`, `clearSessionSite`, `finishSiteClear`, `swUnregisterScript`), test `siteDataChecks` in `tests/checks.cpp`.
- Any new store or file write must honour `privateSession`, or the snapshot check (`privateSessionChecks` in tests/checks.cpp) fails. The check also proves a normal window does write, so it cannot pass vacuously.

In the code: `src/main.cpp` (`--private`), `Backend(bool privateSession)`, `Preferences(path, parent, privateSession)`, `Vault(..., privateSession)`, `AdBlocker(..., createDirectory)`, `Backend::openPrivateWindow`.
- On the headless seat every wtype call creates a new virtual keyboard; the window briefly loses focus and hints close by design. Alt+F and the label letters must be in one wtype call, and the first key of a call can be dropped (start with `-k Shift_L`).

In the code: `Backend::clickAt` and `pageInputItem` in src/backend.cpp, `clickPoint`/`activateHint`/`clickPending` in src/hints.js, `handleHintResult` in src/Main.qml.
- The back/forward cache is not used here (Back made a fresh request, persisted:false). If a Qt update turns it on, a page restored from it runs no creation script and would keep its old storage.
- On the headless test seat the window loses activation when a wtype call ends, and Qt Quick then shows no focus ring on any control. Take focus screenshots while a wtype call with a trailing sleep is still running.

In the code: `sessionClearScript`, `sessionCleared`, `sessionOrigin`, `clearedSessions`, `popupViews` in src/Main.qml; `Backend::visitedOrigins`; `SiteData::storageOrigins`.
