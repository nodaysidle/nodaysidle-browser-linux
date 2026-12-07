---
title: "A new-window request must be answered inside its signal handler, and video fullscreen must be switched on"
author: Nodaysidle
date: 2026-12-07
branch: polish-2026-12-07
cost: { minutes: 65, tokens: 1248653 }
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

## Tried and ruled out
Deferring `openIn` with `Qt.callLater` until the view "exists". QtWebEngine creates the request object on the stack in `adoptNewWindow` and destroys it when the signal returns. A deferred call acts on a dead object and leaves a blank tab.
- `QT_QPA_PLATFORM=offscreen`: the app never registers on the AT-SPI bus, and nothing outside it can send it a key.
- DevTools `Input.dispatchKeyEvent`: it reaches only the page. QML `Shortcut`s never see it.
- Plain `wtype -M ctrl -k k -m ctrl`: the headless seat has no keyboard. wtype's virtual keyboard is gone before the client reads its keymap, so the keys are lost. Keep it alive: `wtype -s 400 ... -s 400`.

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
