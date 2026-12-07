---
title: "To see a QML change in the browser, run the fresh build in its own runtime folder, never beside the installed one"
author: Nodaysidle
date: 2026-12-07
branch: polish-2026-12-07
cost: { minutes: 4, tokens: 104319 }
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
---

## Decided
A change to the QML only shows in a newly built binary, because the QML is compiled into it. The browser opened from the Omarchy menu is the installed package and has no change until it is reinstalled (which needs the owner's yes).

## Watch out
The app is single-instance per runtime folder: a second normal launch with the same XDG_RUNTIME_DIR hands its addresses to the running browser and exits, so the old build answers and the change looks tested when it was not. Run the fresh build with its own HOME and XDG_* folders (that also keeps the owner's profile out of tests), on the private headless seat, never on the owner's desktop. A --private launch never hands off.

validate.sh builds into a folder named after the checkout's path, so two worktrees don't share a build; pass BUILD_DIR to choose one.

In the code: `bash scripts/validate.sh` → `/tmp/nds-browser-validate-<hash of the checkout path>/nodaysidle-browser`; the instance socket is `$XDG_RUNTIME_DIR/nodaysidle-browser.sock` in `src/main.cpp`; `scripts/ui-seat.sh start` prints the seat's WAYLAND_DISPLAY.
