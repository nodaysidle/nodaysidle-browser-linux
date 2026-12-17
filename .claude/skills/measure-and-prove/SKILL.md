---
name: measure-and-prove
description: Use in nodaysidle-browser-linux when a change claims to be faster, leaner or fixed, or adds a test, a perf gate or a memory soak: how to measure it, prove the test fails on the old code, drive the real browser on a private seat and get a different model to review it.
---

# Measure and prove

Lessons from the delusional-prompts run of 2026-12-17 (`plans/delusional/`). Each rule here
cost a failed run once. The detail is in the reference files.

1. **Pin the input before you trust a number.** The suggest bench moved from 38 to 125 us with
   no code change, because earlier checks left data in the shared Backend. Benches build their
   own fixture from a fixed seed and print its hash. → [gates](references/gates.md)
2. **A gate is real only when a seeded fault fails it.** Every gate in `validate.sh --perf`
   was run once with a sleep or a bad page put in, and the output was saved. → [gates](references/gates.md)
3. **A test counts only if it fails on the old code.** Revert only the fix's `src/` hunks in a
   scratch copy, keep today's tests, and save the FAIL lines. Two of plan 09's tests passed on
   the old code and were dropped. → [old code](references/old-code.md)
4. **Real browser work runs on a private seat, never the owner's desktop.** Headless sway
   crashes when many windows tile, and Ctrl+W never closes a window's last tab.
   → [seat](references/seat.md)
5. **RSS growth is not a leak until you split in-use from free heap.** 100 windows grew the
   browser by 1.2 GB that glibc held, not lost. → [memory](references/memory.md)
6. **Another model family reviews, and each finding is checked against evidence.** Of 16
   findings on plans 01, 02, 05, 06, 07 and 09, 9 led to a fix. → [review](references/review.md)
7. **Report the real gain.** "3.8x, not 100x" is the result; write it as measured.

Verify with `bash scripts/validate.sh` (and `--perf` for speed, network and memory gates).
