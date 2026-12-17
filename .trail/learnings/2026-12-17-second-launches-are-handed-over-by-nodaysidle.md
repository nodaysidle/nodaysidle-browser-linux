---
title: "Second launches are handed over by a launcher without Qt, because loading Qt alone costs 94 ms"
author: Nodaysidle
date: 2026-12-17
branch: delusional/04-launcher
cost: { minutes: 88, tokens: 542657 }
id: l-9a692e8b
scope: repo
status: active
src: agent
touches:
  - src/handoff.cpp
  - src/launcher.cpp
  - tests/checks.cpp
  - nodaysidle-browser.pro
  - scripts/measure-handoff.sh
  - HANDOFF.md
  - README.md
  - dev/PRODUCT.md
  - docs/research/competition-2026-12.md
  - pkgbuild/PKGBUILD
---

## Decided
A second launch is handed to the running window by a small launcher with no Qt (the nodaysidle-browser command), and the Qt binary is now nodaysidle-browser-app, which the launcher execs in the same process for everything else. The reason is measured, not taste: the Qt binary spends about 94 ms in the dynamic loader before main() (234 libraries, BIND_NOW), so any handoff inside it costs at least that; the launcher does it in about 2 ms (second launch 121 ms -> 10 ms on the bench, the rest is the bench's own env/prlimit wrapper).

## Tried and ruled out
A launcher linked against QtCore only: measured 15.9 ms against 13.4 ms for libc only, and it would have pulled Qt back into the hot path. Copying Omarchy's Chromium SingletonSocket handoff or prewarm: Omarchy allow-lists those by Chromium binary path, so it would do nothing. This is not the Rust launcher removed in Nov: that one only exec'd the binary; this one does the handoff itself, which is the whole gain.

## Watch out
The launcher must send lines the window opens exactly as the old in-app client did; handoffChecks compares both through Backend::normalizeAddress, so add any new address form there first. Private launches, unknown flags (Qt options like -platform take a value) and an untrusted runtime folder always go to the app. The launcher links with the Makefile's LFLAGS, not QMAKE_LFLAGS, or the package loses RELRO/BIND_NOW.

In the code: src/launcher.cpp, src/handoff.{h,cpp}; tests/launcher.sh (run by scripts/validate.sh); scripts/measure-handoff.sh <owner> <client> <dir> <runs> on a ui-seat.sh seat; nodaysidle-browser.pro custom target "launcher".
