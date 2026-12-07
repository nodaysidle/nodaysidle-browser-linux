#!/usr/bin/env bash
# A private, invisible Wayland seat for driving the real browser in tests: a headless sway
# with its own socket, so nothing appears on (or takes keys from) the desktop you are using.
#
#   scripts/ui-seat.sh start     prints WAYLAND_DISPLAY=... and SWAYSOCK=... to export
#   scripts/ui-seat.sh stop
#
# NDS_UI_SEAT=<name> picks a separate seat, so two test runs never type into each other's
# windows (keys go to whichever window has focus).
#
# With the seat up, run the build with QT_QPA_PLATFORM=wayland and a scratch XDG_DATA_HOME,
# then:
#   keys:        wtype -s 600 -M ctrl -k k -m ctrl -s 600
#                (the pauses keep wtype's virtual keyboard alive long enough to be read)
#   screenshot:  grim -o HEADLESS-1 shot.png
#   controls:    QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1 on the browser, then AT-SPI (python gi
#                Atspi) finds and presses buttons by their accessible names
#   page state:  QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:<port> and the DevTools protocol
# Background tabs are frozen: read a tab's page state after switching to it.
set -euo pipefail

state="${XDG_RUNTIME_DIR:?}/${NDS_UI_SEAT:-nds-ui-seat}"

case "${1:-}" in
start)
    if [ -f "$state/pid" ] && kill -0 "$(cat "$state/pid")" 2>/dev/null; then
        cat "$state/env"
        exit 0
    fi
    mkdir -p "$state"
    printf 'output HEADLESS-1 resolution 1280x800\ndefault_border none\n' > "$state/sway.conf"
    before="$(ls "$XDG_RUNTIME_DIR" | grep -E '^wayland-[0-9]+$' | sort || true)"
    WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman WAYLAND_DISPLAY= \
        sway -c "$state/sway.conf" > "$state/sway.log" 2>&1 &
    echo $! > "$state/pid"
    for _ in $(seq 50); do
        display="$(comm -13 <(printf '%s\n' "$before") <(ls "$XDG_RUNTIME_DIR" | grep -E '^wayland-[0-9]+$' | sort) | head -1)"
        sock="$(ls "$XDG_RUNTIME_DIR"/sway-ipc.*."$(cat "$state/pid")".sock 2>/dev/null | head -1 || true)"
        if [ -n "$display" ] && [ -n "$sock" ]; then
            # Absolute, so a test that points XDG_RUNTIME_DIR elsewhere still finds the seat.
            printf 'WAYLAND_DISPLAY=%s\nSWAYSOCK=%s\n' "$XDG_RUNTIME_DIR/$display" "$sock" | tee "$state/env"
            exit 0
        fi
        sleep 0.1
    done
    echo "ui-seat: sway did not come up; see $state/sway.log" >&2
    exit 1
    ;;
stop)
    if [ -f "$state/pid" ]; then
        kill "$(cat "$state/pid")" 2>/dev/null || true
        rm -f "$state/pid" "$state/env"
    fi
    ;;
*)
    echo "usage: $0 start|stop" >&2
    exit 2
    ;;
esac
