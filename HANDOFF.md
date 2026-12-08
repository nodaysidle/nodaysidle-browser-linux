# HANDOFF: nodaysidle-browser-linux

Date: 2026-12-08, last rewritten that day during the `v0.6.0` release run. For the agent taking over. Read this file, then `AGENTS.md`, then
`dev/FEATURES.json`. Run `trail ask "<task>"` before exploring: `.trail/learnings/` holds what
earlier sessions decided and ruled out, including everything below in more depth.

## Where things stand

- **Branch:** `polish-2026-12-07`, HEAD `1888101` when this was written, 62 commits past
  `master` @ `9f2bcc9`. `master` equals `origin/master` and release `v0.5.0`, which is the
  version installed on the owner's machine (`pacman -Q nodaysidle-browser` says `0.5.0-1`).
- **The owner ordered `v0.6.0` on 2026-12-08**, in these words: "spin sonnet to help with this
  task to finish it install it git commit + push it", then "yes make a release note and tag it
  as the new version, but before that open the browser and check if everything works as it
  supposed to work". So the order is: seat evaluation first, then notes, tag, push. Nothing is
  pushed, tagged or installed until the evaluation is read and its failures are fixed.
- **Goal (the owner's /goal, restated 2026-12-08):** a polished, production-ready release that
  beats what an Omarchy power user would otherwise pick (Helium, qutebrowser, Brave, Zen,
  Falkon, Chromium) on privacy by default, keyboard speed and reliability. The owner allows
  challenging existing rules and removing low-value code, and wants sub-agents used for the
  work.
- **`bash scripts/validate.sh` is green at `1888101`:** out-of-tree build, `qmllint: clean`,
  5468 window-less checks (4879 of them theme contrast pairs) and 40 QML tests.
- **In flight when this was written** (if you take over mid-run, check each before acting):
  - three independent evaluators on private seats `eval-hints`, `eval-data`, `eval-browse`,
    testing a `git archive` build of `01e75eb`; reports land in
    `artifacts/eval-f09-01e75eb/`, `artifacts/eval-data-01e75eb/` and
    `artifacts/eval-browse-01e75eb/` as `REPORT.md`. `git diff 01e75eb..1888101 -- src/` is
    one read-only accessor (`SiteData::siteCookies`), so their results hold for HEAD.
  - a worker adding checks for `Backend::canOpenDownload` to `tests/checks.cpp`. **It mutates
    `src/backend.cpp` temporarily in the main checkout.** Do not run `makepkg` or tag while
    `git diff --stat -- src/` prints anything.
  - uncommitted in the main checkout: `README.md` and `docs/releases/v0.6.0.md` (rewritten for
    0.6.0; the README's package sizes are still the 0.5.0 figures), this file.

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
| F09 | Keyboard link hints (Alt+F) | **20 of 21, C09 unmet; owner's call** | `dev/contracts/F09.md` (C01–C21) | `artifacts/eval-f09-aba7e14/REPORT.md` |
| F10 | Private window (Ctrl+Shift+N, `--private`) | PASS at `13a4c03` | `dev/contracts/F10.md` | `artifacts/eval-r1-13a4c03/` |

**F07.** It removes, for every origin of the site in history, open tabs or cookies, over https
and http: cookies (also those saved before a restart, read from Chromium's `Cookies` file),
localStorage, IndexedDB, Cache Storage, OPFS, service workers of open tabs, permissions and
the "Continue over HTTP" pass. Session storage is deliberately not cleared; it lasts until the
tab closes, and the confirmation text, README, release notes and contract say so. 40 origins
clear in 0.97 s at `aba7e14`. The 2,004-origin case (27.8 s before the pool) was not
re-measured.

**F09.** At `aba7e14` C01–C08 and C10–C21 pass, with the three rough edges of repair 1 fixed.
**C09 does not pass as written:** badges on a 5,000-link page must be on screen within
0.70 s; five runs on the headless software-rendered seat gave 686, 701, 705, 706 and 735 ms
(median 705 ms; the pre-repair build: 727 ms; a 10-link page: 277 ms). F09 is past its repair
cap (repair 1, then the "Wave 2" changes). The choices are the owner's: accept C09 as measured
on a seat without a GPU, order one more performance round, or hold F09. Do not reword the
contract to get a PASS. `dev/FEATURES.json` keeps F09 `in_progress` until then.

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

## Left to do, in order

1. **Read the three evaluation reports.** A FAIL is fixed and that check re-run on the fixed
   commit. UNVERIFIED is not a pass: run it or list it for the owner. F09 goes to PASS in
   `dev/FEATURES.json` only on an all-pass report; C09 over 700 ms stays the owner's call.
2. **Merge the `canOpenDownload` checks**, run `validate.sh`, and put the new check count in
   README line 246 and the notes' "Measured" section.
3. **Release `v0.6.0`** (ordered by the owner, see above):
   - commit README, notes, this file and `dev/FEATURES.json`; fast-forward `master`;
   - build the assets from a clean export of the tagged commit, never from a checkout a
     worker is editing: `git archive v0.6.0 | tar -x`, `makepkg -f --noconfirm` in its
     `pkgbuild/`, tarball from the package's files, `SHA256SUMS`, all in `dist/v0.6.0/`;
     the README's sizes must be those files' sizes;
   - annotated tag; push branch, `master` and tag with `NDS_ALLOW_PUSH=1` (the global
     pre-push hook blocks `master` and tags otherwise); `gh release create v0.6.0
     --verify-tag --latest -F docs/releases/v0.6.0.md` with the three assets; download them
     back and run `sha256sum -c`;
   - install needs the owner's `sudo`: give them
     `sudo pacman -U dist/v0.6.0/nodaysidle-browser-0.6.0-1-x86_64.pkg.tar.zst`.
4. **After the release:** update the vault page through `/claude-obsidian:save` (last save
   `80bd98d` in the vault records the pre-release state) and commit the vault; tell the owner
   the apps site (`nodaysidle-apps/data/apps.json`) hard-codes version, date, names, sizes
   and SHA-256 and needs a manual update; remove the two worktrees
   (`.claude/worktrees/agent-*`) and their branches once the owner's session has left them.
5. **For the owner to choose from `docs/research/competition-2026-12.md`:** cosmetic, path and
   type filter rules with list updates; more than one window; DevTools; web notifications;
   Widevine opt-in; screen sharing; passkey UI; spellcheck; rebindable keys.
6. **The features the six commits added still have no contract in `dev/`.** The release
   evaluation covers them as a smoke test, not as a harness evaluation.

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

## Clean state (as the previous sessions left it)

- **Processes:** no test browsers, headless seats, fixture servers or test keyrings were
  running when this session started (checked 2026-12-08).
- **Left in `/tmp`:** five sets of validate caches, `/tmp/nds-browser-{validate,checks,qmltests}-<hash>`,
  one per source path that ran `scripts/validate.sh`. They are safe to delete; validate
  rebuilds them.
- **Not touched, not ours:**
  - a Playwright driver under `kurekizmo/.venv`, part of the owner's Kurek daemon, running
    since 2026-12-06;
  - `/tmp/swarm.LjfI`, `/tmp/swarm.LKQM` and `/tmp/swarm.PyIP`, from sessions of 12-04 and
    12-05.
- **Removed:**
  - every worktree and its branch (`f07-clear-site-data`, `f08-settings-panel`,
    `f09-link-hints`, `f10-private-window`, `f09-repair1`); their work is on this branch;
  - the scratch builds;
  - the seat state in `/run/user/1000/nds-*`.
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
| `src/main.cpp`, `src/launch.{h,cpp}` | instance lock and socket; flags, usage text and the version string |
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
