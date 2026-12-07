---
title: "To see a QML change in the browser, run the fresh build in its own runtime folder, never beside the installed one"
author: Nodaysidle
date: 2026-12-07
branch: polish-2026-12-07
cost: { minutes: 5, tokens: 106654 }
id: l-08d54289
scope: repo
status: active
replaces: l-30f26cf0
src: agent
touches:
  - AGENTS.md
  - README.md
  - dev/FEATURES.json
  - src/Main.qml
  - scripts/validate.sh
  - src/main.cpp
  - scripts/ui-seat.sh
  - HANDOFF.md
---

## Decided
A change to the QML only shows in a newly built binary, because the QML is compiled into it. The browser opened from the Omarchy menu is the installed package and has no change until it is reinstalled (which needs the owner's yes).
In Qt 6.12 a Repeater whose model is a JS array of objects hands each delegate a copy as modelData, so `entry === modelData` is never true. Find and remove entries by a stable field (the download request here), not by comparing the object.

## Watch out
The app is single-instance per runtime folder: a second normal launch with the same XDG_RUNTIME_DIR hands its addresses to the running browser and exits, so the old build answers and the change looks tested when it was not. Run the fresh build with its own HOME and XDG_* folders (that also keeps the owner's profile out of tests), on the private headless seat, never on the owner's desktop. A --private launch never hands off.

validate.sh builds into a folder named after the checkout's path, so two worktrees don't share a build; pass BUILD_DIR to choose one.

In the code: `bash scripts/validate.sh` → `/tmp/nds-browser-validate-<hash of the checkout path>/nodaysidle-browser`; the instance socket is `$XDG_RUNTIME_DIR/nodaysidle-browser.sock` in `src/main.cpp`; `scripts/ui-seat.sh start` prints the seat's WAYLAND_DISPLAY.
- The bug looks like nothing happens: the filter keeps every entry, no error is printed. The download shelf's Dismiss cancelled the download and left its row forever.
- A test that touches passwords must run its secret service on a private session bus that itself has the scratch HOME and XDG folders (set them on dbus-run-session, not inside it). Otherwise the daemon it starts falls back to the real home and writes into the owner's login keyring.

In the code: `dismissDownload` in src/Main.qml filters on `d.req !== item.req`; the Repeater is `model: downloads`.
