# 07. find every hidden rule in this project. prove each one, or show me where it breaks

Status: done; 215 rules, 123 proven, 4 broken (fixed), 88 unknown
Fit: good: 32 trail learnings each carry a "Watch out", 129 fix commits, several rules exist only in prose

## Measured baseline

- Rules written down in prose: 32 learnings in `.trail/learnings/`, all 32 with a "Watch out" section. Plus AGENTS.md (3 rules), `dev/CONTRACT.md` and 14 feature contracts.
- How many have an automated check: **not measured yet**. Measure by mapping each learning's rule to a check name in `tests/checks.cpp` or `tests/qml`, or none.
- Examples of hidden rules, read from the learnings: "a new-window request must be answered inside its signal handler"; "permission Deny must be reset right away"; "link hints commit on key release"; "the renderer sandbox stays on"; "a private window writes nothing to disk".

## Delusional target

Every rule stated as one true/false sentence with a check that ran: proven, broken (smallest input) or unknown (why).

## Likely real gain

About 40-60 rules. Expect a third to have no check today. Expect 1-5 to break under hostile input (for example adblock parsing, session.json, history.json corruption). (estimate)

## Steps

1. Extract rules from the learnings, AGENTS.md, contracts and code asserts into one table.
2. Map each rule to an existing check, or mark it unguarded.
3. For unguarded rules, write a check, hostile inputs first (fuzz `parseList`, `Importer::parseCsv`, session/history JSON).
4. Report proven, broken or unknown. Each broken rule becomes a bug with its smallest input.

## Risks and guardrails

- A rule proven only by argument does not count. - Fuzzing runs under prlimit --core=1:1.

## Effort

M.

## Proof to show when done

- The rule table with a check name per row. The fuzz corpus and crashes (if any) with the minimal input.

## Result

```
Prompt: find every hidden rule in this project. prove each one, or show me where it breaks
Baseline: 32 learnings with a "Watch out", AGENTS.md, 15 contracts; checks per rule not mapped
After:    215 rules in one table (proof/07/rules.md): 123 proven, 4 broken, 88 unknown
          (command: the rule table, each row naming its check; checks in tests/rules.inc)
Target:   every rule proven or broken. Real gain: 127 of 215 settled (59%); 88 unknown.
Why the gap: 58 rules need a window, a page or a running engine, and 32 are unguarded
          process rules, rules about deleted code or timing targets.
Reviewed by: Gemini Pro (google/gemini-pro-latest via opencode), findings closed: 2 of 4
          (rejected: the "F13 C0x" check names exist, 22 of them; /dev/zero is a read-only refusal)
Tests added: tests/rules.inc, 12 seeded bugs caught; brokenRulesFixed fails 4 on the old code:
          yes (proof/07/broken/checks-old.txt: 6628 passed, 4 failed; new 6632 passed, 0 failed)
```

- The four broken rules, fixed in 34bb2ac: a restored window picks the wrong tab, and the active window changes, when a damaged entry sits before it; a valid settings file over 4 MiB was cut, failed to parse and every setting was reset; history.json was capped at 5,000 only when visits were recorded, not when loaded.
- Review fixes (dcb811c): R-LOGIN-ORIGIN now checks that login.js has exactly one `console.` and it sits inside the send block; R-ABP-NO-BACKTRACK is timed (under 1 s).
- Follow-ups: the 58 seat-only rules need a seat runner that can drive a window.
