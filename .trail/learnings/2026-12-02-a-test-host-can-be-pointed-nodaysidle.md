---
title: A test host can be pointed at a local server only through the Chromium flags variable
author: Nodaysidle
date: 2026-12-02
branch: audit-fixes-2026-12-02
cost: { minutes: 14, tokens: 257145 }
id: l-eaff126a
scope: repo
status: active
src: agent
---

## Decided
- To test code that depends on a real host name (the ad blocker's first-party rule), map the host to the local test server with `QTWEBENGINE_CHROMIUM_FLAGS='--host-resolver-rules="MAP *.hotjar.com 127.0.0.1"'` and count the requests the server receives.

## Tried and ruled out
- Passing `--host-resolver-rules=...` as a program argument: ignored. The browser always sets `QTWEBENGINE_CHROMIUM_FLAGS` itself, and when that variable is set Qt drops the program's own arguments before they reach Chromium.

## Watch out
- The ad blocker's first-party rule compares the page with the blocklist entry that matched, not with the request host. Two different domains of one company are still blocked for each other; the list has no notion of an owner.
- The C++ side (history undo, damaged data files, import messages) can be tested without the browser: link `backend.cpp`, `vault.cpp` and `importer.cpp` into a small program, give it a throwaway `XDG_DATA_HOME` and a stub `secret-tool` on `PATH`.
