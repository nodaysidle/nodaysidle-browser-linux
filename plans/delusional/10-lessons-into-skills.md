# 10. turn everything we learned into skills and push it to main

Status: done; 1 skill, 11 links checked, pushed with the branch on the owner's order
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

- No private paths (home folders), no keys, no machine names.

## Effort

S.

## Proof to show when done

- The skill count, the links checked and resolving, the PR link.

## Result

```
Prompt: turn everything we learned into skills and push it to main
Baseline: 32 learnings; 1 tracked project skill (product-harness); lessons from runs 01-09 in no skill
After:    1 new skill, .claude/skills/measure-and-prove (SKILL.md plus 5 references: gates,
          old code, seat, memory, review); 11 relative links, 11 resolve; frontmatter has name
          and description; no private path, address or key (grep)
Target:   every lesson in a skill. Real gain: the lessons of runs 01-09 that change how the
          next change is measured or proven, each with the failure behind it.
Why the gap: lessons already in a trail learning or AGENTS.md (sandbox on, no new dependency,
          seat only) stay where they are and are not copied.
Reviewed by: not reviewed by another model (docs only, written last)
Tests added: none (no code); the link check is the proof
```

- Push: the owner approved pushing the branch and master in advance on 2026-12-17.
