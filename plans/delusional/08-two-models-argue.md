# 08. let two different models decide on their own. then make them argue

Status: planned (partial fit)
Fit: partial: the vault says "Open decisions: None"; two decisions are expensive enough to argue

## Measured baseline

not measurable (a decision process, not a metric). Two candidate questions: (a) Should the browser speak Chromium's SingletonSocket protocol and a prewarm mode so Omarchy's handoff works, given Omarchy allow-lists binary paths? (b) Note: the owner dropped F17 on 2026-12-16, so reopening it needs the owner's say-so first. Should extensions (F17, dropped after the QtWebEngine `setExtensionEnabled` crash in `docs/upstream/`) be retried on a newer Qt, or ruled out for good?

## Delusional target

Two families (for example gemini and codex) answer each question alone, then each attacks the other's answer. The facts that surface are checked on this machine.

## Likely real gain

One written decision (ADR in docs/) per question. The user decides. (estimate)

## Steps

1. Write each question with constraints (no new deps, sandbox on, zero telemetry). 2. Ask each model in a fresh session. 3. Swap the answers and ask for the strongest objection. 4. Verify the cited facts (Qt version, Omarchy scripts). 5. Write the ADR and leave the call to the user.

## Risks and guardrails

- Confident wrong claims: test every claim that decides the outcome. - No private data in the prompts.

## Effort

S.

## Proof to show when done

- Both first answers, both rebuttals, the verified facts, the decision record.

## Result (fill in after the run)

- After value:
- Real gain vs target:
- Why the gap:
- Review findings closed:
- Follow-ups:
