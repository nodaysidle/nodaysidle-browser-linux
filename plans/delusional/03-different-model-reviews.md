# 03. never let the model that wrote the code review it. use a different model

Status: planned (also the review rule for every other plan)
Fit: good: gemini, codex, grok, opencode and dsh (DeepSeek) CLIs are installed on this machine

## Measured baseline

- Count of v0.7.0 work (`master` vs. the v0.6.0 tag) reviewed by a different model family: **not measured**. The `artifacts/eval-*` folders show independent *evaluations* of F11-F16, and the evaluator model is not recorded in the REPORTs read so far. Measurable by listing the evaluator per REPORT.md.
- Open PRs: 0 (`gh pr list`). Commits: 263. Commits since 2026-11-17: 122.

## Delusional target

Every commit since v0.6.0 reviewed by a different family, with every finding closed on fresh evidence.

## Likely real gain

A one-off review of the v0.7.0 diff, F13 (adblock, ~1,500 lines) and F14 (notifications, ~530 lines) first. Expect real findings in the parser and D-Bus code. (estimate)

## Steps

1. Record which model wrote and evaluated each F11-F16 commit (from artifacts and commit trailers).
2. Give a different family (for example gemini) the commits, `dev/contracts/F13.md`/`F14.md` and the eval artifacts, not any summary.
3. Number the findings with severity and verdict. Each closes only with a new test or a re-run.

## Risks and guardrails

- The reviewer must not run anything on the owner's desktop: give it the seat rules from AGENTS.md. - No key or secret in the prompt.

## Effort

S per feature. M for the whole release.

## Proof to show when done

- Findings table (n, severity, PASS/NOT PASS) and the tests added per finding, failing on the old code.

## Result (fill in after the run)

- After value:
- Real gain vs target:
- Why the gap:
- Review findings closed:
- Follow-ups:
