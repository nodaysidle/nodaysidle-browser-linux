---
title: "A tab's address already shows the next site while the old page still runs, so login messages carry their own origin"
author: Nodaysidle
date: 2026-12-02
branch: master
cost: { minutes: 73, tokens: 794170 }
id: l-8f629eea
scope: repo
status: active
src: agent
touches:
  - src/vault.h
  - src/vault.cpp
  - src/login.js
  - src/Main.qml
  - src/theme.cpp
---

## Decided
- Each login message from the page script now names the document that sent it (its own `location.origin`), and the browser drops a fill or save request whose origin is not the site the tab shows. Reason: when QML starts a navigation (`view.url = …`, as a bookmark, the URL bar or history does), `WebEngineView.url` reports the destination at once, while the old page keeps running and sending messages until the new one commits. Looking up saved logins by the tab's address therefore handed the destination's password to the page still on screen.
- The fill script itself compares `location.origin` again before filling, because the tab can change between the request and the answer.
- A password is only filled into the field the person clicked or typed in, and only if that field can be seen (`seen()`): not transparent, inside the window, on top at its own centre. The looser `visible()` stays for detecting forms, so save detection and the "sign-in failed" check behave as before.
- A `submit` event is trusted even when a script called `requestSubmit()`, so save detection also needs a real key press or click in the last 5 s.
- Escape denies a pending permission prompt through a window shortcut that is enabled only when nothing else uses Escape (find, panels, account chooser, quit prompt, URL field). Two enabled shortcuts on one key cancel each other out in Qt, so it must never overlap the others.
- Keyboard and focus behaviour (Escape order, focus going back to the page, menus opened from the keyboard) is checked with real key presses in a private headless compositor, never on the owner's desktop. The page itself reports which keys it received and its own width and height, so an open bar or side panel shows up as a number, not a screenshot.
- Removing a bookmark from its own chip is done by one window-level function, with nothing after the call in the chip's code. The chip is destroyed as soon as the bookmark list changes, and the rest of its handler then fails silently.
- Text on a tinted state (hovered or selected row, active or pressed button, error card) uses its own ink tokens from the theme, not the plain-panel ones. Anything pressed uses the strong on-tint ink, so the coloured inks (muted, link, red) only have to clear the lighter row tints and keep more of their colour.

## Tried and ruled out
- Reproducing the pending-navigation leak by driving the app over the DevTools protocol (`Page.navigate`): a navigation started that way does not change `WebEngineView.url` until it commits, so the old and the fixed build behave the same. It only shows with a navigation started from QML; a 20-line `qml` file with a timer that sets `url` to a slow server proves it.
- Evaluating page script over DevTools while a cross-site load is pending: the command waits until the new page commits. Let the test page report its own field to the test server instead.
- One `wtype` call per key with no keyboard kept alive: the seat has no keyboard between calls, the app gets its keyboard and the key at the same moment and drops the key. Looked like "Escape breaks every later shortcut".
- `swaymsg seat seat0 cursor press ...` for clicks: the headless seat never gets a pointer, nothing happens. Mouse paths stay untested this way.
- A runtime dir under the session scratchpad: the path is too long for a socket (108 bytes), sway dies with "Unable to open wayland socket".
- Trusting a hidden text field to have lost focus: after its panel hides, it is still the window's focus item, only not visible. A "keep focus if a text field has it" rule has to check that the field is visible.
- Making every on-tint ink clear the strongest (pressed, 34%) tint: on mid-dark themes like gruvbox the link, red and muted inks all wash out to near-white and "Delete" no longer reads as red.

## Watch out
- QML `console.log` goes to the journal, not stderr, when stderr is not a terminal. Set `QT_FORCE_STDERR_LOGGING=1` to see it in a captured log.
- The app can be tested headless without touching the real profile or keyring: `QT_QPA_PLATFORM=offscreen`, `QTWEBENGINE_REMOTE_DEBUGGING=<port>`, scratch `HOME`, `XDG_DATA_HOME` and `TMPDIR` (the single-instance socket lives in the temp dir), and a stub `secret-tool` first on `PATH` that prints a 64-hex key for `lookup`. A vault file can be written by hand: `NDV1`, 12-byte IV, 16-byte tag, AES-256-GCM ciphertext of `{"logins":[{id,origin,user,pass,used}],"never":[]}` with `NDV1` as the authenticated data. `Input.dispatchMouseEvent` and `dispatchKeyEvent` produce trusted events.
- Password fill is only allowed on https or on `http://127.0.0.1` and `http://localhost`, which are two different origins and so make a ready cross-site pair for tests.
- A test instance that outlives its driver must be stopped by pid after checking `/proc/<pid>/exe`; matching by name would also hit the owner's running browser.

In the code: `src/login.js` (`send`, `seen`, `__ndFill`, `markGesture`), `src/Main.qml` (`loginMessage`, `pickAccount`, the last Escape `Shortcut`, `onLoadingChanged`), `src/vault.cpp` (`makeFillScript`, `Vault::sameOrigin`).
- Set `QT_FORCE_STDERR_LOGGING=1` on the test browser, or a QML `ReferenceError` like the one above is never seen.
- Geolocation is refused by the browser without a prompt; use `Notification.requestPermission()` to get a permission bar in a test.

In the code:
- `src/Main.qml`: `removeBookmarkWithUndo()`, `focusPage()`, `escapeTarget`, `handleEscape()`.
- Compositor: `WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 sway -c <conf>` with `XDG_RUNTIME_DIR` set to a fresh directory under `/run/user/<uid>/`; keep `wtype -s 100000000` running for the whole test; browser with `QT_QPA_PLATFORM=wayland` and `QTWEBENGINE_REMOTE_DEBUGGING=<port>`; screenshots with `grim`.
- The tint amounts are written twice: constants at the top of `src/theme.cpp` and the `Qt.alpha(theme.accent, ...)` values in the QML. A stronger tint in the QML without raising the constant silently breaks contrast.
- Check contrast against the real class, not a re-implementation: compile `src/theme.cpp` with a small main that prints each property for a theme directory, then compute ratios over all themes in `/usr/share/omarchy/themes` and `~/.config/omarchy/themes`.
