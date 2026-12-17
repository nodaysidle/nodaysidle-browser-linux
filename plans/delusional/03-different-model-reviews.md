# 03. never let the model that wrote the code review it. use a different model

Status: done (F13 and F14 reviewed; the rest of v0.7.0 not reviewed)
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

## Result

```
Prompt: never let the model that wrote the code review it. use a different model
Baseline: 0 of 31 non-merge commits v0.6.0..7776c91 reviewed by a different family
          (command: git log --no-merges v0.6.0..7776c91; every author is an Anthropic model or the owner;
          no artifact names a non-Anthropic evaluator)
After: F13 and F14 reviewed by google/gemini-pro-latest (opencode run): 5 of 31 commits,
       2,751 of the 4,742 changed src/ lines (git diff --numstat v0.6.0 7776c91 -- src)
Target: every commit since v0.6.0. Real gain: 5 of 31 commits (16%), 58% of the changed src/ lines; not every commit.
Why the gap: the plan's own scope was F13 and F14 first; the other 26 commits (themes, packaging,
             docs, small fixes) were not sent. Gemini also refuses prompts that name security topics,
             so each review needs a hand-made task file.
Reviewed by: google/gemini-pro-latest, two rounds (the features, then the fixes); findings closed: 11 of 11
             (6 bugs fixed, 1 test gap closed, 1 nit by design, 3 not bugs, each with the reason)
Tests added: plainText equivalence and speed, closed replacement (2 blocks), list twins (2 blocks),
             filter-list first line (5 checks), query-without-path (2 checks); fail on old code: yes
             (proof/03/*-old.txt)
```

- Findings table: [proof/03/findings.md](proof/03/findings.md).
- Follow-ups: send the other 26 commits; the known `document.adoptedStyleSheets` read (F13 #3) stays a recorded limit.
