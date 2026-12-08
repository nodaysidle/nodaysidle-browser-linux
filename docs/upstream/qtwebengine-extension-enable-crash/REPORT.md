# Qt WebEngine: crash in QWebEngineExtensionManager::setExtensionEnabled called from installFinished

Draft for Qt's bug tracker (https://bugreports.qt.io, project QTBUG, component "WebEngine").
Not filed yet: filing needs the owner's Qt account.

## Summary

Calling `QWebEngineExtensionManager::setExtensionEnabled(info, true)` from a slot or QML
handler connected to `installFinished` crashes with SIGSEGV inside libQt6WebEngineCore. The
same call deferred through the event loop (`QTimer::singleShot(500, ...)`) returned normally
in our runs.

## Versions

- qt6-webengine 6.140.0-2, qt6-base 6.12.1-1, qt6-declarative 6.12.1-1 (Arch Linux `extra`,
  x86_64), Wayland session.
- Seen on 2026-12-08: eight crashes in about ten minutes, with a C++ and a QML reproducer and
  with an application embedding the same calls.

## Steps

1. `main.cpp` with `mini.pro` (QtQuick profile, C++ slot), or `mq.qml` with `mq.cpp` and
   `miniq.pro` (QML `Connections` on `profile.extensionManager`).
2. Run it with the path of the unpacked extension in `trivial/` (a Manifest V3 extension with
   only a name, a version and an action popup): `./mini persist ./trivial`, or
   `./miniq ./trivial ./mq.qml`.
3. Three seconds after start it calls `installExtension(path)`. In `installFinished` it calls
   `setExtensionEnabled(info, true)`.

## Result

The handler prints that the install finished (`error` empty, `isEnabled` false) and the
process dies in `setExtensionEnabled`; the line after the call is never printed.

- Signal 11, `SEGV_MAPERR`, fault address `0x27`.
- Top frame `libQt6WebEngineCore.so.6 + 0x6133a88`, in a function whose first instruction
  reads `0x28(%rdi)` with `%rdi = 0xffffffffffffffff`.
- Symbolised frames (full list in `stack-miniq.txt`):
  `QWebEngineExtensionManager::setExtensionEnabled` <- QML bound signal handler <-
  `QWebEngineExtensionManager::installFinished` <-
  `QtWebEngineCore::ExtensionManager::onExtensionInstalled`.
- The Arch package ships no debug symbols, so frames 0 to 5 are unnamed.

## Expected

`setExtensionEnabled` either works when called from `installFinished`, or the documentation
says it must not be called there. It should not crash.

## What avoids it here

`deferred-main.cpp` (Widgets profile; the enable call is delayed 500 ms after
`installFinished`) printed "enable returned" and did not crash. Inferred, not proven: the
trigger is re-entering the extension service while it is still finishing the install. Some
synchronous runs also survived, so timing plays a part.

## Files

`main.cpp`, `mini.pro`, `mq.qml`, `mq.cpp`, `miniq.pro`, `deferred-main.cpp`, `deferred.pro`,
`trivial/manifest.json`, `trivial/p.html`, `stack-miniq.txt`.
