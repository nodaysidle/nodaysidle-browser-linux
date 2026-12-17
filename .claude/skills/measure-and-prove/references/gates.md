# Perf gates

`bash scripts/validate.sh --perf` gates: the suggest median and p95, the history save median
(`tests/perf.inc`, `NDS_PERF_GATE=1`), 20 second launches (`scripts/measure-handoff.sh`), an
idle network (`scripts/measure-idle-net.sh`, checked by `tests/idle-net.sh`) and the window
soak (`tests/window-soak.sh`).

- **Hash what you pin, not a file that carries times.** The first fixture hash covered
  history.json, whose visit times change every run, so the hash differed every run. It now
  hashes addresses, titles and keystrokes.
- **Limits about twice the slowest of five runs.** Medians and p95, never the max: the first
  keystroke builds the folded index and costs ~3 ms every time.
- **Seed one fault per gate and keep the output** in `plans/delusional/proof/05/`: 300 us sleeps
  in suggest and recordVisit, a 30 ms sleep in the launcher, a start page on a TEST-NET
  address that never answers.
- **A network gate looks for the whole wait.** The first idle check looked once at the end:
  a socket closed before then was missed, a crashed browser held no socket and passed, and a
  bound-only UDP socket counted as remote. It now looks about 5 times a second, fails when
  the browser is gone, and lists bound-only UDP apart.
- **Judge a soak after warm-up.** The first window-soak gate compared against round 1, inside
  the warm-up, so a real regression could hide in it. It now compares rounds 14-16 with 6-8.

Back to the [skill](../SKILL.md).
