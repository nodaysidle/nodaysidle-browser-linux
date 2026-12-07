# HANDOFF: nodaysidle-browser-linux

Date: 2026-12-07. Branch `polish-2026-12-07`, cut from `master` @ `9f2bcc9` (= `origin/master`,
release `v0.5.0`). The previous handoff, with both earlier audits' tables, is archived in
`HANDOFF.2026-12-03.prev.md`.

## Goal
Take the browser from "audited and released" to a product that beats what an Omarchy power user
would otherwise pick (Helium, qutebrowser, Brave, Zen, Falkon) on what matters day to day:
privacy by default, keyboard speed, reliability. Constraints unchanged: no new library
dependency without the owner's yes, renderer sandbox on, zero telemetry.

## Done (this session, on the branch, not pushed)
- **L9:** Ask this page sends DeepSeek the address without query string, fragment or user info
  (`Backend::askPage`).
- **L10:** a copied password goes through `Backend::copySecret`: marked with
  `x-kde-passwordManagerHint: secret` (Omarchy's clipboard history,
  `/usr/share/omarchy/shell/plugins/clipboard/capture.sh`, skips such copies), cleared after 30 s
  or at quit unless the user copied something else since.
- **Check suite (audit upgrade B5 and more):** `tests/checks.pro` + `tests/checks.cpp`, run by
  `scripts/validate.sh` in a scratch profile with `QT_QPA_PLATFORM=offscreen`. It covers URL
  normalising and host splitting, history (privacy, cap, undo, corrupt file kept), the password
  clipboard, ad-block matching, and WCAG contrast of every theme token on every ground for all
  installed Omarchy themes plus three fixtures in `tests/themes/`. Uses only modules the app
  already links.

## Left
In progress; see the session's later entries below as they land.

## Lost record
The 2026-12-02 audit's own text (its L2, L3 and Batch 6 list) was never committed and is not in
the vault or Supermemory. L9 and L10 were known from the README. L2/L3 were re-derived by a fresh
audit this session instead of being guessed.

## Key files
`src/Main.qml` (3.2k lines: window, tabs, panels), `src/backend.{h,cpp}`, `src/vault.{h,cpp}`,
`src/adblock.h`, `src/login.js`, `src/theme.cpp`, `tests/checks.cpp`, `scripts/validate.sh`.

## Pitfalls (carried over, still true)
- The app is single-instance per uid (`QLocalServer` `nodaysidle-browser-<uid>`): a test run
  hands its URLs to the owner's running browser unless that one is closed. Never `pkill -f`
  on the binary name; it matches your own shell.
- QML is compiled into the binary: run the fresh build, not the installed one.
- `WebEngineView` has `recentlyAudible`, no `audible`. Check `plugins.qmltypes` before binding.
- SIGSEGV on a renderer is swallowed by Chromium's handler; test crash handling with SIGKILL.
