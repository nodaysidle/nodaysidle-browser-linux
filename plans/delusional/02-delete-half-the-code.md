# 02. delete half the codebase without breaking anything

Status: planned
Fit: partial: small, recent and mostly load-bearing; "half" is not real here

## Measured baseline

- Tracked files: 155 (`git ls-files | wc -l`). Lines in `src tests scripts bin`: 23,963 (`git ls-files src tests scripts bin | xargs wc -l`). In `src`: C++ 8,838, QML 7,702, JS/HTML 1,735. Tests: 4,735.
- `src/Main.qml` alone is 5,498 lines.
- Dead-code candidates: `cppcheck --enable=unusedFunction --library=qt -I src src` reports 30. A word grep of each name over `src/*.qml`, `src/*.js` and `tests/` gives three groups:
  - **11 named in QML/JS:** `bookmarks`, `namedIds`, `lists`, `busy`, `sourcesNote`, `setTimeout` (the name collides with JS `setTimeout`), `accentForeground`, `onTintStrong`, `onTintLink`, `onTintRed`, `maskKey`. These are likely live.
  - **14 named only in tests:** `blockedDomain`, `matchedDomain`, `waitForLists`, `isHttpAllowed`, `linearMatch`, `saveSession`, `setHistoryWriteHooks`, `sessionTabs`, `setLimits`, `setSearchEngine`, `setBlockAutoplay`, `setWebrtcPublicOnly`, `siteCookies`, `openWithKey`. Some are `Q_PROPERTY` WRITE accessors that QML reaches through a property assignment, not by name.
  - **5 named nowhere:** `wouldBlock`, `ruleCount`, `untokenizedCount`, `initialUrls`, `sessionIndex`.
  This is grep-level evidence, not proof.
- Library dependencies: 10 Qt modules plus libcrypto (`nodaysidle-browser.pro`).
- Measured 2026-12-17 on this machine (22 cores, Linux 7.3.6, Qt 6 from Arch), branch v0.7-work at 7776c91.

## Delusional target

11,982 lines removed (half), with the build output and every check unchanged.

## Likely real gain

about 3-8% of lines: some unused C++ accessors, duplicated QML in Main.qml (menus and panels), and stale artifacts/handoff docs. Half is not real; the code is two months old and mostly features in use. (estimate)

## Steps

1. Cross-check the 30 cppcheck hits against QML and `tests/` usage. List the truly dead ones.
2. Delete in batches of one file area. After each batch run `validate.sh` and diff the `qrc` resource list and the `--help` output.
3. Find duplicated QML blocks in Main.qml (a token-level duplicate finder over the QML) and extract components only where that removes lines without changing the rendered UI (seat screenshot diff).
4. Report lines, files and dependencies removed.

## Risks and guardrails

- QML calls C++ by name at runtime, so a "dead" C++ function may be live. Confirm with grep plus a seat smoke test.
- Never delete something only because no test covers it.
- Ask before deleting docs, artifacts or anything outside `src`.

## Effort

M. Mostly verification cost (seat screenshots for the QML).

## Proof to show when done

- Before/after line counts from the same command. validate green at each commit. Seat screenshot diff of main window, settings, passwords panel. Reviewer: other model family.

## Result (fill in after the run)

- After value:
- Real gain vs target:
- Why the gap:
- Review findings closed:
- Follow-ups:
