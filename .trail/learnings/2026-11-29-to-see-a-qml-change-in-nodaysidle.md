---
title: "To see a QML change in the browser, close the installed one and run the fresh build"
author: Nodaysidle
date: 2026-11-29
branch: master
id: l-30f26cf0
scope: repo
status: active
src: agent
touches:
  - scripts/validate.sh
  - src/main.cpp
---

## Decided
A change to the QML only shows in a newly built binary, because the QML is compiled into it. The browser opened from the Omarchy menu is the installed package and does not have the change until the package is reinstalled.

## Watch out
The app is single-instance: a second copy hands its arguments to the first and exits with no output. So a fresh build started while the installed browser runs shows the old build, and the change looks tested when it was not. Close every browser window before starting the fresh build.

The lint gate can print dozens of findings; read all of them, not the last lines.

In the code: `bash scripts/validate.sh` builds to `/tmp/nds-browser-validate/nodaysidle-browser`; the installed one is `/usr/bin/nodaysidle-browser`; `./bin/install` rebuilds and installs the package; the single-instance handoff is in `src/main.cpp` (QLocalServer/QLocalSocket).
