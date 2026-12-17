# 04. go study how the real thing works

Status: done with Candidate B on 2026-12-17 (the user picked "plan 4 B"), branch `delusional/04-launcher`, commits `89d7400`..`c1d2688`. Candidates A and C were not run.
Fit: good. The browser re-implements three things that have a real reference: the ad-block filter language, the Chromium launcher contract Omarchy scripts rely on, and (weaker) keyboard link hints.

The prompt does not name the real thing. Three candidates follow, each with its source and baseline. **The user picks one before any code changes** (the reference file says to ask, not pick quietly).

## Candidate A (recommended): the ad blocker vs. the real filter engines

The real thing: the Adblock Plus filter syntax as EasyList and EasyPrivacy use it, and as two reference engines execute it. **None of these sources was opened in this session, so verify each URL and licence at run start:**
- the Adblock Plus filter docs: https://help.adblockplus.org/hc/en-us/articles/360062733293
- uBlock Origin's static filter syntax wiki: https://github.com/gorhill/uBlock/wiki/Static-filter-syntax
- Brave's adblock-rust engine (MPL-2.0): https://github.com/brave/adblock-rust

The browser's own engine is `src/adfilter.cpp` (network rules, 771 lines) plus `src/adblock.cpp` (host rules, decide order, 914 lines). It **skips** any rule it cannot express (`Skip::Regex, Option, Unreadable, TooLong, Broad, NonAscii`, `src/adfilter.h:87`). It never widens a rule.

### Measured baseline

- Applied vs skipped rules on EasyList + EasyPrivacy: **prior figure, not re-measured today**. At `c63909f`, `artifacts/eval-f13-c63909f/bench-adblock.out` reads `files=2 domains=96359 network=13766 cosmetic=23873 skipped=4156 parse=104ms blocked=7572/20000 median=4.87us p99=20.67us`.
- Agreement with a reference engine on a recorded request corpus: **not measurable here yet**. To make it measurable you need three things, all outside the repo:
  1. EasyList and EasyPrivacy downloaded into a scratch folder at test time. Contract F13 C11 already allows this, and `NDS_BENCH_ADBLOCK=<dir>` in `tests/checks.cpp:3969` reads them.
  2. A reference engine as an out-of-repo oracle. Either the `adblock` Python bindings of adblock-rust in a throwaway venv, or uBO's engine run under node. Neither may become a project dependency (AGENTS.md).
  3. A recorded request corpus. adblock-rust's benchmark corpus (`data/requests.json`, real crawled requests with type and source URL) is the obvious one. Check its license before using it, and keep it out of the repo.
  None of these were downloaded in this session. All three need to be in a scratch folder before the baseline can be taken.
- Command (once the downloads exist): a small driver that feeds each corpus request to both engines and counts verdict mismatches, split into "we allow, reference blocks" (missed ads) and "we block, reference allows" (breakage).

### Delusional target

100x better = 100x fewer disagreements with the reference engine on the corpus, and (as a second metric) skipped rules from about 4,156 down to about 42.

Where it is real and where it is not: missed blocks caused by skipped rules *inside F13's agreed scope* (option combinations the parser rejects today, regex rules, rules skipped as `Unreadable`/`TooLong`) can be closed one class at a time. The 100x drop in skipped rules is not real. Scriptlets (`##+js`), `$redirect=`, `$csp=` and `$removeparam=` stay skipped. Contract F13 C03 requires that ("skipped, counted, no request blocked by them"), and the owner agreed on 2026-12-08 to keep scriptlets, `$redirect`, `$removeparam` and YouTube in-player ads out of the built-in blocker. **Source and project disagree here:** uBO and adblock-rust apply these rules and this browser by contract does not. The oracle will count those as mismatches. The report lists them separately as "out of scope by contract" and does not count them toward the target. Changing that is the owner's call, not this plan's.

### Likely real gain

Estimate: excluding the out-of-scope classes, mismatches could drop 5-20x. Including them, perhaps 2x. Skipped rules: 2-4x fewer, not 100x.

### Steps

1. Measure: per-`Skip` reason counts on today's EasyList + EasyPrivacy (`skippedBy[]` is already kept; print it in `adblockBench`), plus the mismatch count against the oracle, split by direction and by rule class.
2. Split the mismatches into "in F13 scope" (behaviour 1 in `dev/contracts/F13.md`: anchors, wildcards, `^`, the listed type options and negations, party, `domain=`, `important`, `match-case`, `@@`, `$document`) and "out of scope by contract" (C03). Rank the in-scope classes by count. Write each as a rule taken from the ABP or uBO docs (with the cited URL), for example: "`$third-party` compares registrable domains", "`^` matches end of address", "`$important` beats `@@` unless the exception is `$important`".
3. For each class, top first: a row in the `tests/checks.cpp` rule/request table that fails now, the fix, and an `indexed == linearMatch` equivalence check (the existing pattern). Commit each class separately.
4. Regex rules (`/.../`): only with a bounded engine (QRegularExpression with a match limit) and the oracle agreeing. Otherwise keep them skipped.
5. Re-run the same oracle and the same corpus, report the mismatches and the skipped rules, and keep the median/p99 bench below the F13 C11 limits (median < 20 µs, p99 < 200 µs).

### Risks and guardrails

- Any change that would alter a C03 row (an unimplemented option starting to block) is out of this plan. Show it to the owner as a disagreement and ask.
- Over-blocking breaks sites. Any rule class that adds blocks must also pass the "never widened" rule. The "we block, reference allows" count must not rise.
- License: EasyList is GPLv3 / CC BY-SA 3.0, uBO is GPLv3, adblock-rust is MPL-2.0, and this repo is MIT. Learn the semantics from the docs. Do not copy engine code or vendor list text or the corpus into `tests/`. In-repo test rows are hand-written from the cited docs.
- `validate.sh` stays self-contained: the oracle comparison is an opt-in bench (like `NDS_BENCH_ADBLOCK`), never a gate that needs the network.
- No new dependency (`QT +=`, `LIBS`, `depends`).
- Rollback: one commit per rule class.

### Effort

M. Driven by how many mismatch classes the corpus shows. Each class is a parser branch plus test rows.

### Proof to show when done

- Before: mismatches (both directions) and the skip counts by reason.
- After: the same command, same lists file (keep its sha256), same corpus.
- Tests that fail on the old code: the new table rows, run against `7776c91`.
- Reviewer: a different model family (gemini, codex or grok are installed). It re-runs the oracle itself.

## Candidate B: the Omarchy launcher contract (Chromium's command line and singleton handoff)

The real thing is Omarchy 4.6's launch scripts, read on this machine:
- `/usr/share/omarchy/bin/omarchy-launch-browser`: `--private` becomes `--incognito` for non-Firefox browsers.
- `omarchy-cmd-browser-handoff`: writes `START\0<cwd>\0browser\0<args>` to the Chromium `SingletonSocket`, only for `/usr/bin/chromium|google-chrome-stable|brave|brave-origin|microsoft-edge-stable`.
- `omarchy-launch-browser-prewarm`: keeps one of those browsers running windowless.
- `omarchy-launch-webapp`: `--app=URL`, only for Chromium-family desktop names.

Re-verified against current `src/launch.cpp`: `--help`, `--version`, `--incognito`, `--private-window` and `--new-window` are now handled (lines 34-74). That fixes the earlier gap in `docs/research/competition-2026-12.md` §1, which is now stale on this point. Still not matched: `--app=URL`, prewarm and the fast handoff. Omarchy's own comment says a second Chromium process spends ~165 ms before it hands off.

- Baseline (measured at run start, 2026-12-17): **121.0 ms median** second launch, 20 runs, 20/20 handed over (`scripts/measure-handoff.sh`, below). Originally: **not measured here**. To measure it, run on a private seat (`scripts/ui-seat.sh` plus `scripts/ui-browser.sh`) and time a second `nodaysidle-browser URL` while one already runs. Run it 10 times and keep the median.
- Target: 100x faster second launch. The real limit is process exec plus the socket round trip. Tens of ms is plausible, 100x is probably not.
- Catch: Omarchy's handoff and prewarm are allow-listed by binary path, so matching the protocol does nothing unless Omarchy changes. Only our own second-launch path can get faster.

## Candidate C (weaker): link hints vs. Vimium

`src/hints.js` (1,077 lines) against Vimium's hint-labelling and clickable-element rules (MIT, https://github.com/philc/vimium). There is no recorded corpus of pages, so "better" is hard to number without one. Not recommended.

## Result (Candidate B, 2026-12-17)

The real thing, studied: Arch's chromium package ships a small launcher in `/usr/bin` and the browser in `/usr/lib/chromium`; Omarchy's handoff exists because a second Chromium process spends ~165 ms before it hands off. Here the same cost was measured: the old binary's `--version`, which returns before any Qt call, already took **94 ms** (10 runs, 93.5-112.9 ms). That is the dynamic loader mapping 234 libraries with BIND_NOW (`LD_DEBUG=statistics`: 26.0 M cycles, 55,463 relocations). No change inside the Qt binary could beat that floor, so the handoff moved out of it: `nodaysidle-browser` is now a 35 KB launcher with no Qt (NEEDED: libstdc++, libgcc_s, libc) that speaks the window's protocol 2 and otherwise `execv`s `nodaysidle-browser-app` in the same process (PID, app_id `com.nodaysidle.Browser` and the old lock-and-retry path unchanged). Omarchy's Chromium-only SingletonSocket handoff and prewarm stay allow-listed by path, so they were not copied; `--app=` was dropped from scope because `omarchy-launch-webapp` never routes to a non-Chromium browser.

Command (same before and after): `NDS_UI_SEAT=nds-d04 scripts/measure-handoff.sh <owner> <client> <dir> 20` on this machine, on a private sway seat. Proof files: `plans/delusional/proof/04/`.

| Run | Before (7776c91) | After | Floor (do-nothing C binary, same wrapper) |
|---|---|---|---|
| first pass (after = 89d7400) | 121.0 ms (113.9-128.7) | 9.7 ms (6.0-11.9) | 7.8 ms |
| back to back on 90d78d0 | 119.3 ms (111.4-138.8) | 10.4 ms (7.5-12.0) | 8.1 ms |

- After value: 10.4 ms median second launch (back-to-back run on the final commit), 20/20 pages arrived.
- Real gain vs target: **11.4x wall clock, not 100x** (12.5x in the first pass). On the part this change controls, time above the floor of a do-nothing binary: 111.2 ms → 2.3 ms, about 47x (about 60x in the first pass). `--help` (Omarchy's private-launch probe): 94 ms → 3.5-4.3 ms. Cost: a first launch pays one extra exec, about +0.6 ms (4.75 vs 4.20 ms with a fake app).
- Why the gap: the remaining ~8 ms is the measuring wrapper itself (`env -i` + `prlimit` + bash fork/exec), which a do-nothing binary also pays; the launcher's own handoff is ~2 ms.
- Review: Gemini (`google/gemini-pro-latest` through opencode, on a scratch copy at `305c0ab`; the Gemini CLI refused the client and codex is broken by a mise shim loop). It read the bundle (plan, proof, `git log -p`) and the tree; it ran nothing and did not see the later commits. Depth was shallow: of its 3 findings, 1 was a false positive ("bare `index.html` is no longer made absolute": the old client did not do it either, `Backend::addressFor` only takes `/ ~/ ./ ../`, and the check passes on both versions), 1 was hardening (argc 0) and 1 a test gap (bare names, added). Closed: 2; rejected with evidence: 1. The real bug of this round was found by the author while checking the false positive: with no working folder `./etc/hostname` became `/etc/hostname` (`90d78d0`). The author also found, before review, that the packaged launcher missed makepkg's RELRO/BIND_NOW (`305c0ab`). An advisor pass then asked for a delayed-greeting case (parity with the old client's 150 ms wait, now pinned) and a check of other packaging paths (only PKGBUILD and install-desktop.sh exist in the repo; the release tarball is made by hand, see HANDOFF.md).
- Tests: `tests/launcher.sh` (16 checks; fails on `7776c91`: "links Qt"; its LFLAGS check fails on the `89d7400` Makefile: "the launcher ignores LFLAGS") and `handoffChecks` in `tests/checks.cpp` (wire bytes, 25-input equivalence with the old client, socket trust rules, stale socket < 150 ms, a 400 ms late greeting, no-cwd rows that fail on `305c0ab`: "got /etc/hostname"). Exception: the argc 0 hardening has no failing test, since Linux 5.18+ puts "" in argv[0] for an empty argv. `validate.sh` exits 0 at `c1d2688`: launcher 16 passed, checks 6421 passed, QML 52 passed.
- Not verified: the Hyprland focus step after a handoff (the seat runs sway).
- Follow-ups: (1) owner decision at merge: the package now installs two files (`/usr/bin/nodaysidle-browser`, `/usr/lib/nodaysidle-browser/nodaysidle-browser-app`), no new dependency; (2) Chromium opens `chromium index.html` as a local file, this browser (before and after) searches for `https://index.html`. A product change, not part of this plan.
