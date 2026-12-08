---
title: "Omarchy's private-browser key only works if the browser answers --help and accepts --incognito"
author: Nodaysidle
date: 2026-12-08
branch: polish-2026-12-07
id: l-b4525d70
scope: repo
status: active
src: agent
touches:
  - README.md
  - docs/releases/v0.6.0.md
  - src/launch.cpp
  - src/main.cpp
  - tests/checks.cpp
  - completions/nodaysidle-browser.fish
  - src/Main.qml
  - src/backend.cpp
  - src/login.js
  - src/hints.js
---

## Decided
The browser accepts `--incognito` and `--private-window` as aliases of `--private`, and `--help` / `--version` print and exit before any window, engine or profile exists. An option it does not know never undoes a private flag on the same command line.
Dismiss on a failed download deletes `<name>.download` itself through `Backend::removePartialDownload`, and the shelf shows a failure reason only when it is one of the reasons QtWebEngine's own enum lists.
The link-hint overlay host is a plain `div` appended to `<html>`, created without `is`, with a closed shadow root (commit f05728c). It used to be a custom element named `nd-hints-root`.

## Why
Omarchy's `omarchy-launch-browser` decides how to ask for a private window by running the default browser with `--help` and grepping the output for `MOZ_LOG` (Firefox family gets `--private-window`, everything else gets `--incognito`). Until 2026-12-08 this browser knew only `--private` and ignored the rest, so SUPER+SHIFT+ALT+B opened a normal window that kept history and cookies: a privacy bug no test in the repo could see, found by reading Omarchy's launcher.
A page could call `customElements.define('nd-hints-root', ...)` before the user pressed Alt+F and get its own class constructed as the host, with access to the badges. A plain `div` cannot be defined or upgraded by a page. Page CSS that targets `div::before` / `div::after` is locked off inside the host's own styles.

## Watch out
- `--help` must never start the engine or touch the profile: the launcher runs it on every private-key press.
- The help text must not contain the string `MOZ_LOG`.

In the code: `src/launch.cpp` (`Launch::parseArguments`, `Launch::usage`), `src/main.cpp`, checks in `tests/checks.cpp` (search "incognito"), `completions/nodaysidle-browser.fish`.
- A second download of the same name while the first partial exists gets a temp name like `cut2.bin (2).download`, which is not derivable from `downloadFileName`. Dismiss therefore skips the delete while another unfinished row has the same name.
- Never test this by pressing Open or Show in folder: xdg-open reaches the owner's desktop.

In the code: `dismissDownload` and `downloadFailureReason` in `src/Main.qml`, `Backend::removePartialDownload` in `src/backend.cpp`, checks in `tests/checks.cpp` (search "partial file").
- Hostile-page fixtures written before 2026-12-08 (`artifacts/eval-r1-013a0a3/site.py`) match the host by the name `nd-hints-root` and silently test nothing now. Match `html > div`, or `nodeName === 'DIV'` with `parentNode === document.documentElement`.
- On the headless seat the window loses keyboard focus when a `wtype` process exits and the hints close: one hint interaction is one `wtype` process.
- The `// checks: begin/end send` and `// checks: begin/end mask` comments in `src/login.js` are how `tests/checks.cpp` finds the real masking code and runs it; removing them fails the checks.

In the code: `src/hints.js`, `dev/contracts/F09.md` (C12), `artifacts/eval-f09-01e75eb/site.py` (adapted fixture).

## Tried and ruled out
Calling `cancel()` on the request in the `DownloadInterrupted` state (commit 4013f6c). A seat re-check showed the file stayed: QtWebEngine's `cancel()` tells Chromium to cancel only while the download is in progress; for an interrupted one it just flips its own state to cancelled, and the partial file stays in the Downloads folder for good.
Comparing `interruptReason` with `WebEngineDownloadRequest.UserCanceled` to hide the text "Download canceled by the user" (same commit). It never matched: a download the server keeps cutting short ends with a Chromium reason outside QtWebEngine's list, and `interruptReasonString` then returns that unrelated text. The exact reason value was not read; this is inferred from the re-check.
