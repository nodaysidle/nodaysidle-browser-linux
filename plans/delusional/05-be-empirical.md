# 05. be empirical. prove it with numbers

Status: done; 5 gates under `validate.sh --perf`, each failed on a seeded fault
Fit: good: the README makes performance and privacy claims, some measured on v0.3.0 and never re-measured

## Measured baseline

- README claims with no current measurement: "Performance figures were measured on v0.3.0 and not re-measured since" (README, Known limits); "cold start 724 ms" (competition doc citing README). There are 4 opt-in benches, but none is a gate: `validate.sh` runs no benchmark threshold.
- Current numbers: see plan 01 (5 runs).
- The benches are not reproducible across commits. `suggest()` is unchanged between `9033520` and HEAD, yet its bench median moved from 38 µs to 122-125 µs, and history from 2-4 µs to 75-81 µs, in back-to-back runs on the same machine (details in plan 01). A gate on these benches is meaningless until the input is pinned.
- Network: the learning "Test the browser's network features with a small program built on the backend" (2026-11-25) rules out driving the live desktop. Network-side checks link `backend.o` and `moc_backend.o` into a throwaway program that runs offscreen with scratch XDG folders. The learning "Local HTTP tests cannot prove third-party cookies…" (2026-11-04) says cross-site cookie checks need HTTPS with a trusted cert, so they go by `cookies.sqlite` rows instead.
- Privacy claim "no telemetry, network only to sites you visit": no automated check found. A seat run with a logging proxy would measure it.

## Delusional target

Every claim in README and PRODUCT.md backed by a gate that can fail, seeded with a fault to prove it.

## Likely real gain

About 6-10 gates: startup, suggest p95, history GUI cost, adblock median/p99, zero unexpected hosts at idle, private window writes 0 files. (estimate)

## Steps

0. Pin every bench's input (seed, fixture built first) so the same commit gives the same number and different commits can be compared.
1. List each claim in README/PRODUCT.md as a metric with a threshold taken from measured data (5 runs, with spread).
2. Turn the 4 benches into gates with thresholds at about 2x the measured p95 spread, behind an opt-in `validate.sh --perf` so the default gate stays fast and network-free.
3. Seat gate: launch through `ui-browser.sh` with an empty profile, sit idle 60 s, and count outbound hosts (expect 0).
4. Seed one fault per gate (for example a sleep in `suggest`) and show the gate fails.
5. Fix or delete README numbers that fail.

## Risks and guardrails

- Do not tune a threshold to pass. Timing gates on a busy 22-core desktop are noisy: use medians and generous margins, opt-in.

## Effort

M.

## Proof to show when done

- A table of claim, number, threshold and pass/fail. A seeded-fault run showing each gate failing.

## Result

```
Prompt: be empirical. prove it with numbers
Baseline: 0 performance or privacy gates; bench input drifted per run (fixture hash changed every run)
          (command: bash scripts/validate.sh, no threshold; proof/05/limits-runs.txt)
After:    bash scripts/validate.sh --perf gates, on a pinned fixture (42e99b9a179d):
          suggest median and p95, history save median, second-launch handoff (median under 25 ms,
          20/20 pages arrive), idle network (no remote socket in 15 s, about 5 looks a second),
          and the window soak (plan 06: 80 windows opened and closed give back what they took)
Target:   every README and PRODUCT.md claim gated. Real gain: 5 gates on the claims that can be
          timed or counted headless; cold start and adblock p99 are not gated.
Why the gap: a cold start and a page load need a warm, quiet desktop to give a stable number;
          on a busy 22-core machine they swing more than a useful threshold.
Reviewed by: Gemini Pro (google/gemini-pro-latest via opencode), findings closed: 3 of 4
          (the fourth, visit times varying, is not real: suggest() has no recency score)
Tests added: tests/idle-net.sh (the old measure script fails 3 of its 4 checks: yes)
```

- Seeded faults, one per gate: a 300 us sleep in recordVisit fails the history gate (471 us against 250 us, `proof/05/fault-history.txt`); a sleep in suggest fails the suggest gate (`fault-suggest.txt`); a 30 ms sleep in the launcher fails the handoff gate (41.1 ms median, `handoff-gate.txt`); a start page on a TEST-NET address that never answers fails the idle gate (`idle-network.txt`); the code before d168429 fails the window soak (`proof/06/window-soak-gate.txt`).
- Clean idle run: `browser_pids=16 samples=79 udp_unbound=0 remote_sockets=0`.
- Follow-ups: a cold-start gate on a quiet seat; a private window writes 0 files, checked on the seat.
