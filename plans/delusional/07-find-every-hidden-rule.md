# 07. find every hidden rule in this project. prove each one, or show me where it breaks

Status: planned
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

## Result (fill in after the run)

- After value:
- Real gain vs target:
- Why the gap:
- Review findings closed:
- Follow-ups:
