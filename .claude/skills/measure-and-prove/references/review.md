# A different model reviews

- On this machine only `opencode run -m google/gemini-pro-latest` worked. The Gemini CLI
  says its client is no longer supported, and the codex shim looped.
- Give the reviewer a `git archive` copy of the tree, the diff, the plan and the proof files,
  not the author's summary. Ask for file:line, the failing input and how sure it is.
- Check every finding before acting. Rejected with evidence in this run: check names that do
  exist, a /dev/zero read that is a refusal, a check whose old-code failure is on file, and a
  "recency score" that suggest() does not have.
- Real findings it caught: a gate baseline inside warm-up, an idle check that looked once, a
  rule check that did not test the rule, and a proof file with duplicated lines.
- Record findings closed and rejected, with the reason, in the plan's Result.

Back to the [skill](../SKILL.md).
