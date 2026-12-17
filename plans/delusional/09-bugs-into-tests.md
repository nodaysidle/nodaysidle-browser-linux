# 09. turn every bug we fixed into a test that fails on the old code

Status: done; 41 of 129 fixes proven to fail on the old code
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

## Result

```
Prompt: turn every bug we fixed into a test that fails on the old code
Baseline: 129 fix commits; 23 carry a test; 0 proven to fail on the old code
After:    41 fix commits with a test proven to fail on the fix's reverted code: 22 of the 23
          with their own tests (old-tests.txt; 71aadd6's test passes on the old code) and 20 more
          with new checks (b670b68 is in both). 53 new window-less checks (tests/regress_cpp.inc),
          18 new QML tests (tests/qml/tst_regress_*.qml). One new bug found and fixed (9f45000).
Target:   all 129. Real gain: 41 of 129 (32%).
Why the gap: most of the other fixes live in Main.qml behaviour that needs a window and a
          running engine (focus, menus, page loads), or are docs and packaging fixes.
Reviewed by: Gemini Pro (google/gemini-pro-latest via opencode), findings closed: 3 of 5
          (rejected: 8bc12b6's check does fail on the old code, proof/09/8bc12b6-old.txt; noted: the
          old code took 6,225 ms against a 250 ms limit, a 25x margin)
Tests added: one per fix, named after the fix commit; each -old.txt in proof/09 holds the FAIL
          lines from a scratch copy with only that fix reverted: yes
```

- The new bug: a fish key set to nothing but a comment counted as a key (9f45000; proof/09/fishcomment-old.txt, 2 FAIL lines).
- Review fixes (dcb811c): readResource is tested with a real file outside qrc; the fish proof was re-run (the old file had duplicated lines); the `<b>` markup in test names is deliberate and commented.
- Follow-ups: the UI fixes need seat scripts.
