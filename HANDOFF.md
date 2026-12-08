# HANDOFF: nodaysidle-browser-linux

Date: 2026-12-08. For the agent taking over. Read this file, then `AGENTS.md`, then
`dev/FEATURES.json`. Run `trail ask "<task>"` before exploring: `.trail/learnings/` holds what
earlier sessions decided and ruled out, including everything below in more depth.

## Where things stand

- **Branch:** `polish-2026-12-07`. Its HEAD is the commit that adds this file, on top of
  `262c40e`, about 35 commits past `master` @ `9f2bcc9`. `master` equals `origin/master` and
  release `v0.5.0`, which is the version installed on the owner's machine. **Nothing is pushed,
  released or installed.** Each needs the owner's explicit yes.
- **Goal (the owner's /goal):** "finish the repaired browser", a polished, production-ready
  release that beats what an Omarchy power user would otherwise pick (Helium, qutebrowser,
  Brave, Zen, Falkon) on privacy by default, keyboard speed and reliability.
- **`bash scripts/validate.sh` is green at `262c40e`:** an out-of-tree build,
  `qmllint: clean`, 5133 window-less checks and 10 QML tests.
- **The goal is not reached.** Two evaluations remain; see "Left to do".
- **The previous session ended with a full cleanup at the owner's request.** No test browser,
  seat, fixture server, worktree or scratch file of it is left. See "Clean state" below.

## Features on the branch (product harness in `dev/`)

A feature is marked PASS in `dev/FEATURES.json` only after an independent evaluator re-runs
the evidence against the commit. Each feature gets at most 2 repair rounds, then the owner
reviews it.

| ID | Feature | State | Contract | Evidence |
|---|---|---|---|---|
| F04 | Per-site zoom, settings store | PASS | `dev/contracts/F04.md` | `artifacts/20261207_204022_5b21b49/` |
| F05 | Ctrl+K tab switcher | PASS | `dev/contracts/F05.md` | same |
| F06 | HTTPS-only, on by default | PASS | `dev/contracts/F06.md` | same |
| F07 | Clear cookies and site data | repair 3 done, **not re-evaluated** | `dev/CONTRACT.md` (C01–C16) | `artifacts/20261207_233807_0a736d4/eval/` |
| F08 | Settings panel (Ctrl+,) | PASS at `13a4c03` | `dev/contracts/F08.md` | `artifacts/eval-r1-13a4c03/` |
| F09 | Keyboard link hints (Alt+F) | repair 1 done, **not evaluated** | `dev/contracts/F09.md` (C01–C21) | `artifacts/20261208_002211_c047546/` (builder only) |
| F10 | Private window (Ctrl+Shift+N, `--private`) | PASS at `13a4c03` | `dev/contracts/F10.md` | `artifacts/eval-r1-13a4c03/` |

**F07, what it does.** It removes, for every origin of the site in history, open tabs or
cookies, over https and http:
- the site's cookies, including those saved before a restart (QtWebEngine 6.140 never reports
  those, so `SiteData` reads Chromium's `Cookies` file);
- localStorage, IndexedDB, Cache Storage and OPFS;
- service workers of open tabs;
- permissions and the "Continue over HTTP" pass.

**F07, what it doesn't.**
- Session storage is deliberately not cleared; it lasts until the tab closes. An in-page wipe
  failed three evaluations. After the options were put to the owner, the owner said "finish",
  so repair 3 (`262c40e`, past the cap) removed the wipe and narrowed every claim: the
  confirmation text, README, release notes and contract 3.3, C15 and C16.
- A follow-up the owner can order: replace affected tabs' views (a fresh view starts with empty
  session storage), at the cost of their back/forward list.
- Known: clearing takes about 13.5 ms per origin, so 27.8 s for 2004 origins of one site.

**F09.** Repair 1 (`013a0a3`) fixes the six round-1 findings: overlay removal, covered or
vanished targets, key-ups reaching the page, the swap race, iframe covers, and Alt+F then
Alt+Shift+F.
- Rough edges the builder left:
  - a key held over 500 ms clicks, then repeats to the page;
  - a second key pressed before the label key's release is dropped;
  - a `pointer-events:none` page element above the overlay can hide badges (the click still
    lands correctly).
- C09 says badges appear within 0.7 s on 5000 links. Both the old and new builds take about
  1.08 s on the headless seat, where even a 10-link page takes 0.71 s. If an evaluator calls
  C09 unmet, that is the owner's call. Do not reword the contract to get a PASS.
- An evaluator was stopped midway during cleanup. `artifacts/eval-r1-013a0a3/` holds its
  partial files: screenshots and timing runs, no verdict. Do not use it as a verdict.

**Earlier on the branch:**
- Audit fixes: the instance socket moved to `$XDG_RUNTIME_DIR`; copied passwords are kept out
  of clipboard history and cleared after 30 s; Ask sends no query string; and more.
- User filter lists in `~/.local/share/nodaysidle-browser/blocklists/`.
- The check suite.
- The owner's 6-item runtime checklist, run on the seat: 5 of 6 passed. Download Dismiss and
  find across tabs were fixed in `6a6c02a` and re-checked.

Draft release notes: `docs/releases/v0.6.0.md`. `pkgbuild/PKGBUILD` and `src/main.cpp` still
say 0.5.0.

## Left to do, in order

1. **Evaluate F09.** Run an independent evaluator on HEAD against `dev/contracts/F09.md`
   C01–C21.
   - Compare against `8bc12b6`, the pre-repair build.
   - Its fixture and cases are described in the contract and in
     `artifacts/20261208_002211_c047546/INDEX.txt`. Reproduce them; don't trust the builder's
     results.
   - On PASS, mark F09 in `dev/FEATURES.json`.
   - On FAIL, one repair round is left. After that, stop for the owner.
2. **Evaluate F07 and run a cross-feature smoke.** One independent evaluation at HEAD, from a
   clean `git archive` export:
   - F07 narrowed: C01–C09, C13, C15 and C16. Fixture and scripts:
     `artifacts/20261207_233807_0a736d4/eval/` (`lib.sh`, `site.py`, `run-*.sh`). Their
     `start_browser` must go through `scripts/ui-browser.sh` (see Testing rules).
   - A cross-feature smoke, because F09's repair touched `focusPage`, key handling and
     `Backend::clickAt` after F08 and F10 passed: Ctrl+K, the settings panel by keyboard, find
     across tabs, download Save then Dismiss, and Ctrl+Shift+N.
   - If F07 fails here, stop. There is no 4th round; report it to the owner as not done.
3. **Before a release, if the owner says yes:**
   - One review pass over the whole branch diff (`git diff master...HEAD`), by an agent that
     did not write it.
   - Bump 0.5.0 to 0.6.0 and finish `docs/releases/v0.6.0.md`.
   - Update the vault page `wiki/concepts/Nodaysidle-Browser-Linux.md` in
     `/home/arch/dev/nodaysidle/nodaysidle-vault`, through `/claude-obsidian:save`; that
     vault's `AGENTS.md` has the rules.
   - The vault's Stop hook fails on four stale Cascade V3 claims. The owner says they are
     legacy: ignore them.
4. **Optional:** F05 has no tests for PageUp/PageDown, Tab/Shift+Tab or the width clamp.

## Owner actions outstanding (repeat them in your final report)

- An agent's keyring probe left one item (label `probe`, attribute `k`=`v`) in the owner's real
  login keyring. The owner removes it with `secret-tool clear k v`. Report:
  `artifacts/checklist-3635dd5/INCIDENT-keyring-probe.txt`.
- On 2026-12-08, test keyrings started by an evaluator showed password dialogs on the owner's
  screen about 17 times. The owner typed their real (sudo) password into them. Those throwaway
  keyring files were shredded, and the owner was advised to change that password.

## Testing rules (each was learned the hard way)

- **Never touch the owner's desktop, bus or keyring.**
  - Start a private headless seat with `NDS_UI_SEAT=<name> scripts/ui-seat.sh start`. It
    prints an absolute `WAYLAND_DISPLAY`.
  - Start every test browser with `scripts/ui-browser.sh <bin> <dir> [args]`. It gives the
    browser an empty environment, HOME and XDG under `<dir>`, and a private D-Bus with an
    unlocked scratch keyring. It prints `BROWSER_PID` and `DBUS_SESSION_BUS_ADDRESS`; pass the
    latter to AT-SPI tools.
  - Never launch the browser with only `XDG_*` prefixes. The browser looks up its vault key in
    the keyring at start, and that lookup reaches the owner's keyring.
  - The same applies to any evaluator you start: put this rule in its brief.
- **Every `wtype` or `grim` command sets `WAYLAND_DISPLAY=<absolute seat socket>` itself.** The
  shell default is the owner's real screen. Start wtype calls with `-s 400 -k Shift_L -s 300`,
  because the first key can be dropped.
- **Focus screenshots:** the headless window loses activation when a wtype call ends, and its
  focus rings vanish. Take the screenshot while a backgrounded wtype call with a trailing
  `-s 6000` is still running.
- **Never press anything that opens a folder or an external app** ("Open filter list folder",
  "Show the file"). xdg-open reaches the owner's desktop.
- **Isolate runs and clean up after them.**
  - Give each run its own seat and ports; check `ss -ltn` first.
  - Stop only your own processes, by PID, after checking `/proc/<pid>/exe`. After a rebuild it
    reads `<path> (deleted)`. Never use `pkill -f`.
  - Clean up when done. The owner asked for every leftover to be removed.
- **Test the fresh build.** QML is compiled into the binary. A second normal launch with the
  same `XDG_RUNTIME_DIR` hands its URLs to the running browser and exits.
- **Reading state:** page state comes from `QTWEBENGINE_REMOTE_DEBUGGING` (DevTools), and
  buttons are pressed by accessible name over AT-SPI. Background tabs are frozen, so read a tab
  after showing it.

## Repo rules (from `AGENTS.md` and the owner)

- No new library dependency (`QT +=`, `LIBS`, PKGBUILD `depends`) without the owner's yes.
  The renderer sandbox is always on: never `--no-sandbox`. Zero telemetry.
- Stage files by path. Never commit the `.claude/agents/*` deletions, `.claude/settings.json`
  or `opencode.json`; they predate this work.
- Commit messages end with the `Co-Authored-By:` line the harness gives you.
- Run `trail check` before committing. Save what the diff can't say with `trail note`, and
  commit it with `git add -f`.
- Fix stale docs yourself (README, HANDOFF, contracts, release notes) when a change makes them
  wrong.
- Replies to this owner start with `ALAN`.

## Clean state (left by the previous session)

- **Processes:** no test browsers, headless seats, fixture servers or test keyrings are
  running.
- **Not touched, not ours:**
  - a Playwright driver under `kurekizmo/.venv`, part of the owner's Kurek daemon, running
    since 2026-12-06;
  - `/tmp/swarm.LjfI`, `/tmp/swarm.LKQM` and `/tmp/swarm.PyIP`, from sessions of 12-04 and
    12-05.
- **Removed:**
  - every worktree and its branch (`f07-clear-site-data`, `f08-settings-panel`,
    `f09-link-hints`, `f10-private-window`, `f09-repair1`); their work is on this branch;
  - the scratch builds;
  - validate's caches in `/tmp/nds-browser-*`; it rebuilds them;
  - the seat state in `/run/user/1000/nds-*`.
- **Kept:** `artifacts/` (gitignored), which holds every evaluation's evidence.
- **History:** `HANDOFF.2026-12-03.prev.md` holds the earlier audits' tables. The 2026-12-02
  audit's own text (its L2, L3 and Batch 6) was never committed anywhere; L2 and L3 were
  re-derived by a fresh audit.

## Key files

| Path | What |
|---|---|
| `src/Main.qml` (~3.3k lines) | window, tabs, panels, site clear, hints glue |
| `src/backend.{h,cpp}` | history, `clickAt`, `copySecret`, `visitedOrigins` |
| `src/sitedata.{h,cpp}` | F07 site rules, cookie seeding from Chromium's file |
| `src/adblock.{h,cpp}` | request interceptor: blocking, filter lists, HTTPS-only |
| `src/prefs.{h,cpp}`, `src/SettingsPanel.qml` | settings |
| `src/hints.js` | F09 overlay |
| `src/TabSwitcher.qml` | F05 |
| `src/main.cpp` | instance lock and socket, `--private` |
| `src/vault.{h,cpp}` | passwords |
| `tests/checks.cpp`, `tests/qml/`, `scripts/validate.sh` | test suite |
| `scripts/ui-seat.sh`, `scripts/ui-browser.sh` | headless testing |

## Pitfalls (still true)

- `WebEngineView` has `recentlyAudible`, not `audible`. The download property is `state`.
  Check `plugins.qmltypes`: an unknown property silently reads as undefined.
- A QML Repeater over a JS array hands each delegate a copy as `modelData`. Match entries by
  a field, never by identity.
- `WebEngineNewWindowRequest.openIn` must be called inside its signal handler.
- Chromium's handler swallows SIGSEGV in a renderer, so test crash handling with SIGKILL.
