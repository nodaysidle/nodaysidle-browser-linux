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
    keyring calls give up after 2 minutes (time to type a keyring password); importer waits for its thread at exit; vault save/import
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
  GUI thread and reloaded when the folder changes; `@@` exceptions, also site-scoped ones
  (`$domain=`); trailing-dot hosts handled. Site info shows the count and opens the folder. The
  browser never downloads a list itself. Measured with the real EasyList + EasyPrivacy +
  StevenBlack: 174k domains in 150 ms off-thread, 100k lookups in 62 ms, no false hits on 13
  common first-party hosts (google, github, youtube, reddit, CDNs).
- **Checks:** 4946 pass, including the list parser, the unreadable-file guard and address
  filtering. Smoke run of the real binary (offscreen, scratch profile): forwarding, filtering,
  SIGTERM save, concurrent launch and session restore all verified.

- **Runtime check of the QML fixes** (real build, scratch profile, offscreen, driven over
  `QTWEBENGINE_REMOTE_DEBUGGING` with Node's WebSocket: `Input.dispatchMouseEvent` gives real
  user-gesture clicks): `target=_blank` and `window.open` open a tab with the right address,
  `window.open` keeps its opener and `postMessage` arrives; `requestFullscreen` succeeds and
  exits; `__ndTheme` exists on `qrc:/home.html` and is `undefined` on a site; SIGTERM saves the
  session with the new tabs. A second launch 42 s after the first (past `QLockFile`'s default
  30 s stale age; the lock now has `setStaleLockTime(0)`) forwards its URL to the owner.
- **Fix-up after the advisor's review:** Ask's conversation resets on a real page load only, not
  on `pushState`; a new-window request with no view removes its tab instead of leaving a blank
  one.

- **Features (harness `dev/`, contracts in `dev/contracts/`):**
  - F04 per-site zoom on a new settings store (`src/prefs.{h,cpp}`, `settings.json`, 0600,
    debounced, corrupt file set aside, unreadable file never overwritten). Repair round 1
    after evaluation (IPv6 hosts, three weak checks). Ctrl+=/Ctrl+0 run with real keys.
  - F05 Ctrl+K tab switcher (`src/TabSwitcher.qml`) with QtQuickTest tests in `tests/qml/`.
  - F06 HTTPS-only, on by default: upgrade in the interceptor, local names and IPs exempt,
    loop stop, a bar with "Continue over HTTP" (session allow per host), no green badge
    for a failed load.
  - F04 (after repair round 1), F05 and F06 passed independent evaluation on `5f6ff9a`
    (`artifacts/20261207_204022_5b21b49/eval/`).
  - F07 clear cookies and site data (`src/sitedata.{h,cpp}`, site info). A site is its
    registrable domain (Qt's Public Suffix List plus the implicit `*` rule). Order: unregister
    service workers in the site's tabs, discard the tabs, clear each origin's storage from an
    empty page made there, delete cookies and permissions, reload. An adversarial TLS fixture
    proves it, including a `pagehide` write-back and a restart (contract `dev/CONTRACT.md`).
  - F07 evaluation 1 (2d475a1) failed: sessionStorage survived, and cookies saved by an
    earlier run were invisible (QtWebEngine 6.140's loadAllCookies never reports them).
    Repair round 1 is `50db3dc`: `SiteData::loadPersistedCookies` reads Chromium's `Cookies`
    SQLite file at start, and a one-shot DocumentCreation script wipes the cleared tab's
    sessionStorage. Builder evidence: `artifacts/20261207_224751_50db3dc/`. Evaluation 2 is
    running (`.../eval/`). One repair round is left before owner review.
  - F08 settings panel (`8d3cf19`, contract `dev/contracts/F08.md`): search engine (5 + custom
    https template), HTTPS-only, WebRTC local-network block (on), block autoplay (off), the
    filter-list folder. Every check passed on the seat, keyboard too
    (`artifacts/20261207_225219_8d3cf19/`). Evaluation running.
  - F09 link hints (`5d0367e` + `8bc12b6`, `dev/contracts/F09.md`, `src/hints.js`): isolated
    world, closed shadow root, a real click delivered to the page's own input item
    (`Backend::clickAt`, never through the window: a link under the toast's Undo was opened and
    Undo was not pressed). Evidence `artifacts/20261207_225820_5d0367e/`. Evaluation running.
  - F10 private window (`d03a858`, `dev/contracts/F10.md`): a separate `--private` process,
    off-the-record profile, `privateSession` flag on Backend/Preferences/Vault/AdBlocker; a
    file-by-file snapshot of a scratch HOME is identical after a private session. Chosen over a
    multi-window refactor after advisor review (trail learning). Evidence
    `artifacts/20261207_231423_d03a858/`. Evaluation running.
  - Release notes draft: `docs/releases/v0.6.0.md` (version numbers in PKGBUILD and main.cpp
    still say 0.5.0; bump them at release).
 (`scripts/ui-seat.sh`, `NDS_UI_SEAT=<name>` for a separate one): a private
  headless sway. Two runs on one seat type into each other's windows. Keys come from
  `wtype -s 400 … -s 400`, screenshots from `grim`, and buttons are pressed over AT-SPI. The
  real QML runs without touching the desktop. The trail learning says why.

## Changed, not exercised at runtime (owner checklist)
The headless seat can now run these. Until they are run, they stay on the owner's list:
1. Download a file: the shelf shows it, Save writes it to Downloads, the progress and "done"
   states change, Dismiss on a running download cancels it.
2. Dismiss a certificate warning (`https://self-signed.badssl.com/`): the lock stays red.
3. A camera or location prompt, then navigate away: the prompt goes.
4. Find (Ctrl+F) with text, switch tab: the count follows the new tab.
5. Address bar: type, arrow down, type more: no stale highlighted suggestion.
6. Passwords panel: Show a password, close and reopen: it is hidden again.

## Finish line for this branch
1. The ranked features below, one commit each, each with validate plus a runtime check.
2. Release notes for the next version in `docs/releases/`.
3. One review pass over the whole branch diff.
4. The checklist above handed to the owner.
Push, release and install wait for the owner's yes.

## Left
- Round results so far (evidence in `artifacts/`):
  - F07: **repair cap reached, owner decision needed.** Evaluation of repair 2 (`0a736d4`,
    `artifacts/20261207_233807_0a736d4/eval/`) passed C01–C14 as written: cookies, localStorage,
    IndexedDB, caches, service workers and permissions over https and http are cleared. The
    in-page sessionStorage wipe still fails outside the checks: a tab discarded at an earlier
    clear skips it on later cross-site documents (F1), a popup opened after the clear keeps old
    storage (F2), cross-site iframes (F3), pages can read the marker key (F4), a popup open at
    the clear keeps its storage (F5). This design failed three evaluations on three sets of
    cases. False as written until decided: contract 3.3 and C11's "never sees the marker",
    README line 316, the v0.6.0 notes' "every tab forgets the site's session storage". Options:
    (1) drop the sessionStorage wipe and claim only what passed, session storage lasting until
    the tab closes; (2) a new round with a different mechanism, replacing the view of affected
    tabs (a fresh view starts empty, `m12-reopen`) at the cost of their back/forward history;
    (3) hold F07 out of v0.6.0. Clearing also takes ~13.5 ms per origin (27.8 s for 2004).
  - F08: PASS (evaluated on `13a4c03`, `artifacts/eval-r1-13a4c03/`).
  - F09: repair 1 (`013a0a3`, built in a worktree as `c047546`, evidence
    `artifacts/20261208_002211_c047546/`) fixes the six round-1 findings: overlay removal,
    covered or vanished targets (refused with a toast, iframe chain checked), key-ups, the swap
    race, Alt+F→Alt+Shift+F. Known rough edges: a key held over 500 ms clicks then repeats to the
    page; a key pressed before the label key's release is dropped. C09's 0.7 s is ~1.08 s on the
    seat for old and new builds alike (a 10-link page takes 0.71 s there). Evaluation running.
  - F10: PASS (evaluated on `13a4c03`).
- Owner checklist run on `3635dd5` (`artifacts/checklist-3635dd5/`): 5 of 6 passed. Download
  Dismiss never removed the row, and find moved to the next match on every tab switch; both
  fixed in `6a6c02a` and re-checked on the seat.
- **Owner action:** the checklist agent's first keyring probe wrote one item (label `probe`,
  attribute `k`=`v`) into the owner's real login keyring, because its private bus had no HOME.
  It was left alone; `secret-tool search k v` shows it, `secret-tool clear k v` removes it.
  Report: `artifacts/checklist-3635dd5/INCIDENT-keyring-probe.txt`. Test runs must set HOME and
  every XDG dir on `dbus-run-session` itself, not inside it.
- Every `wtype`/`grim` call must set the seat's absolute `WAYLAND_DISPLAY` in that same command;
  the default one is the owner's desktop. The headless window loses activation when a wtype
  call ends: take focus screenshots while a wtype call is still running.
- F05 has no tests for PageUp/PageDown, Tab/Shift+Tab or the width clamp (evaluator note).
- Release notes `docs/releases/v0.6.0.md`; push/release/install need the owner's yes.

## Lost record
The 2026-12-02 audit's own text (its L2, L3 and Batch 6 list) was never committed and is not in
the vault or Supermemory. L9 and L10 were known from the README. L2/L3 were re-derived by a fresh
audit this session instead of being guessed.

## Key files
`src/Main.qml` (3.2k lines: window, tabs, panels), `src/backend.{h,cpp}`, `src/vault.{h,cpp}`,
`src/adblock.{h,cpp}` (request interceptor: blocking + HTTPS-only), `src/prefs.{h,cpp}`,
`src/TabSwitcher.qml`, `src/sitedata.{h,cpp}`, `scripts/ui-seat.sh`, `src/login.js`, `src/theme.cpp`, `tests/checks.cpp`, `scripts/validate.sh`.

## Open questions
- None blocking. Push, release and install need the owner's yes.

## Pitfalls (carried over, still true)
- The app is single-instance per profile: `instance.lock` in the data dir owns it, and the socket
  is `$XDG_RUNTIME_DIR/nodaysidle-browser.sock`. A test run with the real profile hands its URLs
  to the owner's running browser; run tests with a scratch `XDG_DATA_HOME`. An old v0.5.0
  process holds no lock and listens elsewhere, so do not start this build while one is open.
  Never `pkill -f` on the binary name; it matches your own shell.
- QML is compiled into the binary: run the fresh build, not the installed one.
- `WebEngineView` has `recentlyAudible`, no `audible`. Check `plugins.qmltypes` before binding.
- Background tabs are frozen: DevTools reads stale state until the tab is shown. In the
  headless seat `document.hasFocus()` is always false, so use a keydown listener instead.
- SIGSEGV on a renderer is swallowed by Chromium's handler; test crash handling with SIGKILL.
