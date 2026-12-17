# 10. turn everything we learned into skills and push it to main

Status: planned (runs last, after the user has seen the reports)
Fit: good: 32 learnings and existing project skills (product-harness, trail); "push to main" needs the owner's explicit yes

## Measured baseline

- Learnings: 32 in `.trail/learnings/`. Project skills in `.claude/skills/`: `delusional-prompts` (untracked), plus `product-harness` per the skill list.
- Broken links in skills: **not measured**. Measure with a link-check script over `.claude/skills/**/*.md`.

## Delusional target

Every lesson from runs 01-09 in a skill, each rule with the failure behind it, all links resolving.

## Likely real gain

1-3 skills (seat-safe UI testing, adblock rule semantics, perf gates). (estimate)

## Steps

1. Collect the lessons from the run reports. 2. Group them by task. 3. Write SKILL.md files with references. 4. Link-check, frontmatter-parse, and a secrets/private-path grep. 5. Open a PR. Push to master only on the owner's explicit order (standing rule: no push to master while a known-defect list exists).

## Risks and guardrails

- No private paths (/home/arch), no keys, no machine names.

## Effort

S.

## Proof to show when done

- The skill count, the links checked and resolving, the PR link.

## Result (fill in after the run)

- After value:
- Real gain vs target:
- Why the gap:
- Review findings closed:
- Follow-ups:
