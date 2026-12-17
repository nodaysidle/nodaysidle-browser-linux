# HANDOFF: nodaysidle-browser-linux

Date: 2026-12-08, last rewritten that day at the `v0.6.0` release. For the agent taking over. Read this file, then `AGENTS.md`, then
`dev/FEATURES.json`. Run `trail ask "<task>"` before exploring: `.trail/learnings/` holds what
earlier sessions decided and ruled out, including everything below in more depth.

## Delusional-prompts run (2026-12-17) — done, pushed to master

Goal: the owner ran the `delusional-prompts` skill ("go study how the real thing works and make
it 100x better") and asked for **all ten plans, plan 04 as Candidate B**, one at a time in the
ranked order. Second order, same day, verbatim: "proceed when you finish i want it in omarchy menu
bar in Apps installed and pushed, and working perfectly. Dont write to me about nothing till you
make it done. i approve before hand i repeat i approve before hand that you push when its time to
push". That approval covered pushing the branch and master; it did not cover a tag or a release.

Done: every plan's result is in its file under `plans/delusional/` and in the ranked table of
`plans/delusional/README.md`; proof under `plans/delusional/proof/`. In short:
- 04 B: `nodaysidle-browser` is a launcher with no Qt; second launch 119.3 → 10.4 ms (11.4x).
- 09: 41 of 129 fixes have a test proven to fail on the old code; 1 new bug fixed (`9f45000`).
- 07: 215 rules, 123 proven, 4 broken and fixed (`34bb2ac`), 88 unknown.
- 05: `validate.sh --perf` gates suggest, history save, handoff, idle network and window memory.
- 01: suggest median 3.8x, p95 10x faster (`43ceb30`). 03: F13 and F14 reviewed by Gemini.
- 06: closing a window now hands its heap back (`malloc_trim`, `d168429`); 100 windows went
  from +24.1 MB to -1.0 MB per round. 02: 75 dead lines deleted. 08: skipped. 10: the skill
  `.claude/skills/measure-and-prove`.
- Branch `delusional/04-launcher` was fast-forwarded into `master` and both were pushed. No tag.
- Found while checking the install: a browser started with `--private` always said
  "settings.json could not be read" (since `d03a858`, in v0.7.0). Fixed in `src/prefs.cpp`, with
  two checks that fail on the old code (`plans/delusional/proof/install/`).
- The window-soak gate in `validate.sh --perf` can fail on unchanged code: four alternating runs of
  `6f48888` and `794b199` grew -1.3 to 63.6 MB against a 60 MB limit (`plans/delusional/proof/06/window-soak-noise.txt`).
  Re-run a single failure once; widening the warm-up would be the fix.

Installed for the owner: `sudo` needs a password here, so the install is the user-level one,
`scripts/install-desktop.sh`: `~/.local/bin/nodaysidle-browser`,
`~/.local/lib/nodaysidle-browser/nodaysidle-browser-app` and
`~/.local/share/applications/com.nodaysidle.Browser.desktop` (Exec with the absolute path).
These shadow the pacman package `0.7.0-1` in PATH and in the Omarchy Apps menu (the user
entry has the same id). After the next pacman upgrade, remove the user copy:
`rm ~/.local/bin/nodaysidle-browser ~/.local/share/applications/com.nodaysidle.Browser.desktop`
and `rm -r ~/.local/lib/nodaysidle-browser`.

Open for the owner:
- The package now installs two files: `/usr/bin/nodaysidle-browser` (launcher) and
  `/usr/lib/nodaysidle-browser/nodaysidle-browser-app`. No new dependency. `bin/install` and
  `scripts/install-desktop.sh` handle it. **The release tarball is made by hand**: from the next
  release it must hold both binaries side by side (the launcher looks for the app next to itself,
  then in `../lib/nodaysidle-browser/`).
- Reviewer: only `opencode run -m google/gemini-pro-latest` works as a second model family here
  (Gemini CLI 0.74 says the client is no longer supported; `codex` loops in a mise shim). Run it in
  a scratch copy (`git archive`), never in the repo.
- Not measured: DevTools windows, private windows and list reloads in the memory soak; cold start;
  a QML test that a private window writes no session.json (plan 02 review).
- Not verified on the owner's Hyprland: focusing the window after a handoff (the test seat runs sway).

## Release v0.7.0 (2026-12-16) — current truth

F11 to F16 are done and released as `v0.7.0`, on the owner's order. F17 (uBlock Origin Lite) is
dropped, also on the owner's order, because enabling an extension crashes inside QtWebEngine;
no extension code was ever in `src/`. The package is the one built at `2755105` on 2026-12-08,
which the owner has run since that day; the tarball holds the same binary. The commits after
`2755105` change documents and `dev/` only. Everything below is history.

## Takeover 2026-12-08 (second orchestrator)

A prior run span up ~7 parallel worktree sessions (one per `w/<name>`), exactly the pattern the
owner warned against. Those sessions are gone (none reachable via the agent bus); two left
orphaned headless seats + test browsers running (`nds-v07-core`, `nds-v07-clear`), which the
owner (or an approved cleanup) must stop — a kill was refused by the harness safety classifier.

All uncommitted worktree work was preserved first, non-invasively, under
`artifacts/takeover-2026-12-08/<wt>/` (every `git diff` + untracked file). Nothing is lost.

**Integrated into `v0.7-work` (cherry-picked from `w/core`, no merge noise):** F11 history Undo,
F12 folded-index suggestions, F12 off-thread history writes. `bash scripts/validate.sh` on the
result is green: build OK, qmllint clean, **5596 checks / 0 failed**, **41 QML tests / 0 failed**
(`artifacts/takeover-2026-12-08/validate-v07work-integrated.log`). Window-less contract checks
for these pass; benchmarks (F12 C03/C06) and the independent seat evaluation are still owed
before marking PASS.

**Per-feature state (worktree WIP is uncommitted and unverified unless noted):**

| ID | Scope | Where the work is | State |
|---|---|---|---|
| F11 | SW-after-clear, download partials, history Undo | **all three on `v0.7-work`** at `a17de58` | **code-complete, validate-green**; all 3 behaviours done (SW-clear hook-install + debug fixed, partials via `partialDownloadFor`); owes independent **seat** eval (C02–C05, C09) |
| F12 | No GUI stall: suggestions, history writes, list reload | **all three on `v0.7-work`** at `a17de58` | **code-complete, validate-green + benchmarks pass** (suggest 38µs, history 3µs, swap 8µs GUI); owes independent re-run to mark PASS (seat-free) |
| F13 | Adblock path/type rules, element hiding, opt-in updates | `w/adblock` WIP (`src/adfilter.cpp` 500 ln + 257 chg) and `w/lists` WIP (`src/listupdater.cpp` 688 ln + 694 chg) | substantial WIP, uncommitted, not built/verified |
| F14 | Web notifications via org.freedesktop.Notifications | `w/notify` WIP (`src/notifier.{cpp,h}` 529 ln + 573 chg) | substantial WIP, uncommitted, not built/verified |
| F15 | More than one window (spike-first) | `w/windows` WIP (`src/windows.{cpp,h}` 185 ln + 87 chg), has `artifacts/v07-windows/inventory.md` | started; S1/S2 spike completeness unconfirmed |
| F16 | DevTools | none | not started (waits on F15 window-creation design) |
| F17 | uBO Lite as loadable MV3 extension | `w/ext` tiny WIP (`src/main.cpp` +64 ln) | **blocked-ish**: spike hit a QtWebEngine SIGSEGV in `setExtensionEnabled` from `installFinished` (`docs/upstream/qtwebengine-extension-enable-crash/`); a 500ms-deferred enable avoided it but is timing-dependent. Owner decision owed |

**Progress log (takeover run):** `v0.7-work` now carries, in clean linear history, F11 (all three
behaviours) + F12 (all three + reproducible benchmarks), each `validate.sh`-green (5611 window-less
checks, 52 QML tests). Commits `6ebf363`→`a17de58`. The "not fixed" list that made the owner reject
v0.6.0 is code-complete; what remains for F11/F12 is **independent evaluation** (F11 needs a seat).

**Plan (advisor-blessed order), integrate one branch at a time, validate after each:**
1. ~~Finish the "not fixed" list: F11 (SW-clear + partials) and fold in F12's `w/adblock` reload
   commit, then produce F12 benchmarks.~~ **DONE (code); evaluation pending.**
2. F13 (treat `w/adblock` + `w/lists` as one unit — same files, one contract).
3. F14, then the F15 spike → F15 → F16, then F17 last.
Mark a feature PASS only after an independent evaluator runs its contract checks against a commit.
Memory is tight (~5 GB free, one test browser per agent) → at most 2–3 agents, never 7.
Do not push/tag/release while a known-defect list exists (owner's standing order).

## Where things stand

- **`v0.6.0` is released** (2026-12-08): annotated tag `v0.6.0` on `master`, which was
  fast-forwarded to the branch `polish-2026-12-07`; both pushed to `origin`, with a GitHub
  release carrying `nodaysidle-browser-0.6.0-1-x86_64.pkg.tar.zst` (351,181 bytes),
  `nodaysidle-browser-0.6.0-linux-x86_64.tar.gz` (335,542 bytes) and `SHA256SUMS`. The same
  files are in `dist/v0.6.0/` (gitignored). The assets were built from a clean export of
  `cef05b6`; the tagged commit differs from it only in documents and `dev/`.
- **Not installed by the agent.** Installing needs the owner's `sudo`:
  `sudo pacman -U dist/v0.6.0/nodaysidle-browser-0.6.0-1-x86_64.pkg.tar.zst`. Until the owner
  runs it, `pacman -Q nodaysidle-browser` says `0.5.0-1`.
- **The owner ordered the release on 2026-12-08**, in these words: "spin sonnet to help with
  this task to finish it install it git commit + push it", then "yes make a release note and
  tag it as the new version, but before that open the browser and check if everything works as
  it supposed to work".
- **Goal (the owner's /goal, restated 2026-12-08):** a polished, production-ready browser that
  beats what an Omarchy power user would otherwise pick (Helium, qutebrowser, Brave, Zen,
  Falkon, Chromium) on privacy by default, keyboard speed and reliability. The release does
  not finish that goal: see "Left to do" for the feature gaps.
- **`bash scripts/validate.sh` is green at the tag:** out-of-tree build, `qmllint: clean`,
  5565 window-less checks (4879 of them theme contrast pairs) and 41 QML tests.
- **What was checked on the seat before the tag** (three independent evaluators, evidence in
  `artifacts/eval-f09-01e75eb/`, `artifacts/eval-data-01e75eb/`,
  `artifacts/eval-browse-01e75eb/`):
  - everyday browsing, 16 flows at `01e75eb`: all work; three small defects found and fixed
    (`4013f6c`, then `cef05b6` after a re-check showed the first attempt at two of them did
    nothing), re-checked passing at `cef05b6`;
  - clear site data (contract checks plus the unloaded-tab case, 116 to 164 ms), password
    save and fill, the self-closing sign-in popup, the private window and every flag: all
    pass at `01e75eb`;
  - link hints C01 to C20 and five extra hostile-page checks: all pass at `01e75eb`; C09
    measured 538 to 574 ms (median 557 ms) against the 700 ms limit.
  - the release binary itself (`dist/v0.6.0/`), two short smokes: start, tabs, `Ctrl+K`, find,
    Settings and the GPC header, downloads, link hints, restart; flags, the private window,
    password save and fill, the popup offer, site clearing. All pass, no crash, no QML error.
  - F09's last check, C21 (130% zoom against the old build), finished after the tag and
    passes: 419 ms median against 1116 ms. F09 is `done` in `dev/FEATURES.json`, so every
    feature F01 to F10 is done. `master` is one documents-only commit past the tag for this.

## The six commits after the previous handoff (`e32c818..aba7e14`)

Another agent session (commits co-authored "Antigravity") added about 4,100 lines in 25
minutes on 2026-12-08, 03:17 to 03:42. `src/Main.qml` grew from 3.3k to 5.0k lines. Its own
evaluators ran at `aba7e14`; nobody else had read the code until the 2026-12-08 review wave
(see "Review wave" below).

Fixes it claims, by commit message:
- `567326b` adblock `$domain=` exception widening; IPv6 in `Vault::originOf` and
  `SiteData::hostOf`; instance socket fallback when `XDG_RUNTIME_DIR` is unset; importer reads
  SQLite WAL/journal and cleanses keys; `pdfPath` stem length.
- `b670b68`, `473b870`, `be41141` link hints: commit-time `clickPoint()` before new-tab and
  yank, one DOM node per badge, the host in the CSS top layer (`popover="manual"`), a replay
  queue for keys typed during the key-up drain, `hidePopover()` tamper handling.
- `be41141` a typed password travels from page to browser as a masked `save-masked` payload
  (`login.js`, `Vault::unmaskPayload`) instead of plain text in the console.
- `473b870`, `aba7e14` site clear runs on a pool of 1 to 6 hidden views; `sw-done` no longer
  destroys a view from inside its own console callback (that was a SIGSEGV at `473b870`).

**Features it added without a contract or a `dev/FEATURES.json` entry.** None is in the
README or the release notes yet, and none was planned through the harness:
- Strip tracking parameters and Global Privacy Control (`Sec-GPC: 1`), both in Settings.
- A bundled 681-domain tracker list (`src/blocklist_core.txt`).
- Local `!bangs` in the address bar.
- `Alt+Y` yank-link hint mode; `Ctrl+Shift+C` copies the clean address.
- MRU order and fuzzy ranking in the tab switcher.
- Lazy session restore and "Unload Tab".
- Hover link preview, `Alt+Enter` opens in a new tab, `Ctrl+U` view source, a find
  case-sensitivity toggle, a larger page context menu.
- Download shelf progress with Open and Retry.
- Passwords panel: inline "Add login" and a password generator.
- `F1` / `Ctrl+?` shortcuts overlay (`src/ShortcutsOverlay.qml`).
- `pkgbuild/PKGBUILD` and `src/main.cpp` say 0.6.0; PKGBUILD gained `optdepends`.

## Features (product harness in `dev/`)

A feature is marked PASS in `dev/FEATURES.json` only after an independent evaluator re-runs
the evidence against the commit. Each feature gets at most 2 repair rounds, then the owner
reviews it.

| ID | Feature | State | Contract | Evidence |
|---|---|---|---|---|
| F04 | Per-site zoom, settings store | PASS | `dev/contracts/F04.md` | `artifacts/20261207_204022_5b21b49/` |
| F05 | Ctrl+K tab switcher | PASS (changed since: MRU, fuzzy) | `dev/contracts/F05.md` | same |
| F06 | HTTPS-only, on by default | PASS (changed since: redirect path) | `dev/contracts/F06.md` | same |
| F07 | Clear cookies and site data | PASS at `e32c818`, re-run PASS at `aba7e14` | `dev/CONTRACT.md` (C01–C16) | `artifacts/eval-f07-smoke-aba7e14/REPORT.md` |
| F08 | Settings panel (Ctrl+,) | PASS at `13a4c03` (changed since: two toggles) | `dev/contracts/F08.md` | `artifacts/eval-r1-13a4c03/` |
| F09 | Keyboard link hints (Alt+F) | PASS at `01e75eb` (C21 run on `cef05b6`) | `dev/contracts/F09.md` (C01–C21) | `artifacts/eval-f09-01e75eb/REPORT.md` |
| F10 | Private window (Ctrl+Shift+N, `--private`) | PASS at `13a4c03` | `dev/contracts/F10.md` | `artifacts/eval-r1-13a4c03/` |

**F07.** It removes, for every origin of the site in history, open tabs or cookies, over https
and http: cookies (also those saved before a restart, read from Chromium's `Cookies` file),
localStorage, IndexedDB, Cache Storage, OPFS, service workers of open tabs, permissions and
the "Continue over HTTP" pass. Session storage is deliberately not cleared; it lasts until the
tab closes, and the confirmation text, README, release notes and contract say so. 40 origins
clear in 0.97 s at `aba7e14`. The 2,004-origin case (27.8 s before the pool) was not
re-measured.

**F09.** At `aba7e14` C09 (badges on a 5,000-link page within 0.70 s) measured 705 ms median on
the seat without a GPU and F09 was past its repair cap. The review wave's two paint changes
(`4ad024d`) brought it to 538 to 574 ms (median 557 ms), and the independent evaluation at
`01e75eb` passes all 21 checks. One mismatch is left for the owner: C09's text says
three-letter labels, and 816 badges need four. Do not reword the contract without the owner.

Release notes: `docs/releases/v0.6.0.md`, rewritten for the whole branch on 2026-12-08 (uncommitted
at the time of writing), with the README.

## Review wave of 2026-12-08

Five read-only scouts read the six commits at `aba7e14`: security, QML correctness, test gaps
(with mutation testing), performance and competitor research. No critical or high finding.
Their reports were kept only in a session scratchpad; what matters from them is below, and the
competitor research is committed as `docs/research/competition-2026-12.md`.

**Fixed and merged** (two implementers in worktrees; merges `01e75eb` and `1888101`):

| Commit | Fix |
|---|---|
| `9cea1ad` | instance socket never falls back to `/tmp` (`src/launch.{h,cpp}` is new) |
| `be8d707` | `--incognito`, `--private-window`, `--help`, `--version`. Omarchy's launcher probes `--help` for `MOZ_LOG` and passes `--incognito`; before this its private-browser key opened a normal window |
| `5c9f835` | ad-block `@@` exceptions honour `~site` negations |
| `dbb4509` | a list with a BOM keeps its first entry; a public-suffix-only line blocks nothing. Cost: a 500k-line hosts list parses in about 1.4 s, was 0.5 s, off the GUI thread |
| `339c075` | a second history clear keeps the Undo backup |
| `84ab4a3` | a backslash ends the host in `Backend::splitUrl` |
| `f730e2b` | site clear finds an IDN site's cookies (compares in punycode) |
| `8e1fc75` | masked password save is keyed by a per-run secret (`Vault::maskKey`, injected as `__ndMaskKey`) that no console line carries. The `// checks: begin/end` comments in `src/login.js` are how `tests/checks.cpp` finds the real masking code: keep them |
| `9367f07` | 65 more checks (fill gate, vault store, imports, bangs, cookie loading); 35 of 36 mutants killed, the survivor is equivalent |
| `0308c31` | download Retry only resumes, never navigates a tab |
| `4d033c3` | download shelf shows a name's real ending (`src/safetext.js`); `Backend::canOpenDownload` withholds Open for files that can run code |
| `c64f1cd` | site clear does not wait 3 s on an unloaded tab |
| `fd9fdec` | a sign-in popup that closes itself hands its save offer to the opener's window |
| `757efee` | Settings keeps the focused field in view; restored tabs get no MRU stamp; `Alt+Y` copies mail and phone links |
| `f05728c` | the hint overlay host is a plain `div` (a page could pre-define `nd-hints-root`). Fixtures that matched the host by name must match `html > div` |
| `4ad024d` | hints: popover shown before the badges are appended, badge shadow dropped |
| `ec0aa00` | dead branches removed in link hints and site clearing |

**Found and not fixed:**

- A site clear leaves the service workers of origins whose only tabs are unloaded or not yet
  restored. The release notes say so under "Known limits".
- The clearing page may leave an empty storage bucket and OPFS directory per origin (measured
  in stock Chromium 159, not in the app).
- Address-bar suggestions cost about 6 ms per keystroke over 5,000 history entries (a prefix
  index would make it about 0.4 ms). History is written on the GUI thread, about 21 ms per
  visit. A filter-list reload stalls the GUI thread about 37 ms at 300k domains.
- `src/adblock.h:20` may misstate which thread the interceptor runs on.
- Test gaps not started: importer fixtures, a seam around `decideRequest`, an injectable
  clock, the forwarded-console-line filter (QA rows 3, 4, 11, 12, 13).
- "Safer than other browsers" is not a claim this project can make: Arch's `qt6-webengine`
  trails Chrome's security fixes (the research agent measured 27 days or more; not
  re-checked). Defensible: private by default, small attack surface in its own code.

## In flight since 2026-12-08, after the release (read this first)

- **The owner rejected the state of `v0.6.0`** the same day: "Never ever commit and push a
  product that is not fixed and you know is not fixed as i said the /goal was that it must be
  up to the premium standards. Do fix the 'not fixed' part. then think of update the apps site
  and the other things, and if you spin off subagents take a look so they dont repeat the same
  task for hours."
- **Rule from that:** nothing is pushed, tagged or released while a known-defect list exists.
  All work is on the local branch `v0.7-work` (off `master` `1ff3cd1`), one worktree per agent
  under `.claude/worktrees/v07-<name>` on a branch `w/<name>`. The `v0.6.0` tag stays as it is.
- **Scope, with the owner's answers of 2026-12-08:** the contracts `dev/contracts/F11.md` to
  `F17.md` (all `todo` in `dev/FEATURES.json`).
  - F11: service workers after a site clear, download partials, history Undo.
  - F12: suggestions, history writes and list reloads off the GUI thread.
  - F13: ad blocking with path and type rules, element hiding, opt-in list updates.
    Scriptlets and YouTube in-player ads are out of the built-in blocker.
  - F14: web notifications. **`QT += dbus` is allowed** by the owner (QtDBus, in qt6-base).
  - F15: more than one window. F16: DevTools.
  - F17: uBlock Origin Lite through Qt's extension manager. The owner chose "Also allow uBO
    Lite", which reverses "no extensions" for extensions the user installs by hand.
  - **Passkeys are left out** by the owner's choice ("Leave passkeys out"): a named gap.
- **When all of it is fixed and verified:** release `v0.7.0`, install it on the owner's machine
  (needs their `sudo`), then update the apps site with its numbers. The owner's words: release,
  "and install on my pc on the same time".
- **Supervision rule:** an agent with no new commit or evidence file for 15 minutes is stopped
  and its diff read; two failed attempts at one thing means it stops and reports.
- **Memory is tight** (14 GB, about 5 free): one test browser per agent at a time.

## Left to do, in order

1. **Owner:** install `v0.6.0` (command above), and update the apps site
   (`nodaysidle-apps/data/apps.json` hard-codes version, date, file names, sizes and SHA-256).
2. **For the owner to choose from `docs/research/competition-2026-12.md`**, the gaps against
   Chrome, Helium, Brave, Zen and qutebrowser, in the research's order of weight: cosmetic,
   path and type filter rules with list updates; more than one window; DevTools; web
   notifications; Widevine opt-in; screen sharing; passkey UI; spellcheck; rebindable keys.
3. **Performance work found by the review, not started:** a prefix index for address-bar
   suggestions (about 6 ms per keystroke over 5,000 entries today), history writes off the
   GUI thread (about 21 ms per visit), the filter-list swap (about 37 ms stall at 300k
   domains).
4. **Site clear:** remove the service workers of origins whose only tabs are unloaded or not
   yet restored (stated as a known limit in the notes).
5. **Download shelf:** a failed download whose temp file Chromium renamed (a second download
   of the same name while the first partial existed) keeps its partial after Dismiss:
   `removePartialDownload` only knows the name `<file>.download`.
6. **The features the six commits added still have no contract in `dev/`.** The release
   evaluation covered them as a smoke test, not as a harness evaluation.
7. **History Undo** reverses the last "Clear all" only: clear, visit a page, clear, Undo
   brings back that one page, not the first clear's entries. Left as designed; say so if the
   owner asks.
8. **Test gaps not started:** importer fixtures, a seam around `decideRequest`, an injectable
   clock, the forwarded-console-line filter.
9. **Housekeeping:** the worktrees `.claude/worktrees/agent-ac798778218163060` and
   `agent-a20381df88fc50868` and their branches are merged and can be removed once no session
   has its working directory in them (`git worktree remove`, `git branch -d`).
   `scripts/ui-seat.sh start` sometimes prints "sway did not come up" although the seat is
   up (seen twice on 2026-12-08).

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

## Clean state (after the release, 2026-12-08)

- **Processes:** no test browser, headless seat, fixture server or test keyring is running
  (checked by executable path after the last evaluator stopped), and ports 19401 to 19460
  are free.
- **`/tmp`:** the validate caches `/tmp/nds-browser-{validate,checks,qmltests}-<hash>` were
  deleted; `scripts/validate.sh` rebuilds them.
- **Not touched, not ours:**
  - a Playwright driver under `kurekizmo/.venv`, part of the owner's Kurek daemon;
  - `/tmp/swarm.LjfI`, `/tmp/swarm.LKQM` and `/tmp/swarm.PyIP`, from sessions of 12-04 and
    12-05.
- **Still there:** two merged worktrees, `.claude/worktrees/agent-ac798778218163060` and
  `.claude/worktrees/agent-a20381df88fc50868`, with their branches; the owner's session had
  its working directory in the second, so neither was removed (see "Left to do").
- **In the checkout, uncommitted and never to be committed:** the `.claude/agents/*`
  deletions, `.claude/settings.json` and `opencode.json`, all older than this session.
- **Kept:** `artifacts/` (gitignored), which holds every evaluation's evidence.
- **History:** `HANDOFF.2026-12-03.prev.md` holds the earlier audits' tables. The 2026-12-02
  audit's own text (its L2, L3 and Batch 6) was never committed anywhere; L2 and L3 were
  re-derived by a fresh audit.

## Key files

| Path | What |
|---|---|
| `src/Main.qml` (~5.0k lines) | window, tabs, panels, site clear pool, hints glue |
| `src/backend.{h,cpp}` | history, `clickAt`, `copySecret`, `visitedOrigins` |
| `src/sitedata.{h,cpp}` | F07 site rules, cookie seeding from Chromium's file |
| `src/adblock.{h,cpp}` | request interceptor: blocking, filter lists, HTTPS-only |
| `src/prefs.{h,cpp}`, `src/SettingsPanel.qml` | settings |
| `src/hints.js` | F09 overlay |
| `src/TabSwitcher.qml` | F05 |
| `src/ShortcutsOverlay.qml` | F1 shortcut list |
| `src/login.js` | login detection, fill, masked save |
| `src/importer.{h,cpp}` | bookmarks, history and passwords from other browsers |
| `src/launcher.cpp`, `src/handoff.{h,cpp}` | the `nodaysidle-browser` command: no Qt; flags, usage text, version string and the fast handoff to a running window; otherwise execs `nodaysidle-browser-app` (sibling, or `../lib/nodaysidle-browser/`). Tested by `tests/launcher.sh` and `handoffChecks` |
| `src/main.cpp`, `src/launch.{h,cpp}` | the app: instance lock and socket, the slow handoff (private, Qt flags, no trusted runtime dir); `Launch::` wraps `Handoff::` |
| `src/safetext.js` | download names and link labels made safe to show |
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
