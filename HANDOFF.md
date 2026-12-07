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

- **Fresh audit (5 Neon workers: security, Main.qml x2, core, competitor gap), applied after
  checking each claim against the code:**
  - Security: single-instance socket moved from `/tmp` to `$XDG_RUNTIME_DIR`; addresses from
    another launch normalised and limited to http/https/file/start page (50 URLs, 64 KiB);
    `normalizeUrl` drops CR/LF and only lets `qrc:` through for the start page; API calls follow
    same-origin redirects only; profile dir 0700 before the engine starts; Ask/Scam read page
    text in `ApplicationWorld`; `__ndTheme` given to the start page only; "Open Link in New Tab"
    only for web links; passwords CSV import refuses non-regular files and reads at most 20 MiB.
  - Reliability: a history/bookmarks file that exists but cannot be read is never saved over
    (and the user is told); short writes cancelled; a `QLockFile` decides profile ownership, so
    two launches at once give one process; `SIGTERM`/`SIGINT`/`SIGHUP` close the window cleanly;
    a link that starts the browser opens in front of the restored session instead of replacing it;
    keyring calls time out after 30 s; importer waits for its thread at exit; vault save/import
    failures reported instead of "saved"/"0 imported".
  - Speed: history written only when changed; suggest/search stop at the limit without
    lower-cased copies; session not re-written when unchanged; vault "last used" debounced (no
    AES+fsync per autofill); CSV import O(n); theme reload emits only on a real palette change and
    no longer watches `~/.local`; bookmark star no longer copies every bookmark into JS.
  - UI bugs: HTML5 fullscreen was off (QtWebEngine default) and is on, tied to its tab;
    `window.open`/middle-click tabs answered inside the signal (the request object dies after it);
    download shelf read a nonexistent `downloadState` (now `state`); dismissing a certificate
    warning no longer turns the lock green; a permission prompt dies with its page; crash overlay
    clears on any reload; stale address suggestions, find status, Ask/Scam callbacks, popup
    prompts and Escape behind context menus fixed; toast fits the window; passwords panel forgets
    shown passwords when closed and its actions are pressable by assistive tech.
- **Filter lists** (`src/adblock.{h,cpp}`): built-in 55 hosts plus every hosts, domain or
  `||host^` Adblock Plus list in `~/.local/share/nodaysidle-browser/blocklists/`, parsed off the
  GUI thread and reloaded when the folder changes; `@@` exceptions; trailing-dot hosts handled.
  Site info shows the count and opens the folder. The browser never downloads a list itself.
- **Checks:** 4946 pass, including the list parser, the unreadable-file guard and address
  filtering. Smoke run of the real binary (offscreen, scratch profile): forwarding, filtering,
  SIGTERM save, concurrent launch and session restore all verified.

## Left
- Features from the competitor gap (`/tmp/swarm.EyZu/features.out.md`, ranked): per-site zoom,
  tab switcher, clear site data, HTTPS-only, settings panel with privacy toggles, private window,
  link hints.
- Release notes for the next version; push/release/install need the owner's yes.

## Lost record
The 2026-12-02 audit's own text (its L2, L3 and Batch 6 list) was never committed and is not in
the vault or Supermemory. L9 and L10 were known from the README. L2/L3 were re-derived by a fresh
audit this session instead of being guessed.

## Key files
`src/Main.qml` (3.2k lines: window, tabs, panels), `src/backend.{h,cpp}`, `src/vault.{h,cpp}`,
`src/adblock.{h,cpp}`, `src/login.js`, `src/theme.cpp`, `tests/checks.cpp`, `scripts/validate.sh`.

## Pitfalls (carried over, still true)
- The app is single-instance per profile: `instance.lock` in the data dir owns it, and the socket
  is `$XDG_RUNTIME_DIR/nodaysidle-browser.sock`. A test run with the real profile hands its URLs
  to the owner's running browser; run tests with a scratch `XDG_DATA_HOME`. An old v0.5.0
  process holds no lock and listens elsewhere, so do not start this build while one is open.
  Never `pkill -f` on the binary name; it matches your own shell.
- QML is compiled into the binary: run the fresh build, not the installed one.
- `WebEngineView` has `recentlyAudible`, no `audible`. Check `plugins.qmltypes` before binding.
- SIGSEGV on a renderer is swallowed by Chromium's handler; test crash handling with SIGKILL.
