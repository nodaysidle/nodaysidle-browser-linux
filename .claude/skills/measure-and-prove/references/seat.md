# Driving the real browser on a private seat

- Start a seat with `NDS_UI_SEAT=<name> scripts/ui-seat.sh start`; its env file is
  `$XDG_RUNTIME_DIR/<name>/env` (WAYLAND_DISPLAY, SWAYSOCK). Start sometimes fails with
  "sway did not come up": stop and retry up to three times.
- Every `wtype` and `grim` sets the seat's WAYLAND_DISPLAY in the same command. Keys sent
  without it reach the owner's desktop.
- Start the browser with `scripts/ui-browser.sh`: private bus, scratch keyring, scratch HOME.
  A test keyring's password dialog on the owner's screen once collected the owner's password.
- Headless sway (pixman) aborts with an assertion when many windows tile. Run
  `swaymsg layout tabbed` first.
- Ctrl+W on a window's last tab opens the start page; it never closes the window. Close
  windows with `swaymsg "[con_id=<id>] kill"`. Windows are all titled "nodaysidle", so pick
  them by con_id from `swaymsg -t get_tree`, not by title.
- Count tabs through DevTools page targets (`QTWEBENGINE_REMOTE_DEBUGGING`), not from
  screenshots.

Back to the [skill](../SKILL.md).
