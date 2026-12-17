# Plan 07: every hidden rule, proven or broken

**116 rules: 62 proven, 4 broken, 50 unknown.**

Where each rule is guarded: 35 by checks that already existed, 22 by new checks only, 7 by both, 26 seat only, 11 unguarded (3 of those are the broken rules, kept out of the suite), 15 with nothing to guard (pre-Qt code or a process rule).

- Sources: the Decided and Watch out parts of `.trail/learnings/*.md`, `AGENTS.md`, `dev/CONTRACT.md`, `dev/contracts/F04.md` to `F17.md`, the "How it works" part of `README.md`, and every `Q_ASSERT`/`assert` in `src/` (there are none). The pre-Qt learnings describe deleted Rust/GTK code; each has one row marked unknown.
- New checks: `tests/rules.inc`, entry `ruleChecks(dataDir)`, called right after `sessionChecks()` in `tests/checks.cpp` (the only two lines changed there). Every name starts with `rules R-…`. The fuzzers use fixed seeds and bounded loops; the whole group adds well under a second to the suite (about 0.2 to 0.4 s measured, plus the 20 MiB CSV write).
- The group takes a snapshot of the suite's data folder before and after and checks that nothing changed. Fuzzed files go to their own temporary folders.
- No product code changed.

## Broken rules

Each one has a probe in `plans/delusional/proof/07/broken/repro.cpp`. From the repository root:

```sh
d=$(mktemp -d) && qmake6 -o "$d/Makefile" tests/checks.pro -after "SOURCES -= checks.cpp" "SOURCES += $PWD/plans/delusional/proof/07/broken/repro.cpp" && make -C "$d" -j8 && QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$d/nds-checks" all
```

Replace `all` with `history-load-cap`, `session-tab-drift`, `session-window-drift` or `settings-4mib` to run one probe. On this branch all four print FAIL and the command exits non-zero.

| id | smallest failing input | what happens | cause |
|---|---|---|---|
| R060 | a `history.json` array of 5,001 valid entries | 5,001 entries load; the cap is 5,000 | `Backend::loadHistory` appends every entry. `maxHistoryEntries` is applied only in `recordVisit`, `addImportedHistory` and `undoClearHistory` (`src/backend.cpp`) |
| R074 | `{"version":2,"windows":[{"urls":[0,"https://a.example/","https://b.example/"],"index":1}]}` | the restored window selects b.example; a.example was selected when it was saved | `cleanUrls` drops the damaged entry first, then `index` is applied to the shorter list (`src/session.cpp`) |
| R087 | `{"version":2,"windows":[0,{"urls":["https://a.example/"]},{"urls":["https://b.example/"]}],"active":1}` | b.example's window is made active; a.example's window was active | damaged windows are skipped first, then `active` is applied to the shorter list (`src/session.cpp`) |
| R088 | a valid settings file of 4,194,305 bytes: `{"httpsOnly":false,"x":"aaa…"}` | the file is renamed `.corrupt-<time>` and httpsOnly reads true | `Preferences::load` reads only 4 MiB (`file.read(4 * 1024 * 1024)` in `src/prefs.cpp`), so the cut JSON fails to parse and is treated as damage |

The browser's own saves never write a session with a damaged entry (`src/windows.cpp` writes only non-empty string URLs), so the two session drifts need a hand-edited or partly damaged file, which is the case F15 C08 is about. The history file goes over 5,000 only if something other than the browser writes it, or after an older build that had no cap.

## The new checks bite

Each mutation below was applied to a scratch copy of `src/`, and the suite was run against it. Every mutation failed at least one new check:

| mutation | caught by new checks | caught by existing checks |
|---|---|---|
| `src/session.cpp`: URLs are no longer trimmed | R-SESSION-SHAPE (seed 26) | no |
| `src/prefs.cpp`: a flag of the wrong type is converted to bool instead of defaulted | R-SETTINGS-TYPES (seed 1, blockAutoplay) | no |
| `src/importer.cpp`: a doubled quote stays doubled | R-CSV-ROUNDTRIP | yes |
| `src/backend.cpp`: a damaged history file is not set aside | R-HISTORY-DAMAGED | yes |
| `src/adfilter.cpp`: a selector may contain `{` and `}` | R-COSMETIC-ONLY-HIDES | yes |

## Verification

`bash scripts/validate.sh`, with BUILD_DIR, CHECKS_DIR and QMLTESTS_DIR outside the tree: exit 0. `checks: 6409 passed, 0 failed (125 themes, 5125 contrast pairs)`, QML tests `52 passed, 0 failed`.

## Rules

Status: **proven** means a check in the suite runs it and passes. "(static)" means the check reads the source text rather than running the code. **broken** means a probe fails, with the smallest input found. **unknown** means nothing here could run it, and the cell says why. "seat only" rules need a window or a running engine, and nothing in this task ran them.

| id | rule | source | check | status |
|---|---|---|---|---|
| R001 | The build links no Qt module or library beyond the ones the owner approved (QT +=, LIBS, PKGBUILD depends). | AGENTS.md | unguarded | unknown (process rule: approval is a person's act, not something the code holds) |
| R002 | `bash scripts/validate.sh` exits 0. | AGENTS.md | scripts/validate.sh | proven (exit 0 on this branch, see the end of this file) |
| R003 | UI checks run only on the private headless seat, and every wtype/grim sets that seat's absolute WAYLAND_DISPLAY. | AGENTS.md; .trail/learnings/2026-11-05-drive-the-browser-in-a-nested-nodaysidle.md; .trail/learnings/2026-11-08-to-send-keys-to-a-page-nodaysidle.md; .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | unguarded | unknown (process rule for the person or agent testing) |
| R004 | Every test browser is started through scripts/ui-browser.sh, sealed from the owner's D-Bus, keyring and display. | AGENTS.md; .trail/learnings/2026-12-08-clearing-a-site-leaves-session-storage-nodaysidle.md; .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | unguarded | unknown (process rule) |
| R005 | No source passes a renderer-sandbox-off switch (--no-sandbox, --disable-*-sandbox, QTWEBENGINE_DISABLE_SANDBOX, --single-process); disabling is left to the user's environment. | AGENTS.md; .trail/learnings/2026-11-08-the-chromium-renderer-sandbox-stays-on-nodaysidle.md | R-SANDBOX | proven |
| R006 | The browser sends no request on its own: no telemetry, beacons or remote logging. | AGENTS.md; README.md | seat only (needs a packet capture of a running browser) | unknown (listUpdaterChecks proves only that lists are never fetched until ticked) |
| R007 | After Deny, a permission is reset so the site can ask again; Allow is kept in memory only. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md | seat only (QML permission bar) | unknown (not run here) |
| R008 | Geolocation is refused without a prompt. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md; .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (QML onPermissionRequested) | unknown (not run here) |
| R009 | The ad blocker never blocks a page's own navigation and skips requests when the page itself is on the blocked host. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md | adblockChecks (first-party) | proven |
| R010 | The interceptor's rules are one immutable set, swapped whole after an off-thread parse; the IO thread only copies a pointer. | .trail/learnings/2026-11-05-permission-deny-must-be-reset-right-nodaysidle.md; .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | ruleSwapChecks | proven |
| R011 | AdBlocker::waitForLists delivers the watcher's finished signal, so a caller sees the new rules. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | adblockChecks, listUpdaterChecks (they wait and then match) | proven |
| R012 | A trailing dot on a host ("ads.example.com.") does not escape a host rule. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | adblockChecks | proven |
| R013 | Saved logins are AES-256-GCM sealed; a changed byte does not open. | .trail/learnings/2026-11-05-saved-logins-live-in-a-keyring-nodaysidle.md; README.md | vaultChecks | proven |
| R014 | The login agent's console channel is honoured only with the per-run nonce. | .trail/learnings/2026-11-05-saved-logins-live-in-a-keyring-nodaysidle.md; .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md | vaultChecks; tst_workerclear test_consoleChannelNeedsTheNonce | proven |
| R015 | Every login.js message carries the sending document's location.origin. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | R-LOGIN-ORIGIN | proven (static: the send() helper adds it) |
| R016 | A fill or save request whose origin is not the site the tab shows is dropped. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (QML loginMessage) | unknown (not run here) |
| R017 | The fill script fills only if location.origin still equals the origin it was made for. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | R-FILL-RECHECK | proven (static) |
| R018 | A password is filled only into the field the person clicked or typed in, and only if it can be seen. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (login.js seen() in a page) | unknown (not run here) |
| R019 | Save detection needs a real key press or click in the last 5 s. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (login.js markGesture in a page) | unknown (not run here) |
| R020 | Escape denies a pending permission prompt only when nothing else uses Escape. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | seat only (QML Shortcut) | unknown (not run here) |
| R021 | Password fill is allowed only on https, http://127.0.0.1 and http://localhost. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | vaultChecks (passwordFillAllowed) | proven |
| R022 | Text on a tinted state uses the on-tint inks and clears the contrast floor in every installed theme. | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md | themeChecks | proven |
| R023 | The tint constants in src/theme.cpp equal the contrast check's copy, and every Qt.alpha(theme.accent\|red) in the QML lies in that range (red exactly 0.14). | .trail/learnings/2026-12-02-a-tab-s-address-already-shows-nodaysidle.md; src/theme.cpp | R-TINT-COPY, R-TINT-QML | proven |
| R024 | The first-party exemption compares the page with the matched blocklist entry, not with the request host. | .trail/learnings/2026-12-02-a-test-host-can-be-pointed-nodaysidle.md | adblockChecks (first-party) | proven |
| R025 | A new-window request is answered with openIn synchronously, in the same handler. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | seat only (QML openRequestInTab) | unknown (not run here) |
| R026 | A site is the registrable domain, with the public suffix list's implicit * rule for unlisted endings. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; dev/CONTRACT.md | siteDataChecks, idnSiteChecks | proven |
| R027 | Partitioned (CHIPS) cookie rows are not counted for a site. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | siteDataChecks, cookieFileChecks (top_frame_site_key) | proven |
| R028 | A private session writes nothing under the data folder; the check also proves a normal one does write. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; dev/contracts/F10.md; README.md | privateSessionChecks; R-SETTINGS-DAMAGED (private part) | proven |
| R029 | clickAt answers clicked / refused / noinput, and only noinput may fall back to a script click. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md | seat only (needs a WebEngineView) | unknown (not run here) |
| R030 | Fullscreen is enabled and belongs to the tab that asked; leaving that tab ends it. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | seat only (QML) | unknown (not run here) |
| R031 | QML reads a download's `state`, never the nonexistent `downloadState`. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | R-DOWNLOAD-STATE | proven (static) |
| R032 | The hidden site-clearing page declares `<link rel=icon href='data:,'>`, so it fetches no favicon with the site's cookies. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | R-CLEAR-FAVICON | proven (static) |
| R033 | The back/forward cache is not used. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md | seat only (navigation in a running engine) | unknown (not run here) |
| R034 | A hint is committed on key release and the overlay is cleared by hints.js after the page saw the trusted click. | .trail/learnings/2026-12-07-link-hints-commit-on-key-release-nodaysidle.md; dev/contracts/F09.md | seat only (QML and a page) | unknown (not run here) |
| R035 | The hint overlay host is a plain element with a closed shadow root, never the custom element nd-hints-root. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md; dev/contracts/F09.md | R-HINT-HOST | proven (static) |
| R036 | The browser writes no key of its own (`__nodaysidle…`) into a page's storage. | .trail/learnings/2026-12-07-a-new-window-request-must-be-nodaysidle.md; .trail/learnings/2026-12-08-clearing-a-site-leaves-session-storage-nodaysidle.md | R-NO-STORAGE-KEY | proven (static) |
| R037 | The per-tab sessionStorage wipe stays withdrawn: no sessionClearScript or clearSessionSite. | .trail/learnings/2026-12-08-clearing-a-site-leaves-session-storage-nodaysidle.md | R-WIPE-WITHDRAWN | proven (static) |
| R038 | --incognito and --private-window are aliases of --private, and an unknown option never undoes a private flag. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | argumentChecks | proven |
| R039 | --help and --version are decided by argument parsing alone and exit before any window or profile exists. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | argumentChecks | proven |
| R040 | The help text never contains MOZ_LOG. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | argumentChecks | proven |
| R041 | Dismissing a failed download deletes its `.download` partial through Backend::removePartialDownload. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md; dev/contracts/F11.md | downloadOpenChecks (partial file) | proven |
| R042 | Dismiss skips the delete while another unfinished row has the same name. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | seat only (QML dismissDownload) | unknown (not run here) |
| R043 | login.js keeps its `// checks: begin/end` markers, and the code between them is what the suite runs. | .trail/learnings/2026-12-08-omarchy-s-private-browser-key-only-nodaysidle.md | vaultChecks | proven |
| R044 | PKGBUILD pkgver equals Launch::version, and main() sets the application version from it. | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | R-VERSION | proven |
| R045 | Release notes for the current version exist at docs/releases/vX.Y.Z.md. | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | R-RELEASE-NOTES | proven |
| R046 | Tags from v0.4.0 on are annotated. | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | unguarded | unknown (git state of the published repo, not code) |
| R047 | Pushing master or a tag needs the owner's yes (pre-push hook). | .trail/learnings/2026-11-25-test-the-browser-s-network-features-nodaysidle.md | unguarded | unknown (process rule) |
| R048 | The page assistant asks deepseek-flash, never the retired deepseek-chat or deepseek-reasoner. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-MODEL | proven (static) |
| R049 | Thinking is turned off in the assistant request. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-THINKING | proven (static) |
| R050 | At most the first 50,000 characters of page text are sent. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | R-ASSIST-50K | proven (static) |
| R051 | Nothing goes to DeepSeek until the user asks. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md; README.md | unguarded | unknown (needs a fake DeepSeek server and a page; not window-less) |
| R052 | Assistant answers are shown as plain text, never rich text. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | seat only (QML text item) | unknown (not run here) |
| R053 | Cancelling a question ends with askDone, not askError. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | unguarded | unknown (needs a fake streaming server; Backend::askPage talks to a fixed host) |
| R054 | The conversation resets when the active tab or page changes. | .trail/learnings/2026-11-25-the-page-assistant-uses-deepseek-flash-nodaysidle.md | seat only (QML) | unknown (not run here) |
| R055 | The instance socket lives in the runtime folder and fits sun_path; the data folder fallback is 0700. | .trail/learnings/2026-11-05-google-sign-in-in-the-qt-nodaysidle.md; .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | launchChecks | proven |
| R056 | A second launch hands its URLs to the running instance and exits. | .trail/learnings/2026-11-05-google-sign-in-in-the-qt-nodaysidle.md; .trail/learnings/2026-11-29-to-see-a-qml-change-in-nodaysidle.md; README.md | seat only (two processes) | unknown (not run here) |
| R057 | API keys come only from the environment and are never written to disk. | .trail/learnings/2026-10-26-browser-ai-panel-themes-and-driving-nodaysidle.md; README.md | unguarded | unknown (no window-less way to prove an absence of writes beyond privateSessionChecks) |
| R058 | settings.json is 0600; a damaged file is set aside with defaults; an unreadable one is used read-only. | dev/contracts/F04.md | prefsChecks | proven |
| R059 | Every stored flag of the wrong type reads as its default, the search address in use is always a valid template, filter list ids are clean, and a save keeps unknown keys. | dev/contracts/F04.md; dev/contracts/F08.md; src/prefs.cpp, src/prefs.h | R-SETTINGS-TYPES (150 fuzzed files) | proven |
| R060 | A settings file that is a valid JSON object is read, never set aside as damaged. | src/prefs.cpp, src/prefs.h; dev/contracts/F04.md | unguarded in the suite; plans/delusional/proof/07/broken/repro.cpp settings-4mib | broken (a valid file of 4 MiB + 1 byte: `{"httpsOnly":false,"x":"aaa…"}`. load() reads only 4 MiB, the cut text fails to parse, the file is renamed `.corrupt-…` and httpsOnly reads true) |
| R061 | A settings file that is not a JSON object is set aside, except in a private window, which moves nothing. | dev/contracts/F04.md; dev/contracts/F10.md; src/prefs.cpp, src/prefs.h | prefsChecks; R-SETTINGS-DAMAGED | proven |
| R062 | Zoom is per lower-cased http(s) host, clamped to 25–500 %, rounded, and at most 500 hosts load, oldest dropped. | dev/contracts/F04.md | prefsChecks; R-ZOOM-500 (load path) | proven |
| R063 | Ctrl+K: every word must match the title or address, case-insensitive; arrows and Tab wrap; Shift+Delete closes and stays open; narrow windows clamp. | dev/contracts/F05.md | tst_tabswitcher | proven |
| R064 | HTTPS-only upgrades http except IPs, single-label names, localhost, .local and the like; a failed try falls back. | dev/contracts/F06.md | httpsOnlyChecks | proven |
| R065 | A page that never loaded does not show the secure badge. | dev/contracts/F06.md | seat only (QML badge) | unknown (not run here) |
| R066 | A custom search address is https with exactly one %s in the path or query, never in the host, user info or a leading fragment. | dev/contracts/F08.md | searchChecks | proven |
| R067 | Tracking parameters are stripped and Sec-GPC: 1 is sent unless the site is paused. | dev/contracts/F08.md; README.md | httpsOnlyChecks (stripTracking, shouldSendGpc, paused host) | proven |
| R068 | WebRTC public-only and autoplay blocking are applied to tab views and to the popup view. | dev/contracts/F08.md | seat only (QML settings on views) | unknown (not run here) |
| R069 | A private window runs a separate off-the-record process and is marked Private. | dev/contracts/F10.md | seat only | unknown (not run here) |
| R070 | Each "Clear all" of history can be undone, most recent first. | dev/contracts/F11.md | historyUndoChecks | proven |
| R071 | Clearing a site unregisters its service workers, and the verdict waits for a fresh snapshot. | dev/contracts/F11.md; dev/CONTRACT.md | tst_workerclear | proven |
| R072 | Suggestions and history search return the v0.6.0 rows in the v0.6.0 order. | dev/contracts/F12.md | historySearchEquivalenceChecks | proven |
| R073 | History is written off the GUI thread, and a stale write never overwrites newer data. | dev/contracts/F12.md | historyWriteChecks | proven |
| R074 | History holds at most 5,000 entries. | src/backend.cpp (maxHistoryEntries); tests/checks.cpp "history is capped at 5000" | historyChecks (recordVisit path only); plans/delusional/proof/07/broken/repro.cpp history-load-cap | broken (a history.json of 5,001 entries loads 5,001: loadHistory() appends every entry; the cap is applied only in recordVisit, addImportedHistory and undoClearHistory) |
| R075 | A history file that is not a JSON array is set aside and history starts empty; a blank file is no history; an array loads entry for entry, whatever it holds. | src/backend.cpp | corruptFileCheck; R-HISTORY-DAMAGED (43 inputs: truncations, byte flips, NUL, invalid UTF-8, BOM, nesting 5,000 deep) | proven |
| R076 | Hostile history entries (wrong types, NUL, lone surrogates, a 1 MiB title) load, and every search and suggestion keeps its limit. | src/backend.cpp | R-HISTORY-ENTRIES | proven |
| R077 | The indexed network matcher gives the same answer as a scan of every rule, for any list text. | dev/contracts/F13.md; src/adfilter.h | F13 C02; R-ABP-INDEX (9,000 fuzzed requests over 150 fuzzed lists) | proven |
| R078 | Unimplemented options are skipped, counted and block nothing. | dev/contracts/F13.md | F13 C03 | proven |
| R079 | Matching never backtracks: 40 wildcards against an 8,000-byte URL return. | src/adfilter.h | R-ABP-NO-BACKTRACK | proven |
| R080 | Element hiding only hides: each line is one closed `selector{display:none!important}` with no brace, comment, at-rule, url() or expression(). | dev/contracts/F13.md | F13 C04; R-COSMETIC-ONLY-HIDES (3,000 fuzzed rules) | proven |
| R081 | Filter lists are fetched only after the user ticks them, over https, size-capped, with no cookie. | dev/contracts/F13.md | listUpdaterChecks | proven |
| R082 | Matching costs under 20 µs per request with EasyList and EasyPrivacy loaded. | dev/contracts/F13.md | adblockBench (only with NDS_BENCH_ADBLOCK and downloaded lists) | unknown (benchmark not part of the suite) |
| R083 | Notification text is escaped, and nothing is sent but the session bus the test started. | dev/contracts/F14.md | notifierTextChecks, notifierChecks | proven |
| R084 | Activating a notification raises the window and shows a tab of that origin. | dev/contracts/F14.md | seat only | unknown (not run here) |
| R085 | A v0.6.0 session restores as one window; a damaged window entry is skipped; 0 windows or corrupt JSON give the start page; v2 keeps a downgrade copy. | dev/contracts/F15.md | sessionChecks (F15 C08) | proven |
| R086 | Any session file decodes to at least one window with trimmed, non-empty URLs and indexes in range, and that state encodes and decodes to itself. | src/session.h, src/session.cpp | R-SESSION-SHAPE, R-SESSION-ROUNDTRIP (600 fuzzed files, nesting 100,000 deep, NUL, invalid UTF-8, 2,000 windows) | proven |
| R087 | A restored window selects the tab that was selected when it was saved. | dev/contracts/F15.md (C07) | unguarded in the suite; plans/delusional/proof/07/broken/repro.cpp session-tab-drift | broken (`{"version":2,"windows":[{"urls":[0,"https://a.example/","https://b.example/"],"index":1}]}` selects b.example: the damaged entry is dropped first, then index 1 is applied to the shorter list) |
| R088 | The window that was active is active again. | dev/contracts/F15.md (C07) | unguarded in the suite; plans/delusional/proof/07/broken/repro.cpp session-window-drift | broken (`{"version":2,"windows":[0,{"urls":["https://a.example/"]},{"urls":["https://b.example/"]}],"active":1}` makes b.example's window active) |
| R089 | Closing a window closes only its tabs; closing the last one quits; the profile's once-only things happen in one window. | dev/contracts/F15.md | seat only | unknown (not run here) |
| R090 | DevTools open no listening port: no remote-debugging switch in any source. | dev/contracts/F16.md | R-DEVTOOLS-PORT | proven (static) |
| R091 | F12 / Ctrl+Shift+I toggle exclusively between the main and DevTools windows, and the inspected tab is not frozen. | dev/contracts/F16.md | seat only | unknown (not run here) |
| R092 | Extensions (F17) run in normal windows, off in private ones. | dev/contracts/F17.md | none | unknown (withdrawn: F17 was dropped for v0.7.0) |
| R093 | Clearing a site runs in order: unregister workers, discard tabs, clear storage in a hidden page, delete cookies, reload. | dev/CONTRACT.md | seat only (needs pages and a profile) | unknown (not run here) |
| R094 | The shared HTTP cache, zoom and the blocker's state are not cleared with a site. | dev/CONTRACT.md | seat only | unknown (not run here) |
| R095 | Colours follow the live Omarchy theme with readable contrast for every installed theme. | README.md | themeChecks (125 themes, 5,125 pairs) | proven |
| R096 | CSV import reads RFC 4180: quotes, doubled quotes, commas and CR/LF/CRLF inside quotes; blank rows are skipped. | src/importer.cpp | importerChecks; R-CSV-ROUNDTRIP (300 written tables) | proven |
| R097 | Any text parses into rows with no blank row and no invented characters; an unterminated quote is one field to the end. | src/importer.cpp | R-CSV-GARBAGE, R-CSV-UNTERMINATED | proven |
| R098 | A CSV import accepts only a regular file of at most 20 MiB with url and password columns and at least one row. | src/importer.cpp | R-CSV-GATE (folder, /dev/zero, missing, 20 MiB + 1, header only, no password column) | proven |
| R099 | Hostile CSV rows (NUL, invalid UTF-8, javascript: and empty URLs, a lone quote) import without a crash and save only http(s) origins. | src/importer.cpp | R-CSV-HOSTILE | proven |
| R100 | src/ holds no Q_ASSERT or assert, so no rule is held by an assertion. | src/ | grep over src/ (no hits) | proven (searched; none exist) |
| R101 | Rust/GTK/WebKit-era rules: fullscreen notice, AI panel on Anthropic, Paper palette and GTK theme swap. | .trail/learnings/2026-10-26-browser-ai-panel-themes-and-driving-nodaysidle.md | none | unknown (that code was deleted in 7b84561; l1108a says these say nothing about the Qt app) |
| R102 | Rust-era rules: history writes off the GTK thread with a generation, URL display strips user info. | .trail/learnings/2026-10-26-driving-the-browser-for-manual-checks-nodaysidle.md | none | unknown (Rust code deleted; the Qt history rules are rows above) |
| R103 | WebKit quirks off and per-host User-Agent checks on the wire. | .trail/learnings/2026-11-04-quirks-off-makes-the-chrome-user-nodaysidle.md; .trail/learnings/2026-11-04-webkit-site-quirks-override-the-custom-nodaysidle.md | none | unknown (WebKitGTK code deleted) |
| R104 | Third-party cookie checks read cookies.sqlite. | .trail/learnings/2026-11-04-local-http-tests-cannot-prove-third-nodaysidle.md | none | unknown (WebKitGTK profile code deleted) |
| R105 | Tab pills get a hover class from enter/leave handlers. | .trail/learnings/2026-11-04-tab-pill-hover-needs-enter-and-nodaysidle.md | none | unknown (GTK code deleted) |
| R106 | Error pages are restyled in place on a theme change. | .trail/learnings/2026-11-05-open-error-pages-follow-a-theme-nodaysidle.md | none | unknown (GTK code deleted) |
| R107 | Accept the 60 fps cap; the package builds from the working tree. | .trail/learnings/2026-11-05-pages-run-at-60-fps-on-nodaysidle.md | none | unknown (a decision, not a property of the code) |
| R108 | Google sign-in: Chrome UA without the QtWebEngine token, window.chrome.app, a named disk profile. | .trail/learnings/2026-11-05-google-sign-in-in-the-qt-nodaysidle.md | seat only (needs Google) | unknown (not run here) |
| R109 | Page keys in UI checks are sent after Ctrl+F then Escape. | .trail/learnings/2026-11-08-to-send-keys-to-a-page-nodaysidle.md | none | unknown (test procedure) |
| R110 | After an Omarchy update, run the health check; never read the vault key files. | .trail/learnings/2026-10-19-post-omarchy-update-health-check-of-nodaysidle.md | none | unknown (machine procedure) |
| R111 | Fetch and compare with origin/master before starting; the vault records the public state. | .trail/learnings/2026-10-26-local-checkout-drifted-9-commits-behind-nodaysidle.md; .trail/learnings/2026-10-27-v0-2-2-release-blocked-master-nodaysidle.md | none | unknown (process rule) |
| R112 | PRs go from a clone with origin on GitHub; merges use --match-head-commit. | .trail/learnings/2026-10-26-opening-the-review-fixes-pr-from-nodaysidle.md; .trail/learnings/2026-10-27-merging-pr-11-into-master-with-nodaysidle.md | none | unknown (process rule) |
| R113 | Release from master only after the owner decides what is listed as shipped; the AppImage comes from a workflow run. | .trail/learnings/2026-10-27-releasing-v0-2-2-from-master-nodaysidle.md; .trail/learnings/2026-10-27-v0-2-2-release-blocked-master-nodaysidle.md | none | unknown (process rule, AppImage era) |
| R114 | The apps site and the profile README are updated by hand with every release. | .trail/learnings/2026-12-03-the-profile-page-and-the-apps-nodaysidle.md | none | unknown (other repositories) |
| R115 | A QML change shows only in a newly built binary; test it in its own runtime folder. | .trail/learnings/2026-11-29-to-see-a-qml-change-in-nodaysidle.md; .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | none | unknown (test procedure) |
| R116 | A Repeater over a JS array hands delegates copies: find entries by a stable field. | .trail/learnings/2026-12-07-to-see-a-qml-change-in-nodaysidle.md | seat only (QML) | unknown (not run here) |
