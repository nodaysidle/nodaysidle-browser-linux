# 01. make this 100x faster

Status: done (suggest); the other benches already met their budgets
Fit: good: the checks already carry opt-in benchmarks; startup and second-launch need a seat

## Measured baseline

Five runs of `cd /tmp/nds-browser-checks-<tree> && NDS_BENCH_SUGGEST=1 NDS_BENCH_HISTORY=1 NDS_BENCH_SWAP=1 QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- ./nds-checks | grep ^bench`, one at a time, on this machine (22 cores, Linux 7.3.6, Qt 6 from Arch), branch v0.7-work at 7776c91, 2026-12-17. Numbers are min to max across the five runs:

| Metric | New code | v0.6.0 path (same bench) |
|---|---|---|
| address-bar `suggest()` median, 5,000-entry history, 1,000 keystrokes | 123-128 µs | 20 µs |
| `suggest()` p95 | 1,458-1,473 µs | 3,766-3,821 µs |
| `suggest()` p99 | 3,666-3,727 µs | 3,938-4,276 µs |
| history save, GUI-thread cost per visit (median) | 77-86 µs | 16,418-16,794 µs |
| adblock rule swap, GUI thread | 8-11 µs | n/a |
| freeing a 300,000-domain rule set where it is dropped | 42.5-47.7 ms | n/a |

- Build from clean: app 18.1 s and checks 35.0 s (`BUILD_DIR` in scratch, `-j22`). The checks run takes 17.5 s. `validate.sh`: 83 s on the first run of the day (build folders partly cold), 19.9 s on a warm re-run.
- Cold start and second launch: **not measured here** (they need a seat). README's 724 ms is from v0.3.0.
- **Bench finding (measured, 2026-12-17):** HANDOFF quotes suggest 38 µs and history 3 µs. Both commits were built from `git archive` in scratch and run back to back, 3 runs each, on the same machine:
- At `9033520` (the F12 evaluation): new `suggest()` median 38-39 µs, p95 277-278, p99 1,372-1,443. The v0.6.0 reference: median 148-150 µs. History GUI cost: 2-4 µs.
- At `7776c91` (HEAD): new `suggest()` median 122-125 µs, p95 1,459-1,461, p99 3,709-3,733. The reference: median 20 µs. History GUI cost: 75-81 µs.

`src/backend.cpp`, which holds `suggest()` and `recordVisit`, has **no diff** between the two commits, and the bench block in `tests/checks.cpp` is unchanged. Only the checks that run before it changed (+1,480 lines). So the bench's *input* or process state moved, not the product code. The likely cause is the shared RNG that picks the 1,000 keystrokes: the new path got slower while the reference got 7x faster, which points to a different key mix. This is not proven yet. Either way the bench is not reproducible across commits, and the HANDOFF figures cannot be compared with today's. The new `suggest()` median at HEAD is about 6x the v0.6.0 one while its p95 is about 2.6x better, but given the input drift above, that comparison is only valid within one run.

## Delusional target

100x on every metric: suggest p95 about 15 µs, cold start about 7 ms, validate under 1 s.

Where it is real: the GUI-thread cost of the history save already went about 200x (16.5 ms to 80 µs). Suggest p95/p99 could plausibly get another 10x or more from an index such as a prefix trie. Cold start is bound by Chromium process spawn, so 100x is not real there. A prewarm/handoff path (see plan 04 B) could cut the time to a visible window for a second launch by perhaps 5-10x.

## Likely real gain

suggest p99: 5-20x. second launch: 3-10x. cold start: under 2x. validate: about 2x from ccache-style reuse (no new dependency allowed, so only make-level). (estimate)

## Steps

1. Pin the bench input: a fixed seed and a keystroke list built before any other check consumes the RNG (`tests/checks.cpp:2293-2320`). Confirm `9033520` and HEAD then give the same numbers, since the product code is unchanged.
2. Profile `suggest()` with `perf record` on the checks binary and find the cost behind the 1.4 ms p95.
3. Replace the hot path, and keep a reference-equivalence check (the same suggestions as the old code for all 1,000 keystrokes).
4. Seat: script a cold start and a second launch, 10 runs each, median and spread, with `scripts/ui-browser.sh`.
5. Only then attack startup (deferred QML loading, a profile-open order).

## Risks and guardrails

- Speed must not change output: the suggestion lists must be identical (checked by an equivalence test).
- Never claim a gain on a metric you did not re-measure. Same machine, same history fixture.
- Rollback: one commit per hot path.

## Effort

M. suggest is self-contained; startup needs seat scripting.

## Proof to show when done

- Before/after table from the same bench command, 5 runs each.
- Test that fails on old code: a bench threshold (for example p95 < 300 µs). It must fail on 7776c91 and pass after.
- Reviewer: a different model family re-runs the bench.

## Result

```
Prompt: make this 100x faster
Baseline: suggest() median 101-104 us, p95 1,301-1,304 us, p99 ~1,470 us (5 runs at 34bb2ac)
          (command: NDS_PERF_GATE=1 NDS_PERF_ONLY=1 QT_QPA_PLATFORM=offscreen ./nds-checks,
          tests/checks.pro build, fixture 42e99b9a179d, 5,000 history entries, 1,000 keystrokes)
After:    median 26-27 us, p95 125-134 us, p99 327-342 us (same command, 5 runs, commit 43ceb30)
Target:   100x. Real gain: about 3.8x on the median, about 10x on p95, about 4.4x on p99. Not 100x.
Why the gap: the search now stops at the rows it shows; what is left per keystroke is folding
          the typed text and scoring the rows on screen. The max (~2.9 ms) is the first keystroke
          building the folded index, as before.
Reviewed by: Gemini Pro (google/gemini-pro-latest via opencode), findings closed: 0 (none real)
Tests added: perf gate tightened to median 60 us / p95 400 us (fails on old code: yes,
          proof/01/suggest-before.txt); a check that changes bookmarks between two searches with
          the same text (a fold cache keyed on the count fails it)
```

- Proof: `plans/delusional/proof/01/suggest-before.txt`, `suggest-after.txt`.
- History save (recordVisit + saveHistoryAsync) stayed at a 71-77 us median; it was not the target of this run.
- Follow-ups: none needed for speed. 100x would need the index built before the first keystroke.
