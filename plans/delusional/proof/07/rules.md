# Plan 07: every hidden rule, proven or broken

**215 rules: 123 proven, 4 broken, 88 unknown.**

| guard | rules |
|---|---|
| an existing check only | 76 |
| a new check only (`tests/rules.inc`) | 37 |
| an existing and a new check | 12 |
| seat only (needs a window, a page or a running engine) | 58 |
| unguarded | 32 |

The unguarded rules are process rules, rules about deleted pre-Qt code, timing targets, and three of the broken rules (their probes stay out of the suite). The fourth broken rule, the history cap, has an existing check, but that check covers only the recordVisit path.

- Sources: the Decided and Watch out parts of every `.trail/learnings/*.md`, `AGENTS.md`, `dev/CONTRACT.md`, `dev/contracts/F02.md` to `F17.md`, the "How it works" part of `README.md`, and every `Q_ASSERT`/`assert` in `src/` (there are none). A few rows come from code comments and constants. Those rows say so in their text.
- New checks: `tests/rules.inc`, entry `ruleChecks(dataDir)`, called right after `sessionChecks()` in `tests/checks.cpp` (the only two lines changed there). Every check name starts with `rules R-…`. The fuzzers use fixed seeds and bounded loops. In four timed runs, the whole group took 244 to 289 ms.
- The group takes a snapshot of the suite's data folder before and after, and checks that nothing changed. Fuzzed files and the key check use their own temporary folders.
- No product code changed.

## Broken rules

Each one has a probe in `plans/delusional/proof/07/broken/repro.cpp`. From the repository root:

```sh
d=$(mktemp -d) && qmake6 -o "$d/Makefile" tests/checks.pro -after "SOURCES -= checks.cpp" "SOURCES += $PWD/plans/delusional/proof/07/broken/repro.cpp" && make -C "$d" -j8 && QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$d/nds-checks" all
```

Replace `all` with `history-load-cap`, `session-tab-drift`, `session-window-drift` or `settings-4mib` to run one probe. On this branch all four print FAIL and the command exits non-zero.

| id | rule it breaks, and where the rule is written | smallest failing input | what happens | cause |
|---|---|---|---|---|
| R179 | F15 C07: "both windows back with their tabs and active tab". C08 only says "the damaged one skipped", and the existing check is named "damaged window entries skipped and index clamped", so clamping after the skip is tested but the drift is not. | `{"version":2,"windows":[{"urls":[0,"https://a.example/","https://b.example/"],"index":1}]}` | the window selects b.example; a.example was selected when it was saved | `cleanUrls` drops the damaged entry first, then `index` is applied to the shorter list (`src/session.cpp`) |
| R180 | F15 C07, as above | `{"version":2,"windows":[0,{"urls":["https://a.example/"]},{"urls":["https://b.example/"]}],"active":1}` | b.example's window is made active; a.example's window was active | damaged windows are skipped first, then `active` is applied to the shorter list (`src/session.cpp`) |
| R090 | inferred from F04 behaviour 1: "A damaged file is set aside". No source says a valid file is always read; the code has no comment on the 4 MiB read. | a valid settings file of 4,194,305 bytes: `{"httpsOnly":false,"x":"aaa…"}` | the file is renamed `.corrupt-<time>` and httpsOnly reads true | `Preferences::load` reads only 4 MiB (`file.read(4 * 1024 * 1024)` in `src/prefs.cpp`), so the cut JSON fails to parse and is treated as damage |
| R146 | not in the listed sources: the constant `maxHistoryEntries = 5000` in `src/backend.cpp` and the existing check "history is capped at 5000" | a `history.json` array of 5,001 valid entries | 5,001 entries load | `Backend::loadHistory` appends every entry. The cap is applied only in `recordVisit`, `addImportedHistory` and `undoClearHistory` |

The browser's own saves never write a session with a damaged entry (`src/windows.cpp` writes only non-empty string URLs). The two session drifts therefore need a hand-edited or partly damaged file, which is the case C08 is about. A history file goes over 5,000 entries only if something else writes it, or if an older build without the cap wrote it.

## The new checks catch real bugs

Each mutation below was applied to a scratch copy of `src/`, then the suite was run against that copy. Every mutation failed at least one new check:

| mutation | new check that failed | an existing check failed too |
|---|---|---|
| `src/session.cpp`: URLs are no longer trimmed | R-SESSION-SHAPE (seed 26) | no |
| `src/prefs.cpp`: a flag of the wrong type is converted to bool instead of defaulted | R-SETTINGS-TYPES (seed 1, blockAutoplay) | no |
| `src/importer.cpp`: a doubled quote stays doubled | R-CSV-ROUNDTRIP | yes |
| `src/backend.cpp`: a damaged history file is not set aside | R-HISTORY-DAMAGED | yes |
| `src/adfilter.cpp`: a selector may contain `{` and `}` | R-COSMETIC-ONLY-HIDES | yes |
| `src/importer.cpp`: the regular-file gate is removed | R-CSV-GATE (folder, /dev/zero, missing file) | no |
| `src/backend.cpp`: the DeepSeek key is written to the data folder | R-KEYS-NOT-WRITTEN | no |
| `src/login.js`: messages no longer carry the origin | R-LOGIN-ORIGIN | yes |
| `src/Main.qml`: the assistant's answer becomes RichText | R-ASSIST-PLAINTEXT | no |
| `src/TabSwitcher.qml`: a tab title becomes StyledText | R-SWITCHER-PLAINTEXT | no |
| `src/prefs.cpp`: the template limit becomes 4,096 | R-TEMPLATE-2KIB | yes |
| `src/main.cpp`: the permission policy becomes StoreOnDisk | R-PERMISSIONS-IN-MEMORY | no |

No mutation was run for R-CSV-HOSTILE, R-CSV-UNTERMINATED, R-ABP-NO-BACKTRACK, R-SESSION-ROUNDTRIP or the other static checks.

## Verification

`bash scripts/validate.sh` was run with BUILD_DIR, CHECKS_DIR and QMLTESTS_DIR outside the tree and exited 0. The suite printed `checks: 6415 passed, 0 failed (125 themes, 5125 contrast pairs)`. The QML tests printed `52 passed, 0 failed`.

## Rules

Status:

- **proven**: a check in the suite runs the rule and passes.
- **proven (static)**: the check reads the source text instead of running the code.
- **broken**: a probe fails, with the smallest input found.
- **unknown**: nothing here could run the rule, and the cell says why.

"Seat only" rules need a window or a running engine. This task ran none of them.

| id | rule | source | check | status |
|---|---|---|---|---|
| R001 | No change adds a Qt module or library (QT +=, LIBS, PKGBUILD depends) without the owner's yes. | AGENTS.md | unguarded | unknown (process rule: the yes is a person's act) |
| R002 | `bash scripts/validate.sh` exits 0. | AGENTS.md | scripts/validate.sh | proven (exit 0 on this branch) |
| R003 | Every UI check runs on the private headless seat. | AGENTS.md; .trail/learnings/2026-11-05-drive-the-browser-in-a-nested-nodaysidle.md; .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | unguarded | unknown (process rule for whoever tests) |
| R004 | Every wtype/grim command sets the headless seat's absolute WAYLAND_DISPLAY itself. | AGENTS.md; .trail/learnings/2026-11-08-to-send-keys-to-a-page-nodaysidle.md | unguarded | unknown (process rule for whoever tests) |
| R005 | Every test browser starts through scripts/ui-browser.sh, sealed from the owner's D-Bus, keyring and display. | AGENTS.md; .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | unguarded | unknown (process rule for whoever tests) |
| R006 | Every other test program that may crash runs under `prlimit --core=1:1 --`. | AGENTS.md | unguarded | unknown (process rule for whoever tests) |
| R007 | No source passes a sandbox-off switch (--no-sandbox, --disable-*-sandbox, QTWEBENGINE_DISABLE_SANDBOX, --single-process). | AGENTS.md; .trail/learnings/2026-11-08-the-chromium-renderer-sandbox-stays-on-nodaysidle.md | R-SANDBOX | proven (static: reads the source text) |
| R008 | The browser sends no telemetry, analytics beacon or remote log. | AGENTS.md; README.md | seat only (needs a packet capture of a running browser) | unknown (seat only; not run in this task) |
| R009 | After Deny, a permission is reset so the site can ask again. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md | seat only (QML permission bar) | unknown (seat only; not run in this task) |
| R010 | A granted permission is kept in memory only (every profile uses the StoreInMemory policy). | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md | R-PERMISSIONS-IN-MEMORY | proven (static: reads the source text) |
| R011 | The request interceptor's shared state is read-only or atomic. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md | adblockChecks (F12 C07: matching on threads during a swap) | unknown (only the rule swap is exercised across threads; the other fields are not) |
| R012 | Geolocation is refused without a prompt. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md; .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (QML onPermissionRequested) | unknown (seat only; not run in this task) |
| R013 | The ad blocker never blocks the page's own main-frame navigation. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md | seat only (needs a real request in the interceptor) | unknown (seat only; not run in this task) |
| R014 | A request is not blocked when the page itself is on the matched blocklist entry (first party). | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md; .trail/learnings/2026-12-02-a-test-host-can-be-pointed-nodaysidle.md | adblockChecks | proven |
| R015 | The first-party test compares the page with the matched entry, not with the request host. | .trail/learnings/2026-12-02-a-test-host-can-be-pointed-nodaysidle.md | adblockChecks | proven |
| R016 | A list reload swaps one immutable rule set whole; requests keep the old set until the swap. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md; dev/contracts/F12.md | ruleSwapChecks, adblockChecks (F12 C07) | proven |
| R017 | AdBlocker::waitForLists delivers the finished signal, so the caller sees the new rules. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | adblockChecks, privateSessionChecks (both wait, then match) | proven |
| R018 | A trailing dot on a host ("ads.example.com.") does not escape a host rule. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | adblockChecks | proven |
| R019 | Saved logins are sealed with AES-256-GCM, and a changed byte does not open. | .trail/learnings/2026-11-05-saved-logins-live-in-a-keyring-nodaysidle.md; README.md | vaultChecks | proven |
| R020 | The vault key lives in the desktop keyring. | .trail/learnings/2026-11-05-saved-logins-live-in-a-keyring-nodaysidle.md | seat only (needs a keyring; the suite uses a direct key on purpose) | unknown (seat only; not run in this task) |
| R021 | The login agent's console channel is honoured only with the per-run nonce. | .trail/learnings/2026-11-05-saved-logins-live-in-a-keyring-nodaysidle.md; .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md | vaultChecks (LoginJs); tst_workerclear test_consoleChannelNeedsTheNonce | proven |
| R022 | Every login.js message carries the sending document's location.origin. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | R-LOGIN-ORIGIN | proven (static: reads the source text) |
| R023 | A fill or save request whose origin is not the site the tab shows is dropped. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (QML loginMessage handler) | unknown (seat only; not run in this task) |
| R024 | The fill script fills only while location.origin still equals the origin it was made for. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | R-FILL-RECHECK | proven (static: reads the source text) |
| R025 | A password is filled only into the field the person clicked or typed in. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (login.js in a page) | unknown (seat only; not run in this task) |
| R026 | A password is filled only into a field that can be seen. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (login.js seen() in a page) | unknown (seat only; not run in this task) |
| R027 | Save detection needs a real key press or click in the last 5 s. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (login.js markGesture in a page) | unknown (seat only; not run in this task) |
| R028 | Escape denies a pending permission prompt only when nothing else uses Escape. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (QML Shortcut) | unknown (seat only; not run in this task) |
| R029 | Password fill is allowed only on https, http://127.0.0.1 and http://localhost. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | vaultChecks (passwordFillAllowed) | proven |
| R030 | Text on a tinted state uses the on-tint inks and clears the contrast floor in every installed theme. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | themeChecks | proven |
| R031 | The tint constants in src/theme.cpp equal the contrast check's copy in tests/checks.cpp. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md; src/theme.cpp | R-TINT-COPY | proven (static: reads the source text) |
| R032 | Every Qt.alpha(theme.accent, x) in the QML lies within [0.12, 0.34], and every red tint is 0.14. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | R-TINT-QML | proven (static: reads the source text) |
| R033 | A new-window request is answered with openIn synchronously, in the same handler. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | seat only (QML openRequestInTab) | unknown (seat only; not run in this task) |
| R034 | A site is the registrable domain, using the public suffix list plus its implicit * rule. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; dev/CONTRACT.md | siteDataChecks, idnSiteChecks | proven |
| R035 | nas.lan and printer.lan are two sites, and foo.github.io never reaches bar.github.io. | dev/CONTRACT.md | siteDataChecks | proven |
| R036 | An IP address is a site of its own. | dev/CONTRACT.md | siteDataChecks | proven |
| R037 | Partitioned (CHIPS) cookie rows are not counted for a site. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | cookieFileChecks, siteDataChecks (top_frame_site_key) | proven |
| R038 | A private window writes nothing under the data folder. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; dev/contracts/F10.md; README.md | privateSessionChecks; R-SETTINGS-DAMAGED (private part) | proven |
| R039 | The private no-write check is not vacuous: a normal window does write. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | privateSessionChecks | proven |
| R040 | clickAt answers clicked, refused or noinput, and only noinput falls back to a script click. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md; dev/contracts/F09.md | seat only (needs a WebEngineView) | unknown (seat only; not run in this task) |
| R041 | Page fullscreen is enabled. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | seat only (QML) | unknown (seat only; not run in this task) |
| R042 | Fullscreen belongs to the tab that asked, and leaving that tab ends it. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | seat only (QML) | unknown (seat only; not run in this task) |
| R043 | QML reads a download's `state`, never the nonexistent `downloadState`. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | R-DOWNLOAD-STATE | proven (static: reads the source text) |
| R044 | The hidden site-clearing page declares `<link rel=icon href='data:,'>`, so it fetches no favicon with the site's cookies. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | R-CLEAR-FAVICON | proven (static: reads the source text) |
| R045 | The back/forward cache is not used. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | seat only (navigation in a running engine) | unknown (seat only; not run in this task) |
| R046 | A hint is committed when every key pressed during hints is released, or after 500 ms. | .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md; dev/contracts/F09.md | seat only (QML key handling) | unknown (seat only; not run in this task) |
| R047 | hints.js clears the overlay only after the page has seen the real click (or 1 s). | .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md; dev/contracts/F09.md | seat only (a page) | unknown (seat only; not run in this task) |
| R048 | A page that removes the overlay host gets it back once; the second time hints are cancelled. | .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md; dev/contracts/F09.md | seat only (a page) | unknown (seat only; not run in this task) |
| R049 | The hint overlay host is a plain element with a closed shadow root, never the custom element nd-hints-root. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md; dev/contracts/F09.md | R-HINT-HOST | proven (static: reads the source text) |
| R050 | The browser writes no key of its own (`__nodaysidle…`) into a page's storage. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; .trail/learnings/2026-12-08-clearing-a-site-leaves-session-storage-nodaysidle.md; dev/CONTRACT.md | R-NO-STORAGE-KEY | proven (static: reads the source text) |
| R051 | The withdrawn per-tab sessionStorage wipe stays out of the code. | .trail/learnings/2026-12-08-clearing-a-site-leaves-session-storage-nodaysidle.md; dev/CONTRACT.md | R-WIPE-WITHDRAWN | proven (static: reads the source text) |
| R052 | --incognito and --private-window are aliases of --private. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | argumentChecks | proven |
| R053 | An unknown option never undoes a private flag. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | argumentChecks | proven |
| R054 | --help and --version are decided by argument parsing alone, before any window or profile exists. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | argumentChecks | proven |
| R055 | The help text does not mention MOZ_LOG. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | argumentChecks | proven |
| R056 | Dismissing a failed download deletes its `.download` partial through Backend::removePartialDownload. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md; dev/contracts/F11.md | downloadOpenChecks | proven |
| R057 | A finished file or another download's partial is never removed by a dismiss. | dev/contracts/F11.md | downloadOpenChecks | proven |
| R058 | Dismiss skips the delete while another unfinished row has the same name. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | seat only (QML dismissDownload) | unknown (seat only; not run in this task) |
| R059 | login.js keeps its `// checks: begin/end` markers, and the suite runs the code between them. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | vaultChecks (LoginJs) | proven |
| R060 | PKGBUILD pkgver equals Launch::version. | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | R-VERSION | proven (static: reads the source text) |
| R061 | main() sets the application version from Launch::version. | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | R-VERSION | proven (static: reads the source text) |
| R062 | Release notes for the current version exist at docs/releases/vX.Y.Z.md. | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | R-RELEASE-NOTES | proven (static: reads the source text) |
| R063 | Tags from v0.4.0 on are annotated. | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | unguarded | unknown (git state of the published repository, not code) |
| R064 | Pushing master or a tag needs the owner's yes (pre-push hook). | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | unguarded | unknown (process rule) |
| R065 | The page assistant asks deepseek-flash. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-MODEL | proven (static: reads the source text) |
| R066 | No source names the retired deepseek-chat or deepseek-reasoner. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-MODEL | proven (static: reads the source text) |
| R067 | Thinking is turned off in the assistant request. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-THINKING | proven (static: reads the source text) |
| R068 | At most the first 50,000 characters of page text are sent. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-50K | proven (static: reads the source text) |
| R069 | Assistant answers are shown as plain text. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-PLAINTEXT | proven (static: reads the source text) |
| R070 | Cancelling a question ends with askDone, not askError. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | unguarded | unknown (needs a fake streaming server; askPage talks to a fixed host) |
| R071 | The conversation resets when the active tab or page changes. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | seat only (QML) | unknown (seat only; not run in this task) |
| R072 | Nothing goes to DeepSeek or TypeSafe until the user presses a button. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md; README.md | unguarded | unknown (needs network capture of a running browser) |
| R073 | API keys come from the environment (or fish config) and no profile file ever holds one. | .trail/learnings/2026-10-26-browser-ai-panel-themes-and-driving-nodaysidle.md; README.md | R-KEYS-NOT-WRITTEN | proven |
| R074 | The instance socket lives in the runtime folder and its path fits sun_path. | .trail/learnings/2026-11-05-google-sign-in-in-the-qt-nodaysidle.md; .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | launchChecks | proven |
| R075 | The fallback folder for the instance socket is mode 0700. | .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | launchChecks | proven |
| R076 | A second launch hands its URLs to the running instance and exits. | .trail/learnings/2026-11-05-google-sign-in-in-the-qt-nodaysidle.md; .trail/learnings/2026-11-29-to-see-a-qml-change-in-nodaysidle.md; README.md | seat only (two processes and a window) | unknown (seat only; not run in this task) |
| R077 | A Repeater over a JS array hands its delegates copies, so entries are found by a stable field. | .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | seat only (QML) | unknown (seat only; not run in this task) |
| R078 | A QML change shows only in a newly built binary. | .trail/learnings/2026-11-29-to-see-a-qml-change-in-nodaysidle.md; .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | unguarded | unknown (build procedure, not a property of the code) |
| R079 | The F02 chrome rules (url_bar, @secure/@insecure tokens, 4 px tab pills, GTK tooltips) hold. | dev/contracts/F02.md | unguarded | unknown (F02 was written for the deleted GTK build; its widgets and CSS tokens do not exist in the Qt app) |
| R080 | The first press of "Clear cookies and site data" only explains, and a second press within 5 s clears. | dev/CONTRACT.md | seat only (QML site info) | unknown (seat only; not run in this task) |
| R081 | A site clear unregisters service workers, discards the tabs, clears storage, deletes cookies, then reloads, in that order. | dev/CONTRACT.md | seat only (needs pages and a profile) | unknown (seat only; not run in this task) |
| R082 | The clearing page sends no request and runs none of the site's scripts. | dev/CONTRACT.md | seat only (needs pages and a profile) | unknown (seat only; not run in this task) |
| R083 | A site clear deletes host-only, Domain, Secure, HttpOnly and __Host- cookies on any path. | dev/CONTRACT.md | seat only (needs the engine's cookie store) | unknown (seat only; not run in this task) |
| R084 | A site clear revokes "Continue over HTTP" for the site's hosts. | dev/CONTRACT.md | seat only (QML and the engine) | unknown (seat only; not run in this task) |
| R085 | A site clear unregisters the service workers of every origin of the site, loaded or not. | dev/CONTRACT.md; dev/contracts/F11.md | tst_workerclear | proven |
| R086 | A site clear does not touch the HTTP cache, zoom, the blocker pause, history or bookmarks. | dev/CONTRACT.md | seat only (needs a running profile) | unknown (seat only; not run in this task) |
| R087 | settings.json is written with mode 0600. | dev/contracts/F04.md; dev/contracts/F08.md | prefsChecks | proven |
| R088 | A settings file that cannot be read is never saved over. | dev/contracts/F04.md | prefsChecks, unreadableFileCheck | proven |
| R089 | A settings file that is not a JSON object is set aside and the defaults are used. | dev/contracts/F04.md | prefsChecks; R-SETTINGS-DAMAGED | proven |
| R090 | A valid settings file is read, never set aside as damaged (inferred: F04 sets aside only "a damaged file"). | dev/contracts/F04.md; src/prefs.cpp, src/prefs.h | unguarded (probe: plans/delusional/proof/07/broken/repro.cpp settings-4mib) | broken (a valid file of 4,194,305 bytes: `{"httpsOnly":false,"x":"aaa…"}` is set aside and httpsOnly reads true) |
| R091 | Every stored flag of the wrong type reads as its default. | dev/contracts/F04.md; src/prefs.cpp, src/prefs.h | R-SETTINGS-TYPES | proven |
| R092 | Zoom keys are lower-cased hosts of http(s) pages only. | dev/contracts/F04.md | prefsChecks | proven |
| R093 | Zoom is clamped to 25–500 % and rounded to whole percent. | dev/contracts/F04.md | prefsChecks; R-SETTINGS-TYPES | proven |
| R094 | Zoom 100 % removes the host's entry. | dev/contracts/F04.md | prefsChecks | proven |
| R095 | At most 500 zoom hosts are kept, the least recently changed dropped first, also when loading a file of more. | dev/contracts/F04.md | prefsChecks; R-ZOOM-500 | proven |
| R096 | Changing zoom changes every open tab on that host. | dev/contracts/F04.md | seat only (QML tabs) | unknown (seat only; not run in this task) |
| R097 | Ctrl+K opens the switcher with the active tab highlighted. | dev/contracts/F05.md | tst_tabswitcher test_opens_on_the_active_tab | proven |
| R098 | Ctrl+K again or Escape closes the switcher and gives the keyboard back to the page. | dev/contracts/F05.md | seat only (window shortcuts) | unknown (seat only; not run in this task) |
| R099 | Every typed word must appear in the title or address, case ignored. | dev/contracts/F05.md | tst_tabswitcher test_every_word_must_match, test_matching_ignores_case_and_ranks_title_starts_first | proven |
| R100 | Tabs whose title starts with the first word come first. | dev/contracts/F05.md | tst_tabswitcher test_matching_ignores_case_and_ranks_title_starts_first | proven |
| R101 | Up, Down, Tab and Shift+Tab move the highlight and wrap. | dev/contracts/F05.md | tst_tabswitcher test_arrows_wrap, test_tab_and_shift_tab_wrap | proven |
| R102 | Page Up and Page Down jump. | dev/contracts/F05.md | tst_tabswitcher test_page_up_and_page_down | proven |
| R103 | Enter or a click goes to the tab and closes the switcher. | dev/contracts/F05.md | seat only (window and tab model) | unknown (seat only; not run in this task) |
| R104 | Shift+Delete closes the highlighted tab and the switcher stays open. | dev/contracts/F05.md | tst_tabswitcher test_shift_delete_closes_the_highlighted_tab_and_stays_open | proven |
| R105 | Plain Delete edits the query. | dev/contracts/F05.md | tst_tabswitcher test_plain_delete_edits_the_query | proven |
| R106 | The row close button closes that tab. | dev/contracts/F05.md | tst_tabswitcher test_row_close_button_click | proven |
| R107 | The switcher shows titles and addresses as plain text. | dev/contracts/F05.md | R-SWITCHER-PLAINTEXT | proven (static: reads the source text) |
| R108 | The switcher is at most the window width minus 24 px. | dev/contracts/F05.md | tst_tabswitcher test_narrow_parent_width_clamp | proven |
| R109 | An http page load is upgraded to https, keeping path, query and fragment and dropping :80. | dev/contracts/F06.md | httpsOnlyChecks | proven |
| R110 | A form POST is not rewritten to https. | dev/contracts/F06.md | seat only (the request method is known only in the running interceptor) | unknown (seat only; not run in this task) |
| R111 | IP addresses, single-label names, localhost, .local, .lan, .home.arpa and the other listed names are never upgraded. | dev/contracts/F06.md | httpsOnlyChecks | proven |
| R112 | An address with a port other than 80 is never upgraded. | dev/contracts/F06.md | httpsOnlyChecks | proven |
| R113 | A redirect from https straight back to http is stopped instead of looping. | dev/contracts/F06.md | httpsOnlyChecks | proven |
| R114 | "Continue over HTTP" allows http for that host until quit. | dev/contracts/F06.md | seat only (QML bar) | unknown (seat only; not run in this task) |
| R115 | A page that never loaded does not show the secure badge. | dev/contracts/F06.md | seat only (QML badge) | unknown (seat only; not run in this task) |
| R116 | The settings panel shares its place with the other panels, and opening one closes the rest. | dev/contracts/F08.md | seat only (QML) | unknown (seat only; not run in this task) |
| R117 | A custom search template is https, has a host, no user info and %s exactly once after the host. | dev/contracts/F08.md | searchChecks | proven |
| R118 | A custom search template is at most 2,048 characters. | dev/contracts/F08.md | searchChecks (overlong); R-TEMPLATE-2KIB (exact boundary) | proven |
| R119 | A stored engine id or template that is not valid reads as DuckDuckGo. | dev/contracts/F08.md | searchChecks; R-SETTINGS-TYPES | proven |
| R120 | The query is percent-encoded as UTF-8 into %s. | dev/contracts/F08.md | searchChecks | proven |
| R121 | WebRTC public-only and autoplay blocking apply to tab views and the popup view. | dev/contracts/F08.md | seat only (QML settings on views) | unknown (seat only; not run in this task) |
| R122 | The browser never downloads a filter list itself. | dev/contracts/F08.md; dev/contracts/F13.md | listUpdaterChecks | proven |
| R123 | A settings save keeps keys this build does not know. | dev/contracts/F08.md | R-SETTINGS-TYPES | proven |
| R124 | Switches and engine buttons are operable by AT-SPI actions, Space and Enter. | dev/contracts/F08.md | seat only (accessibility bus) | unknown (seat only; not run in this task) |
| R125 | Hint labels are home-row letters of one length, so none is a prefix of another. | dev/contracts/F09.md | seat only (hints.js in a page) | unknown (seat only; not run in this task) |
| R126 | A covered, clipped or off-screen element gets no hint label. | dev/contracts/F09.md | seat only (hints.js in a page) | unknown (seat only; not run in this task) |
| R127 | Hint letters, Enter and Escape never reach the page while hints are shown. | dev/contracts/F09.md | seat only (QML key handling) | unknown (seat only; not run in this task) |
| R128 | A covered, out-of-view or gone control is not clicked at commit. | dev/contracts/F09.md | seat only (needs a WebEngineView) | unknown (seat only; not run in this task) |
| R129 | Alt+Shift+F opens only http(s) links, never javascript:. | dev/contracts/F09.md | seat only (a page) | unknown (seat only; not run in this task) |
| R130 | Page CSS, scripts and a strict CSP neither hide nor read the hint overlay. | dev/contracts/F09.md | seat only (a page) | unknown (seat only; not run in this task) |
| R131 | Switching tab, closing it, a new load, fullscreen or a crash cancels hints. | dev/contracts/F09.md | seat only (QML) | unknown (seat only; not run in this task) |
| R132 | At most 2,000 hints are shown. | dev/contracts/F09.md | seat only (a page with more links) | unknown (seat only; not run in this task) |
| R133 | A private window takes no part in the single-instance handoff. | dev/contracts/F10.md | seat only (two processes) | unknown (seat only; not run in this task) |
| R134 | A private window's profile is off the record and sends none of the normal cookies. | dev/contracts/F10.md | seat only (engine profile) | unknown (seat only; not run in this task) |
| R135 | A private visit is not recorded, not even in memory. | dev/contracts/F10.md | privateSessionChecks | proven |
| R136 | A private window adds no bookmark. | dev/contracts/F10.md | privateSessionChecks | proven |
| R137 | A private window's filter-list reload creates no folder. | dev/contracts/F10.md | privateSessionChecks | proven |
| R138 | A private window moves no damaged file aside. | dev/contracts/F10.md | R-SETTINGS-DAMAGED | proven |
| R139 | A private window is marked "Private" in the toolbar and the title. | dev/contracts/F10.md | seat only (QML) | unknown (seat only; not run in this task) |
| R140 | Each "Clear all" can be undone, most recent first. | dev/contracts/F11.md | historyUndoChecks | proven |
| R141 | Nothing cleared is written to disk by the undo store. | dev/contracts/F11.md | historyUndoChecks | proven |
| R142 | Suggestions and history search return the v0.6.0 rows in the v0.6.0 order. | dev/contracts/F12.md | historySearchEquivalenceChecks | proven |
| R143 | A keystroke over 5,000 history entries costs under 1 ms on the GUI thread. | dev/contracts/F12.md | unguarded | unknown (timing is measured by hand, not asserted) |
| R144 | History is written off the GUI thread, in order, never older than an earlier write. | dev/contracts/F12.md | historyWriteChecks | proven |
| R145 | Quitting waits for a history write in flight and then writes the final state. | dev/contracts/F12.md | historyWriteChecks | proven |
| R146 | History holds at most 5,000 entries (from the code constant maxHistoryEntries and the check "history is capped at 5000"; not stated in the listed sources). | src/backend.cpp | historyChecks (recordVisit path only); probe: plans/delusional/proof/07/broken/repro.cpp history-load-cap | broken (a history.json of 5,001 entries loads 5,001) |
| R147 | A history file that is not a JSON array is set aside and history starts empty (from a code comment). | src/backend.cpp | corruptFileCheck; R-HISTORY-DAMAGED | proven |
| R148 | A blank history file is no history and is not set aside (from a code comment). | src/backend.cpp | R-HISTORY-DAMAGED | proven |
| R149 | A history array loads entry for entry, whatever the entries hold (from a code comment). | src/backend.cpp | R-HISTORY-DAMAGED, R-HISTORY-ENTRIES | proven |
| R150 | History search and suggestions keep their row limit for any needle. | src/backend.cpp | R-HISTORY-ENTRIES | proven |
| R151 | The indexed network matcher gives the same answer as a scan of every rule, for any list. | dev/contracts/F13.md; src/adfilter.h | F13 C02; R-ABP-INDEX | proven |
| R152 | A rule with an unimplemented option is skipped and counted, never applied wider. | dev/contracts/F13.md | F13 C03 | proven |
| R153 | A $document exception switches the blocker off for that page. | dev/contracts/F13.md | adblockChecks | proven |
| R154 | Network matching never backtracks: 40 wildcards against an 8,000-byte URL do not match. | src/adfilter.h | R-ABP-NO-BACKTRACK | proven |
| R155 | Every element-hiding line is one closed `selector{display:none!important}` with no brace, comment, at-rule, url() or expression(). | dev/contracts/F13.md | F13 C04; R-COSMETIC-ONLY-HIDES | proven |
| R156 | Procedural filters (#?#, :has-text() and the like) are skipped and counted. | dev/contracts/F13.md | F13 C04 | proven |
| R157 | Element hiding applies before the first paint, in every frame. | dev/contracts/F13.md | seat only (a page) | unknown (seat only; not run in this task) |
| R158 | The pause switches off tracking stripping and Sec-GPC for that site. | dev/contracts/F13.md; dev/contracts/F08.md | httpsOnlyChecks (paused host) | proven |
| R159 | Nothing is fetched until the user ticks a list or presses update. | dev/contracts/F13.md | listUpdaterChecks | proven |
| R160 | List fetches are https only, size-capped and send no cookie. | dev/contracts/F13.md | listUpdaterChecks | proven |
| R161 | A failed or oversized list fetch keeps the old file. | dev/contracts/F13.md | listUpdaterChecks | proven |
| R162 | Matching costs under 20 µs per request with EasyList and EasyPrivacy. | dev/contracts/F13.md | unguarded | unknown (adblockBench runs only with NDS_BENCH_ADBLOCK and downloaded lists) |
| R163 | The bundled tracker list still loads first. | dev/contracts/F13.md | adblockChecks | proven |
| R164 | A notification's title is the page title as plain text. | dev/contracts/F14.md | notifierChecks, notifierTextChecks | proven |
| R165 | A notification's body is escaped when the service renders markup. | dev/contracts/F14.md | notifierChecks | proven |
| R166 | A notification names the page's host, taken by the browser from the origin. | dev/contracts/F14.md | notifierChecks, notifierTextChecks | proven |
| R167 | A notification icon is bounded to 128 px. | dev/contracts/F14.md | notifierTextChecks | proven |
| R168 | With no notification service, a notification becomes a toast and nothing blocks. | dev/contracts/F14.md | notifierChecks | proven |
| R169 | Notification tests talk only to a bus they started. | dev/contracts/F14.md | notifierChecks | proven |
| R170 | Activating a notification raises the window and shows a tab of that origin. | dev/contracts/F14.md | seat only (window and desktop service) | unknown (seat only; not run in this task) |
| R171 | Ctrl+N, Move to New Window, --new-window and a URL-less launch each open a new window in the same process. | dev/contracts/F15.md | seat only (windows) | unknown (seat only; not run in this task) |
| R172 | Each window has its own tabs, panels and closed-tab stack; profile things are shared live. | dev/contracts/F15.md | seat only (windows) | unknown (seat only; not run in this task) |
| R173 | A v0.6.0 session file restores as one window. | dev/contracts/F15.md | sessionChecks (F15 C08) | proven |
| R174 | A damaged window entry is skipped. | dev/contracts/F15.md | sessionChecks (F15 C08); R-SESSION-SHAPE | proven |
| R175 | Zero windows or corrupt JSON restore the start page. | dev/contracts/F15.md | sessionChecks (F15 C08); R-SESSION-SHAPE | proven |
| R176 | A v2 session keeps a downgrade copy for v0.6.0. | dev/contracts/F15.md | sessionChecks | proven |
| R177 | Any session file decodes to at least one window with trimmed, non-empty URLs and indexes in range. | src/session.h, src/session.cpp | R-SESSION-SHAPE | proven |
| R178 | A decoded session encodes and decodes to itself. | src/session.h, src/session.cpp | R-SESSION-ROUNDTRIP | proven |
| R179 | A restored window selects the tab that was selected when it was saved (C07; C08 says only "the damaged one skipped"). | dev/contracts/F15.md | unguarded (probe: plans/delusional/proof/07/broken/repro.cpp session-tab-drift) | broken (`{"version":2,"windows":[{"urls":[0,"https://a.example/","https://b.example/"],"index":1}]}` selects b.example) |
| R180 | The window that was active is active again (C07; C08 says only "the damaged one skipped"). | dev/contracts/F15.md | unguarded (probe: plans/delusional/proof/07/broken/repro.cpp session-window-drift) | broken (`{"version":2,"windows":[0,{"urls":["https://a.example/"]},{"urls":["https://b.example/"]}],"active":1}` makes b.example's window active) |
| R181 | Closing the last window quits, and reopen-closed-tab reopens in the window that closed it. | dev/contracts/F15.md | seat only (windows) | unknown (seat only; not run in this task) |
| R182 | DevTools open no listening port: no remote-debugging switch in any source. | dev/contracts/F16.md | R-DEVTOOLS-PORT | proven (static: reads the source text) |
| R183 | F12 and Ctrl+Shift+I toggle DevTools, and the main and DevTools windows never both take the key. | dev/contracts/F16.md | seat only (windows) | unknown (seat only; not run in this task) |
| R184 | The inspected tab is not discarded or frozen while its DevTools are open. | dev/contracts/F16.md | seat only (windows) | unknown (seat only; not run in this task) |
| R185 | The DevTools view is not part of the session, history, password fill, pause or hints. | dev/contracts/F16.md | seat only (windows) | unknown (seat only; not run in this task) |
| R186 | Extensions (F17) run in normal windows and are off in private ones. | dev/contracts/F17.md | unguarded | unknown (withdrawn: F17 was dropped for v0.7.0) |
| R187 | Colours follow the live Omarchy theme with readable contrast in every installed theme. | README.md | themeChecks (125 themes, 5,125 pairs) | proven |
| R188 | Corner radius follows Hyprland. | README.md | seat only (a running Hyprland) | unknown (seat only; not run in this task) |
| R189 | Tracking parameters are stripped from page loads. | README.md; dev/contracts/F08.md | httpsOnlyChecks | proven |
| R190 | Sec-GPC: 1 is sent unless the site is paused. | README.md; dev/contracts/F08.md | httpsOnlyChecks | proven |
| R191 | Bookmarks and history are kept on disk. | README.md | historyChecks, historyWriteChecks | proven |
| R192 | CSV import reads RFC 4180 quotes, doubled quotes, commas and line breaks inside quotes. | src/importer.cpp | importerChecks; R-CSV-ROUNDTRIP | proven |
| R193 | Any text parses into rows with no blank row and no invented characters. | src/importer.cpp | R-CSV-GARBAGE | proven |
| R194 | An unterminated quote is one field to the end of the text. | src/importer.cpp | R-CSV-UNTERMINATED | proven |
| R195 | A CSV import accepts only a regular file (from a code comment). | src/importer.cpp | R-CSV-GATE | proven |
| R196 | A CSV import refuses a file over 20 MiB. | src/importer.cpp | R-CSV-GATE | proven |
| R197 | A CSV import needs url and password columns and at least one row. | src/importer.cpp | R-CSV-GATE | proven |
| R198 | Hostile CSV rows import without a crash and save only http(s) origins. | src/importer.cpp | R-CSV-HOSTILE | proven |
| R199 | src/ holds no Q_ASSERT or assert, so no rule rests on an assertion. | src/ | grep over src/ (no hits) | proven (searched; none exist) |
| R200 | The Rust/GTK fullscreen notice, Anthropic AI panel and Paper/GTK theme rules hold. | .trail/learnings/2026-10-26-browser-ai-panel-themes-and-driving-nodaysidle.md | unguarded | unknown (that code was deleted (the Rust learning in .trail/learnings says so)) |
| R201 | Rust-era history writes and URL display rules hold. | .trail/learnings/2026-10-26-driving-the-browser-for-manual-checks-nodaysidle.md | unguarded | unknown (Rust code deleted; the Qt history rules are rows above) |
| R202 | WebKit quirks are off and per-host User-Agent overrides apply. | .trail/learnings/2026-11-04-quirks-off-makes-the-chrome-user-nodaysidle.md; .trail/learnings/2026-11-04-webkit-site-quirks-override-the-custom-nodaysidle.md | unguarded | unknown (WebKitGTK code deleted) |
| R203 | Third-party cookie tests read cookies.sqlite. | .trail/learnings/2026-11-04-local-http-tests-cannot-prove-third-nodaysidle.md | unguarded | unknown (WebKitGTK profile code deleted) |
| R204 | Tab pills get a hover class from enter/leave handlers. | .trail/learnings/2026-11-04-tab-pill-hover-needs-enter-and-nodaysidle.md | unguarded | unknown (GTK code deleted) |
| R205 | Error pages are restyled in place on a theme change. | .trail/learnings/2026-11-05-open-error-pages-follow-a-theme-nodaysidle.md | unguarded | unknown (GTK code deleted) |
| R206 | Pages are capped at 60 fps, and the package builds from the working tree. | .trail/learnings/2026-11-05-pages-run-at-60-fps-on-nodaysidle.md | unguarded | unknown (a decision, not a property of the code) |
| R207 | No Rust remains, and the Rust-era learnings say nothing about the Qt app. | .trail/learnings/2026-11-08-the-browser-has-no-rust-any-nodaysidle.md | unguarded | unknown (statement about the history of the code) |
| R208 | Google sign-in works with a Chrome UA without the QtWebEngine token and a named disk profile. | .trail/learnings/2026-11-05-google-sign-in-in-the-qt-nodaysidle.md | seat only (needs Google) | unknown (seat only; not run in this task) |
| R209 | Page keys in UI checks are sent after Ctrl+F then Escape. | .trail/learnings/2026-11-08-to-send-keys-to-a-page-nodaysidle.md | unguarded | unknown (test procedure) |
| R210 | After an Omarchy update the health check runs, and the vault key files are never read. | .trail/learnings/2026-10-19-post-omarchy-update-health-check-of-nodaysidle.md | unguarded | unknown (machine procedure) |
| R211 | Work starts from a fetch and compare with origin/master. | .trail/learnings/2026-10-26-local-checkout-drifted-9-commits-behind-nodaysidle.md; .trail/learnings/2026-10-27-v0-2-2-release-blocked-master-nodaysidle.md | unguarded | unknown (process rule) |
| R212 | PRs go from a clone with origin on GitHub, and merges use --match-head-commit. | .trail/learnings/2026-10-26-opening-the-review-fixes-pr-from-nodaysidle.md; .trail/learnings/2026-10-27-merging-pr-11-into-master-with-nodaysidle.md | unguarded | unknown (process rule) |
| R213 | A release ships from master only after the owner decides what is listed as shipped. | .trail/learnings/2026-10-27-releasing-v0-2-2-from-master-nodaysidle.md; .trail/learnings/2026-10-27-v0-2-2-release-blocked-master-nodaysidle.md | unguarded | unknown (process rule) |
| R214 | The apps site and the profile README are updated by hand with every release. | .trail/learnings/2026-12-03-the-profile-page-and-the-apps-nodaysidle.md | unguarded | unknown (other repositories) |
| R215 | A test host can be pointed at a local server for network checks. | .trail/learnings/2026-12-02-a-test-host-can-be-pointed-nodaysidle.md | unguarded | unknown (test procedure) |
