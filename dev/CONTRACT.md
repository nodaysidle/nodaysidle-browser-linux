# Feature Contract: F04 — Settings store and per-site zoom

Feature: F04 — Settings store and per-site zoom
State: In progress
Code revision under evaluation: (set at evaluation)

Earlier contracts are in `dev/contracts/`.

## Behavior

1. A settings store (`Preferences`, `src/prefs.{h,cpp}`) keeps the browser's own choices in
   `~/.local/share/nodaysidle-browser/settings.json`, mode 0600, written atomically and
   debounced, and again at quit. A damaged file is set aside (`settings.json.corrupt-<time>`)
   and defaults are used. A file that exists but cannot be read is never saved over.
2. Zoom is remembered per host. Ctrl+=, Ctrl+- and Ctrl+0 change the zoom of every open tab
   on the same host and store it. A tab that loads a page on that host, now or after a
   restart, opens at the stored zoom. Ctrl+0 (100 %) removes the entry.
3. Zoom keys are lower-cased hosts of http and https pages only; the start page, `file:` and
   internal pages are never stored. Values are clamped to 25–500 % and rounded to whole
   percent. At most 500 hosts are kept; the least recently changed one goes first.

## Checks

| ID | Action | Expected observation | Evidence |
|---|---|---|---|
| C01 | `bash scripts/validate.sh` | exits 0; build, qmllint and checks pass | validate log |
| C02 | Check suite: set, read, clamp, round, reset, cap, non-web URLs, save and reload, 0600 mode, corrupt file set aside, unreadable file not overwritten | each is an explicit check that passes | `tests/checks.cpp`, validate log |
| C03 | Real build, scratch profile: `settings.json` holds a zoom of 1.5 for `127.0.0.1`; open a page there | the page loads with `devicePixelRatio` 1.5 (read over DevTools) and a page on another host with 1 | DevTools log |
| C04 | Same run: navigate the zoomed tab to another host, then back | zoom is 1 on the other host and 1.5 again on return | DevTools log |

## Repair Policy

At most two repair rounds before stopping for human review.
