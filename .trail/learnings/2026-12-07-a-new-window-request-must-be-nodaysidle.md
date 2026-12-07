---
title: "A new-window request must be answered inside its signal handler, and video fullscreen must be switched on"
author: Nodaysidle
date: 2026-12-07
branch: polish-2026-12-07
cost: { minutes: 45, tokens: 925792 }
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

## Tried and ruled out
Deferring `openIn` with `Qt.callLater` until the view "exists". QtWebEngine creates the request object on the stack in `adoptNewWindow` and destroys it when the signal returns. A deferred call acts on a dead object and leaves a blank tab.

## Watch out
- `settings.fullScreenSupportEnabled` defaults to false in QtWebEngine. Without it a video's fullscreen button does nothing and `onFullScreenRequested` never fires.
- Fullscreen belongs to the tab that asked for it (`fullScreenView`). Leaving or closing that tab ends fullscreen. Otherwise the chrome stays hidden and Escape targets a view that is not fullscreen.
- The download request's property is `state`, not `downloadState`. Check `plugins.qmltypes`: an unknown property reads as undefined, with no error.

In the code: `src/Main.qml` `openRequestInTab`, `exitPageFullScreen`, `dismissDownload`, `dlRow`.
- The rules are one immutable `BlockRules` set behind a `shared_ptr`, swapped in whole after an off-thread parse. The IO-thread interceptor only copies the pointer under a mutex, so a list being parsed never stalls requests.
- `QFutureWatcher::waitForFinished()` does not deliver `finished()`: that signal arrives as a posted event. `AdBlocker::waitForLists` must call `QCoreApplication::sendPostedEvents(watcher)`, or a test sees the old rules.
- Strip trailing dots from hosts ("ads.example.com."). Otherwise the suffix walk misses every rule.

In the code: `src/adblock.{h,cpp}`, `tests/checks.cpp` `adblockChecks`.
