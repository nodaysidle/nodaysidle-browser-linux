# Proving a test fails on the old code

- Make a scratch copy with `git archive <fix>`, then revert only the fix's product code:
  `git show <fix> -- src | git apply -R`. Keep the tests from today. Where later commits moved
  the code, revert by hand and say so in the proof.
- Build `tests/checks.pro` (and `tests/qml/qmltests.pro` when QML changed) out of tree and run
  offscreen. Save the FAIL lines and the summary line as `<hash>-old.txt`, the pass as
  `<hash>-new.txt`.
- A test that fails to build on the old code (the function did not exist) counts, but say so.
- A test that passes on the old code proves nothing: drop it or rewrite it. Plan 09 dropped a
  disabled-button test and an on-tint ink test this way, and 71aadd6's own test passes on its
  old code.
- Name each check after its fix commit (`tests/regress_cpp.inc`, `tests/qml/tst_regress_*.qml`).
- Re-run the proof after any change to the check; a stale proof file had every line twice.
- A test needs a real input: the readResource check first used a path that did not exist, so
  it passed whatever the code did. It now reads a real file outside qrc.

Back to the [skill](../SKILL.md).
