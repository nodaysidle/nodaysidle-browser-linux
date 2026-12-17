# Memory soaks

- `scripts/measure-soak.sh <app> <client> <dir> <rounds> <tabs>` prints one CSV row per round;
  `NDS_SOAK_WINDOWS=1` opens windows instead of tabs.
- 1,000 tabs opened and closed: flat (+7 KB per round). 100 windows: +24 MB per round.
- Before calling it a leak, split the heap: a scratch build that prints `mallinfo2()` in-use
  and free bytes after each close showed in-use heap flat (about 0.4 MB per window) while free
  heap grew 245 → 858 MB. glibc kept the closed windows' heap resident.
- The fix is `malloc_trim(0)` once, 1 s after a burst of closes (`Windows::m_trimTimer`),
  under `__GLIBC__`. Growth fell from +24.1 to -1.0 MB per round.
- LSan over the window-less checks found no product leaks; it cannot see this kind of growth.

Back to the [skill](../SKILL.md).
