# 06. find every memory leak

Status: planned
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

## Result (fill in after the run)

- After value:
- Real gain vs target:
- Why the gap:
- Review findings closed:
- Follow-ups:
