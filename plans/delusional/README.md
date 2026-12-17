# Delusional prompts: nodaysidle-browser-linux

Planned 2026-12-17 on branch `v0.7-work` at `7776c91`. Nothing here changed code. The user's argument for this run was "go study how the real thing works and make it 100x better", so plan 04 is the pre-pick and has the most depth.

## Scan

- **Stack:** C++17, Qt 6 Quick/QML, QtWebEngine (Chromium), qmake6, pure Wayland, Arch/Omarchy only. Libraries: 10 Qt modules + libcrypto (`nodaysidle-browser.pro`). No Rust left.
- **Size** (`git ls-files … | xargs wc -l`): 155 tracked files. 23,963 lines in `src tests scripts bin`. In `src`: C++ 8,838, QML 7,702 (`Main.qml` alone 5,498), JS/HTML 1,735. Tests: 4,735.
- **Build:** `./bin/build`. Clean build of the app: 18.1 s at `-j22`; the binary is 1.32 MB.
- **Tests:** `bash scripts/validate.sh` exits **0**: build, qmllint clean, **6,348 checks passed / 0 failed** (125 themes, 5,125 contrast pairs), **52 QML tests passed / 0 failed**. It took 83 s on the first run of the day and 19.9 s on a warm re-run. From clean: checks build 35.0 s, checks run 17.5 s. The build prints only `-Wunused-result` warnings from `tests/checks.cpp`.
- **Benchmarks:** four opt-in env benches in `tests/checks.cpp` (`NDS_BENCH_SUGGEST`, `_HISTORY`, `_SWAP`, `_ADBLOCK=<lists dir>`). None gates. Today's figures are in plan 01.
- **UI testing:** private headless seat only (`scripts/ui-seat.sh`, `scripts/ui-browser.sh`). Never the owner's desktop.
- **Tooling present:** gcov, clang-tidy, cppcheck, ASan (gcc). Absent: valgrind, heaptrack, lcov, cloc. No CI (`.github/workflows` is missing).
- **Other model families installed:** gemini, codex, grok, opencode, dsh (DeepSeek).
- **History:** 263 commits since 2026-10-02, 122 since 2026-11-17. 129 `fix` commits, of which 23 touch `tests/`. Open PRs: 0. No flaky test showed today: all 5 runs that printed the pass line had 6,348 passing (two validate runs, a clean build, an ASan build and a bench run).
- **In production:** v0.7.0, released 2026-12-16 as an Arch package. The owner runs it daily.
- **What the owner cares about most** (HANDOFF/PRODUCT): privacy by default, zero telemetry, sandbox on, no new dependencies, no release while any known defect is open, and seat-only UI testing.
- **Bench finding:** `suggest()` and `recordVisit` (`src/backend.cpp`) did not change between `9033520` and HEAD, yet in back-to-back runs on the same machine the suggest bench median went from 38 µs to 122-125 µs and the history bench from 2-4 µs to 75-81 µs. The bench's input or process state drifted with the checks added before it, most likely through the shared RNG. HANDOFF's figures and today's are therefore not comparable, and the benches cannot gate until their input is pinned (plans 01 and 05).
- **Stale fact:** `docs/research/competition-2026-12.md` §1 still says `--help`/`--incognito` are unsupported, but `src/launch.cpp` handles both now.
- **Not measured in this session:** anything that needs a download (EasyList, a reference ad-block engine, a request corpus). None were downloaded, and plan 04 says what is needed.

## Ranked plans (impact versus effort, best first)

| # | Prompt | Baseline (measured unless marked) | Target | Likely real gain (estimate) | Effort | Risk | Plan |
|---|---|---|---|---|---|---|---|
| 1 | 04 study the real thing (**run: Candidate B**) | second launch 121.0 ms median (measured; Candidate A's 4,156 skipped rules not run) | 100x faster second launch | **done: 10.4 ms, 11.4x wall, ~47x above the 8.1 ms wrapper floor; not 100x** | M | packaging now two files | [04](04-study-the-real-thing.md) |
| 2 | 09 bugs into tests | 129 fix commits, 23 with tests in the same commit, 0 proven to fail on old code | 129/129 | **done: 41 of 129 fixes proven to fail on the old code (32%); 53 checks and 18 QML tests added; 1 new bug fixed** | L | old commits may not build | [09](09-bugs-into-tests.md) |
| 3 | 07 hidden rules | 32 learnings with "Watch out", guarded count not measured | every rule proven or broken | **done: 215 rules, 123 proven, 4 broken (fixed in 34bb2ac), 88 unknown** | M | low | [07](07-find-every-hidden-rule.md) |
| 4 | 05 be empirical | 4 benches, 0 perf gates, bench input drifts across commits; README perf numbers from v0.3.0 | every claim gated | **done: 5 gates in `validate.sh --perf` (suggest, history save, handoff, idle network, window soak), each failed on a seeded fault** | M | noisy timing gates | [05](05-be-empirical.md) |
| 5 | 01 100x faster | suggest median 123-128 µs / p95 about 1.46 ms; history GUI 77-86 µs; swap 8-11 µs; bench input not pinned (38 µs at `9033520`, same code) | 100x | **done: suggest median 101-104 → 26-27 µs (3.8x), p95 1,301 → 125-134 µs (10x), p99 4.4x; not 100x** | M | output must not change | [01](01-make-it-100x-faster.md) |
| 6 | 03 different model reviews | 0 of 31 commits since v0.6.0 reviewed by another family | every commit since v0.6.0 | **done: F13+F14 (5 of 31 commits, 58% of changed src lines) reviewed by Gemini Pro; 11 findings, 6 bugs fixed with failing-on-old tests** | S-M | low | [03](03-different-model-reviews.md) |
| 7 | 06 memory leaks | LSan on 6,348 window-less checks: 0 product leaks (1 test-code D-Bus leak, 112 B direct); browser soak not measured | zero growth per round | **done: 1,000 tabs flat (+7 KB/round); 100 windows grew +24.1 MB/round, now −1.0 MB/round (malloc_trim after a window closes); gated** | M | renderer caching looks like a leak | [06](06-find-every-memory-leak.md) |
| 8 | 02 delete half | 23,963 lines; 30 cppcheck "unused" hits, many QML-invoked | 11,982 lines removed | **done: 75 lines (0.4%); 5 dead names and the one-window session path; not half** | M | QML calls C++ by name | [02](02-delete-half-the-code.md) |
| 9 | 08 two models argue | not measurable (decision) | 2 ADRs (handoff protocol; extensions retry) | **Skipped: no live decision (F17 dropped, handoff settled by 04)** | S | low | [08](08-two-models-argue.md) |
| 10 | 10 lessons into skills | 32 learnings, link check not measured | all lessons as skills | **done: 1 skill (measure-and-prove, 5 references), 11 of 11 links resolve** | S | push to master needs an explicit yes | [10](10-lessons-into-skills.md) |

Skipped: 08 (no decision waiting; its plan says why). 02 was a partial fit. All runs on branch `delusional/04-launcher`, 2026-12-17.

## Plan 04 choice

The prompt does not name the real thing. The user picked **B**. Plan 04 listed three candidates:
- **A (recommended):** the ad blocker against the real filter engines (ABP docs, uBO static-filter wiki, adblock-rust) on EasyList + EasyPrivacy, using a recorded request corpus.
- **B:** the Omarchy launcher contract: Chromium's `SingletonSocket` handoff, prewarm and `--app=`. Omarchy allow-lists binary paths, so only our own second-launch path can get faster.
- **C:** link hints vs. Vimium. Weak, because there is no corpus to measure against.
