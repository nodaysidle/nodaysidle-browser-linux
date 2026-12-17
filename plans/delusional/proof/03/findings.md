# Plan 03: findings of the different-family review

Reviewer: google/gemini-pro-latest (Google), through `opencode run`, in a `git archive` copy of
`7776c91`. The author of every reviewed commit is an Anthropic model, so the reviewer is a
different family. The prompt is in [reviewer-prompt.txt](reviewer-prompt.txt). The reviewer was
given the contract (`dev/contracts/F13.md`, `F14.md`), the `v0.6.0..7776c91` diff of the
feature files and the full current files. It was not given any summary by the author.

Scope: F13 (adblock: `src/adblock.*`, `src/adfilter.*`, `src/listupdater.*`) and F14
(notifications: `src/notifier.*`). Together that is 2,751 of the 4,742 changed `src/` lines and 5
of the 31 non-merge commits since v0.6.0.

| # | From | Severity (reviewer) | Finding | Verdict | Closed by | Test, fails on old code |
|---|---|---|---|---|---|---|
| 1 | [F14 pass 1](review-F14-pass1.txt) | bug | `Notifier::plainText` reads the whole title or body before cutting it. A page can pass a very long string, and every notification pays for all of it. | CONFIRMED (32M chars: 454 ms on the old code) | 9863164 | yes: "plainText stops early" (under 20 ms) and a 20,000-input equivalence check against the old algorithm ([notifier-old.txt](notifier-old.txt), [notifier-new.txt](notifier-new.txt)) |
| 2 | [F14 pass 2](review-F14-pass2.txt) #1 | bug | A page replaces a tagged notification, then closes the replacement before it is sent. The replaced one stays on the desktop. | CONFIRMED | 9863164 | yes: two "closed replacement" blocks (the replaced one shown, the replaced one still in flight) |
| 3 | [F14 pass 2](review-F14-pass2.txt) #2 | nit | The cut text is maxChars + 1 long, because of the ellipsis. | NOT A BUG: by design, pinned by the existing "cut with an ellipsis" check (`100 x 'a' + '…'`) | no change | n/a |
| 4 | [F13](review-F13.txt) #1 | bug | `Request::make` drops the `/` path when an address has a query and no path (`https://a.example?q=1`), so a `|https://a.example/?q=` rule does not match it. | CONFIRMED | 7f7ab12 | yes: 2 checks ([adpath-old.txt](adpath-old.txt), [adpath-new.txt](adpath-new.txt)) |
| 5 | [F13](review-F13.txt) #2 | bug | Two list rows with the same address: only one is fetched, and the other row shows "Not downloaded yet" forever. | CONFIRMED | 01d1c08 | yes: "list-twins" block ([listtwin-old.txt](listtwin-old.txt), [listtwin-new.txt](listtwin-new.txt)) |
| 6 | [F13](review-F13.txt) #3 | risk | Cross-origin reads of `ndhide://` could leak the hiding stylesheet. | NOT A BUG as described: no `<link>` to `ndhide://` is put in the page. The per-run token lives only in the isolated-world script (`src/Main.qml:60-80`), which reads the sheet with a synchronous request and sets `adoptedStyleSheets`. Known limit, recorded at F13 evaluation: the page can read `document.adoptedStyleSheets` if it looks for it. | no change | n/a |
| 7 | [F13](review-F13.txt) #4 | bug | `notAFilterList` refuses a real list whose first rule line has no dot (`&ad_channel=`, `-ad-manager/$~stylesheet`). | CONFIRMED | 5c1c8a4 | yes: 5 checks ([listcheck-old.txt](listcheck-old.txt), [listcheck-new.txt](listcheck-new.txt)) |

Totals: 7 findings; 5 confirmed and fixed, each with a test that fails on the old code; 1 nit kept
by design; 1 not a bug as described.

## Review of the fixes

The four fix commits went back to the same reviewer: see [review-fixes.txt](review-fixes.txt).

| # | Severity (reviewer) | Finding | Verdict | Closed by | Test, fails on old code |
|---|---|---|---|---|---|
| R1 | bug | The new `/` in `Request::make` changes opaque addresses (`about:blank`, `data:`). | NOT A BUG: `Request::make` returns before that line for any scheme other than http, https, ws and wss, and for an address with no host (`src/adfilter.cpp:95-99`). | no change | n/a |
| R2 | bug | A row that points at a twin keeps saying "Same address as …" after a list is turned off. | CONFIRMED, and wider: opening Settings (`refresh()`) dropped the twin note from a `sources.txt` row; turning off the row that fetched left the twin never fetched; turning on a second list at a fetched address fetched it again. | this plan's twin-row commit | yes: 5 checks ([listtwin2-old.txt](listtwin2-old.txt), [listtwin2-new.txt](listtwin2-new.txt)) |
| R3 | bug | An unnamed row has an empty name, so its twin is never marked. | NOT A BUG: every `sources.txt` row gets a name (`host + path`, or the first 60 characters of the line; `src/listupdater.cpp` `readSources`). | no change | n/a |
| R4 | risk | The speed check uses letters only; trailing spaces are still read one by one. | CONFIRMED as a gap in the test's claim, not a bug: only a visible character after the spaces decides the ellipsis, so the spaces must be read, and the output must not change. Added a check: 100 letters then 32M spaces give no ellipsis in under 200 ms. | same commit | the new check pins the speed; the old code reads the whole input too, so it is not a fix proof |

Totals, both rounds: 11 findings; 6 confirmed bugs fixed, each with a test that fails on the old
code; 1 test gap closed; 1 nit kept by design; 3 not bugs.
