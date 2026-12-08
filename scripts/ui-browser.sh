#!/usr/bin/env bash
# Start a browser build on a ui-seat.sh seat, sealed off from the owner's session:
#   - an empty environment (env -i): no DISPLAY, no inherited D-Bus address;
#   - HOME and every XDG folder under <dir>, set on dbus-run-session itself, so anything the
#     private bus starts (keyring, AT-SPI) also lives under <dir>;
#   - a private session bus with a scratch keyring already unlocked, so the browser's
#     keyring lookups never open a password dialog, here or on the owner's desktop;
#   - WAYLAND_DISPLAY set to the seat's absolute socket.
#   - no core dump: a crash in a test is not reported to the owner's desktop.
# Never use the owner's bus, keyring or display in a test: a dialog from a test keyring lands
# on the owner's screen and invites the owner's password into a throwaway file.
#
#   scripts/ui-browser.sh <bin> <dir> [browser args...]
#     prints BROWSER_PID=... and DBUS_SESSION_BUS_ADDRESS=... (for AT-SPI tools), then returns;
#     the browser keeps running. Stop it with: kill <BROWSER_PID>. Its log is <dir>/app.log.
#   Extra environment for the browser (QTWEBENGINE_CHROMIUM_FLAGS,
#   QTWEBENGINE_REMOTE_DEBUGGING, QT_FORCE_STDERR_LOGGING) is passed through when set.
#
# NDS_UI_SEAT picks the seat, as in ui-seat.sh (it must be started first).
set -euo pipefail

bin="$(realpath "${1:?usage: $0 <bin> <dir> [args...]}")"
dir="${2:?usage: $0 <bin> <dir> [args...]}"
shift 2
seat_env="${XDG_RUNTIME_DIR:?}/${NDS_UI_SEAT:-nds-ui-seat}/env"
[ -f "$seat_env" ] || { echo "ui-browser: no seat; run scripts/ui-seat.sh start first" >&2; exit 1; }
display="$(sed -n 's/^WAYLAND_DISPLAY=//p' "$seat_env")"
[ -S "$display" ] || { echo "ui-browser: seat socket $display is gone" >&2; exit 1; }

mkdir -p "$dir"/{home,data,config,cache,state,run}
chmod 700 "$dir/run"
dir="$(realpath "$dir")"
rm -f "$dir/ready" "$dir/bus" "$dir/browser.pid"

pass=()
for v in QTWEBENGINE_CHROMIUM_FLAGS QTWEBENGINE_REMOTE_DEBUGGING QT_FORCE_STDERR_LOGGING; do
    [ -n "${!v:-}" ] && pass+=("$v=${!v}")
done

inner='
set -u
d=$1; shift; bin=$1; shift
echo "$DBUS_SESSION_BUS_ADDRESS" > "$d/bus"
# A scratch login keyring, unlocked with a throwaway password: lookups get an answer, no dialog.
printf scratch | gnome-keyring-daemon --login --components=secrets >/dev/null 2>&1
gnome-keyring-daemon --start --components=secrets >/dev/null 2>&1
/usr/lib/at-spi2-registryd --use-gnome-session >/dev/null 2>&1 &
sleep 1
echo $$ > "$d/browser.pid"
touch "$d/ready"
# A core limit of exactly 1 makes the kernel skip the core-dump pipe, so a test crash raises no
# "Process crashed" notification on the desktop of the owner. The signal still shows in the
# exit status and in app.log. (No apostrophe in this block: it sits inside single quotes.)
exec prlimit --core=1:1 -- "$bin" "$@"
'
env -i PATH=/usr/bin:/bin LANG=C.UTF-8 HOME="$dir/home" \
    XDG_DATA_HOME="$dir/data" XDG_CONFIG_HOME="$dir/config" XDG_CACHE_HOME="$dir/cache" \
    XDG_STATE_HOME="$dir/state" XDG_RUNTIME_DIR="$dir/run" \
    WAYLAND_DISPLAY="$display" QT_QPA_PLATFORM=wayland QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1 \
    "${pass[@]}" \
    setsid dbus-run-session -- bash -c "$inner" inner "$dir" "$bin" "$@" > "$dir/app.log" 2>&1 < /dev/null &

for _ in $(seq 100); do
    [ -f "$dir/ready" ] && break
    sleep 0.1
done
[ -f "$dir/ready" ] || { echo "ui-browser: did not start; see $dir/app.log" >&2; exit 1; }
pid="$(cat "$dir/browser.pid")"
# The keyring that answers must be the scratch one, never the owner's.
for k in $(pgrep -x gnome-keyring-d) $(pgrep -f '^/usr/bin/gnome-keyring-daemon'); do
    if tr '\0' '\n' < "/proc/$k/environ" 2>/dev/null | grep -qx "DBUS_SESSION_BUS_ADDRESS=$(cat "$dir/bus")"; then
        tr '\0' '\n' < "/proc/$k/environ" | grep -qx "HOME=$dir/home" \
            || { echo "ui-browser: keyring $k is not sealed; stopping" >&2; kill "$pid"; exit 1; }
    fi
done
printf 'BROWSER_PID=%s\nDBUS_SESSION_BUS_ADDRESS=%s\n' "$pid" "$(cat "$dir/bus")"
