---
title: "Link hints commit on key release, and the page sees the click before the overlay goes"
author: Nodaysidle
date: 2026-12-07
branch: f09-repair1
cost: { minutes: 15, tokens: 1696 }
id: l-9b2d2106
scope: repo
status: active
src: agent
touches:
  - src/hints.js
  - src/Main.qml
  - src/backend.cpp
---

## Decided
- A link hint is chosen on the key press and committed on the release of every key pressed on hintKeyCatcher (`hintsHeld`), with a 500 ms fallback (`hintReleaseTimer`). The click must come after the release: `Backend::clickAt`'s press hands Qt focus to the page's input item (the delegate takes focus on press), so if the click came first, the label letter's keyup would reach the page. Escape and the F of a cancelling Alt+F are pressed through a Shortcut that the catcher never sees, so `closeHints(true, key)` adds them to `hintsHeld` itself.
- The overlay is cleared by hints.js after the page has seen the trusted click (a capture `click` listener on the element's window, or 1 s), not by QML after clickAt. runJavaScript and the input events go over different IPC channels, so a QML `clear()` sent after clickAt can still remove the host first, and a page that watches for the removal can swap the target before the click lands (the `/hostile?swap` fixture did exactly that).
- A page that removes the host gets it back once; the second removal cancels hints, and hints.js tells QML on the vault-nonce console channel (`{t:'hints', seq}`, handled at the top of `loginMessage`), so the keyboard goes back at once.
- `clickAt` returns "clicked" / "refused" / "noinput". Only "noinput" may fall back to a script click. A covered, out-of-view or gone target is refused with a toast and never script-clicked.

## Tried and ruled out
- Re-grabbing the catcher's focus right after clickAt: the page gets a blur right after the click, which closes `<select>` popups and menus that close on blur.
- Turning `activeFocusOnPress` off on the view during clickAt: the delegate then likely ignores the press while the view is unfocused (not tested, rejected after advisor review).
- Measuring C09 with the seat's output at scale 1.3: web content never paints there. The evaluator's "130%" is page zoom (Ctrl+= three times).

## Watch out
- On the headless seat, from the Alt+F key event to the first screenshot that shows badges takes about 700 ms even for 10 links (the render and capture pipeline). For the 5000-link page at 130% it takes about 1.08 s on both 0a736d4 and the repair, so compare builds on one seat rather than against a fixed number. The page's own MutationObserver sees the host about 60 to 75 ms after the key.
- A fixture page whose trap fires on a timer must fire after Alt+F, not before (`?d=10500` with an 8 s launch wait). If it fires before, the decoy is simply labelled and clicked, which proves nothing.

In the code: src/hints.js (`choose`/`commit`/`clearAfterClick`/`onHostMutation`/`hitsAt`), src/Main.qml (`handleHintResult`, `commitHint`, `finishHint`, `closeHints`, `drainThenFocusPage`, hintKeyCatcher `Keys.onReleased`), `Backend::clickAt`.
