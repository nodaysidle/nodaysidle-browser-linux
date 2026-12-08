# AGENTS.md — nodaysidle-browser-linux

- Never add a library dependency (`QT +=` or `LIBS` in `nodaysidle-browser.pro`, `depends` in `pkgbuild/PKGBUILD`) without explicit user permission.
- Verify: `bash scripts/validate.sh` (out-of-tree build, qmllint, the window-less checks in `tests/checks.cpp` and the QML tests in `tests/qml/`); it must exit 0. UI checks run on a private headless seat (`scripts/ui-seat.sh`), never on the owner's desktop: every `wtype`/`grim` sets that seat's absolute `WAYLAND_DISPLAY` in the same command. Start every test browser with `scripts/ui-browser.sh`: it seals it off from the owner's D-Bus, keyring and display. A test keyring's password dialog on the owner's screen once collected the owner's real password.
- Never pass `--no-sandbox` to QtWebEngine; the renderer sandbox stays on. Zero telemetry: no tracking, analytics beacons or remote logging.
