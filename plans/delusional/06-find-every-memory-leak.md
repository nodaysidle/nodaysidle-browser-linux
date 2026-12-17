# 06. find every memory leak

Status: done (tabs and windows); DevTools, private window and list reload not measured
Fit: partial: the window-less code is clean under LeakSanitizer; the real exposure is tabs, windows and WebEngine views in the running browser

## Measured baseline

- `tests/checks.pro` built with `-fsanitize=address -g` (qmake args only, no repo change) and run with `ASAN_OPTIONS=detect_leaks=1`. Under ASan with `detect_leaks=0`: 6,348 checks passed, no memory error reported. With `detect_leaks=1` (the run that wrote the leak log; its pass line was not captured): LeakSanitizer reports 34,692 bytes in 10 allocations, one direct leak of 112 B from `QDBusArgument::beginStructure` called at `tests/checks.cpp:3656` (test code, D-Bus, not product code). Product leaks found by this run: 0.
- Window-full browser: **not measured**. valgrind and heaptrack are not installed. To measure, run a seat soak: open and close 200 tabs, then 20 windows (F15) and 20 DevTools windows (F16), and record RSS of the browser and its renderer processes after each round from `/proc/<pid>/status`.
- Measured 2026-12-17 on this machine (22 cores, Linux 7.3.6, Qt 6 from Arch), branch v0.7-work at 7776c91.

## Delusional target

Zero growth per round after warm-up for tabs, windows, DevTools, the private window, and list reload.

## Likely real gain

Unknown until the soak runs. The likely suspects are QML objects created per window or tab (F15/F16 are new) and per-request caches in AdBlocker (blocked counts per host). (estimate)

## Steps

1. Write the seat soak script (ui-seat.sh and ui-browser.sh, `prlimit --core=1:1`), N=200, RSS per round to CSV.
2. Run it 3 times and keep the slope from round 2 on.
3. For a climbing line, bisect by feature (tabs only, windows only, DevTools only).
4. Fix each leak, with a soak check that fails on the old code.
5. Add an ASan/LSan opt-in mode to validate.sh for the window-less checks.

## Risks and guardrails

- Chromium renderers cache by design: measure the browser process and renderers separately, and do not call warm-up a leak. - The seat only. Never on the owner's desktop.

## Effort

M. Most of it is the soak harness.

## Proof to show when done

- RSS-per-round charts before and after, same N. The LSan report before and after.

## Result

Harness: `scripts/measure-soak.sh <app> <client> <dir> <rounds> <tabs>` on a private seat. Each round hands
`<tabs>` local pages to the running browser through the launcher, closes them (Ctrl+W, or with
`NDS_SOAK_WINDOWS=1` new windows closed through the seat's sway), waits 3 s and records the RSS of
the browser process and of its whole session. Every round of every run below opened and closed what
it should (tabs_peak = tabs + 1, tabs_open = 1).

**Tabs, no leak.** 100 rounds x 10 tabs (1,000 tabs), `proof/06/tabs-100x10.csv`: browser RSS 424,100 KB
at round 5 and 425,360 KB at round 100; least-squares slope over rounds 5-100 is +7 KB per round
(+0.7 KB per tab), session RSS -2.7 KB per round. A 30 x 10 run (`tabs-30x10.csv`) agrees.

**Windows, a leak, fixed.** 20 rounds x 5 windows (100 windows) with the same command:

| | round 0 | round 20 | growth | slope, rounds 10-20 (least squares) |
|---|---|---|---|---|
| before (`windows-20x5-before.csv`) | 380,612 KB | 1,569,556 KB | +1,189 MB | +24.1 MB per round |
| after (`windows-20x5-after.csv`) | 378,424 KB | 575,112 KB | +197 MB | -1.0 MB per round (flat from round 6) |

Cause: a closed window is destroyed (an instrumented build printed every destroy), and the heap it
used is freed: glibc's in-use count went back to 150-157 MB with one window each round, but the free
heap grew 245 -> 858 MB in 4 rounds, held resident because live blocks sit above it. Fix:
`src/windows.cpp` calls `malloc_trim(0)` one second after the last window of a burst is destroyed
(glibc only, no new dependency). The remaining 197 MB is warm-up in the first 6 rounds; the in-use
heap still creeps about 0.4 MB per window (QML and Qt internals, not traced further).

Test that fails on the old code: `tests/window-soak.sh` (in `validate.sh --perf`), 16 rounds x 5
windows, fails when the median RSS of rounds 14-16 is over 60 MB above that of rounds 6-8. Old code:
growth 320,396 KB, FAIL. New code: 7,972 KB, pass (`proof/06/window-soak-gate.txt`).

- After value: tabs +0.7 KB per tab; windows flat after round 6 (was +4.8 MB per window, rounds 10-20).
- Real gain vs target: zero growth after warm-up for tabs and windows, met on this seat. Total growth
  over 100 windows 1,189 -> 197 MB, about 6x less. DevTools windows, the private window and list
  reload: not measured.
- Why the gap: the DevTools and private-window soaks need their own close paths; not built in this run.
- Gate noise (measured 2026-12-17, `proof/06/window-soak-noise.txt`): unchanged code grew from -1.3 MB
  to 63.6 MB over four runs, and one run failed the 60,000 KB limit. A leak like the one fixed (320 MB) is
  still far outside that, but re-run a single failure once before believing it.
- Review findings closed: 1 of 1. Gemini (opencode, google/gemini-pro-latest) found the first gate
  compared against rounds 4-6, still warm-up, with too wide a limit for the gap; the gate now
  compares rounds 14-16 with 6-8 at 60 MB. It found nothing wrong in the trim, the round ranges, the
  median, the sway window selection or the plan's numbers.
- Follow-ups: DevTools / private window / list-reload soaks; an ASan/LSan opt-in in validate.sh.
