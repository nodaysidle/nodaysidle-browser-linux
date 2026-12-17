# 08. let two different models decide on their own. then make them argue

Status: Skipped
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

## Result

Skipped on 2026-12-17. Neither question has a decision waiting: the owner dropped F17 (extensions) on 2026-12-16, and plan 04 Candidate B already settled how a second launch is handed over (a launcher without Qt, 10.4 ms), which takes the SingletonSocket question off the table. A two-model argument with no live decision produces an ADR nobody asked for. Only one other model family (Gemini Pro through opencode) worked on this machine, and it was busy as the reviewer for every other plan.

- Follow-ups: run this when the owner opens a real decision.
