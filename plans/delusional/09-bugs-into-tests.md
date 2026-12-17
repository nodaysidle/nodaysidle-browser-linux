# 09. turn every bug we fixed into a test that fails on the old code

Status: planned
Fit: good: lots of fix history, a fast window-less suite and a QML test suite

## Measured baseline

- Fix commits: 129 (`git log -i --grep='^fix'`). Fix commits that touch `tests/`: 23 (a `git show --stat` loop). So 106 fixes have no test in the same commit. Some may be covered by later tests, and some are seat-only (UI) fixes.
- Proven to fail on the old code: **not measured** for any of them.
- Suite size today: 6,348 window-less checks and 52 QML tests, all passing (validate.sh, 2026-12-17).

## Delusional target

All 129 fixes covered by a test proven to fail on the pre-fix commit.

## Likely real gain

About 40-70 testable window-less (C++/JS logic). About 30-50 are UI/seat-only, and those need seat scripts or are listed as skipped with a reason. A few are doc/packaging fixes with nothing to test. (estimate)

## Steps

1. Table: fix commit, area, covered-by-test (name) or none, testable window-less / seat / not testable.
2. For each uncovered testable fix: write the test, check out `<fix>^` in a worktree (scratch), run it and save the failure, then run on HEAD and save the pass.
3. Batch commits by area. validate green at each commit.

## Risks and guardrails

- Do not change a fix to make a test pass. - Old commits may not build with today's Qt: say so, and use a test-only revert of the fix hunk instead.

## Effort

L (129 commits). Can be split by area.

## Proof to show when done

- Counts: bugs reviewed, tests added, tests proven to fail on old code (saved logs per test).

## Result (fill in after the run)

- After value:
- Real gain vs target:
- Why the gap:
- Review findings closed:
- Follow-ups:
