---
title: "Clearing a site leaves session storage alone: it lasts until the tab closes, and the browser says so"
author: Nodaysidle
date: 2026-12-08
branch: polish-2026-12-07
cost: { minutes: 16, tokens: 310120 }
id: l-025f2413
scope: repo
status: active
src: agent
touches:
  - HANDOFF.md
  - dev/FEATURES.json
  - README.md
  - dev/contracts/F09.md
  - docs/releases/v0.6.0.md
  - src/Main.qml
  - src/backend.cpp
  - src/backend.h
  - src/hints.js
  - scripts/ui-browser.sh
---

## Decided
Clear cookies and site data no longer wipes sessionStorage in other tabs. This withdraws the earlier per-tab wipe (a DocumentCreation script plus a pagehide marker) noted on this branch. Owner's call on 2026-12-08, after the third failed evaluation. The confirmation, README, release notes and contract F07 now say session storage stays until each tab is closed. The browser writes no key of its own into any page's storage.

## Tried and ruled out
- A per-tab DocumentCreation wipe, per origin, with a pagehide token for early-leaving documents. Three evaluations failed on new cases each time: tabs discarded at an earlier clear skip later user scripts; window.open popups get no script; cross-site iframes wipe each other; pagehide and unload handlers can read the marker.
- Emptying sessionStorage in the site's own tabs before the discard (still done, as a courtesy only). The page's visibilitychange handler can write to it again during the discard, and the reload then shows that key.

## Watch out
- A fresh WebEngineView starts with empty sessionStorage (reopen-closed-tab showed it). That is the only verified way to really clear it. The cost is the tab's back/forward list; this is a possible follow-up if the owner wants it.
- Test browsers must never use the owner's D-Bus session: the browser looks up its vault key in the keyring at start. A test keyring's password dialog lands on the owner's screen, and the owner's password ends up in a throwaway file. Start every test browser with scripts/ui-browser.sh.

In the code: `swUnregisterScript` and `clearNotice` in src/Main.qml; dev/CONTRACT.md 3.3 and C15–C16; scripts/ui-browser.sh.
