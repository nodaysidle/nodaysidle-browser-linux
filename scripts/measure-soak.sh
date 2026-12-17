#!/usr/bin/env bash
# Memory over many opened and closed tabs, on a private seat (ui-seat.sh; NDS_UI_SEAT picks it).
#   scripts/measure-soak.sh <app-bin> <client-bin> <dir> <rounds> <tabs>
# Starts <app-bin> sealed (scripts/ui-browser.sh) on a local page. Each round hands <tabs> local
# pages to it through <client-bin> (the second-launch handoff, so each opens a tab), waits for
# them, closes them again with Ctrl+W typed on the seat, waits 3 s, and prints one CSV row
# (tests/window-soak.sh judges the window form in validate.sh --perf):
#   round,tabs_peak,tabs_open,browser_rss_kb,session_rss_kb,browser_anon_kb
# tabs_peak and tabs_open count page targets (DevTools) with the round's tabs open and after
# they were closed: <tabs>+1 and 1 in a round that did what it says.
# NDS_SOAK_WINDOWS=1 opens each page in a new window (--new-window) instead and closes the
# windows through the seat's sway (swaymsg kill on every window but the first one), since
# Ctrl+W on a window's last tab opens the start page rather than closing the window.
# browser_rss_kb is the browser process VmRSS alone, session_rss_kb every process of its session
# (renderers, GPU and utility processes, the private bus and keyring), and browser_anon_kb is
# RssAnon + RssShmem + VmSwap of the browser process (invariant to file-cache eviction and swap).
set -uo pipefail
unset LC_ALL
export LC_NUMERIC=C
here="$(cd "$(dirname "$0")" && pwd)"
app="$(realpath "$1")"; client="$(realpath "$2")"; dir="$3"; rounds="$4"; tabs="$5"
rm -rf "$dir"; mkdir -p "$dir"; dir="$(realpath "$dir")"
echo '<title>start</title>' > "$dir/start.html"
for i in $(seq "$tabs"); do
    printf '<title>s%s</title><body><h1>page %s</h1><p>%s</p></body>\n' "$i" "$i" "$(head -c 20000 /dev/zero | tr '\0' x)" > "$dir/s$i.html"
done
port=$((20000 + RANDOM % 20000))
QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:$port "$here/ui-browser.sh" "$app" "$dir" "$dir/start.html" > "$dir/owner.env" || exit 1
pid=$(sed -n 's/^BROWSER_PID=//p' "$dir/owner.env")
stop_browser() {
    [ -n "${pid:-}" ] || return 0
    kill "$pid" 2>/dev/null || true
    for _ in $(seq 50); do
        kill -0 "$pid" 2>/dev/null || return 0
        sleep 0.1
    done
    kill -9 "$pid" 2>/dev/null || true
    for _ in $(seq 20); do
        kill -0 "$pid" 2>/dev/null || return 0
        sleep 0.1
    done
}
trap stop_browser EXIT
display="$(sed -n 's/^WAYLAND_DISPLAY=//p' "$XDG_RUNTIME_DIR/${NDS_UI_SEAT:-nds-ui-seat}/env")"
swaysock="$(sed -n 's/^SWAYSOCK=//p' "$XDG_RUNTIME_DIR/${NDS_UI_SEAT:-nds-ui-seat}/env")"
sock="$dir/run/nodaysidle-browser.sock"
for _ in $(seq 150); do [ -S "$sock" ] && break; sleep 0.1; done
[ -S "$sock" ] || { echo "the browser never listened" >&2; tail -20 "$dir/app.log" >&2; exit 1; }
sleep 3
# Tabbed, so every window keeps the full output size: headless sway with the pixman renderer
# aborts (wlr_render_pass_add_texture) when it tiles several windows into shrinking columns.
views() { SWAYSOCK="$swaysock" swaymsg -t get_tree | jq -r '.. | objects | select(.pid? != null and .type == "con") | .id'; }
if [ -n "${NDS_SOAK_WINDOWS:-}" ]; then
    SWAYSOCK="$swaysock" swaymsg -q layout tabbed
    first="$(views)"
    [ "$(printf '%s\n' "$first" | grep -c .)" = 1 ] || { echo "expected one browser window, got: $first" >&2; exit 1; }
fi
sid="$(ps -o sid= -p "$pid" | tr -d ' ')"

pages() { curl -s "http://127.0.0.1:$port/json" | grep -c '"type": *"page"'; }
rss() { awk '/^VmRSS:/ {print $2}' "/proc/$1/status" 2>/dev/null || echo 0; }
anon_mem() { awk '/^(RssAnon|RssShmem|VmSwap):/ {t += $2} END {print t + 0}' "/proc/$1/status" 2>/dev/null || echo 0; }
session_rss() { local t=0 p; for p in $(pgrep -s "$sid"); do t=$((t + $(rss "$p"))); done; echo "$t"; }

echo "round,tabs_peak,tabs_open,browser_rss_kb,session_rss_kb,browser_anon_kb"
echo "0,$(pages),$(pages),$(rss "$pid"),$(session_rss),$(anon_mem "$pid")"
for r in $(seq "$rounds"); do
    kill -0 "$pid" 2>/dev/null || { echo "the browser exited in round $r; see $dir/app.log" >&2; exit 1; }
    for i in $(seq "$tabs"); do
        env -i PATH=/usr/bin:/bin LANG=C.UTF-8 HOME="$dir/home" XDG_DATA_HOME="$dir/data" XDG_CONFIG_HOME="$dir/config" \
            XDG_CACHE_HOME="$dir/cache" XDG_STATE_HOME="$dir/state" XDG_RUNTIME_DIR="$dir/run" \
            WAYLAND_DISPLAY="$display" QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
            prlimit --core=1:1 -- "$client" ${NDS_SOAK_WINDOWS:+--new-window} "$dir/s$i.html" >> "$dir/client.log" 2>&1
    done
    for _ in $(seq 50); do [ "$(pages)" -ge $((tabs + 1)) ] && break; sleep 0.2; done
    sleep 1
    peak=$(pages)
    if [ -n "${NDS_SOAK_WINDOWS:-}" ]; then
        for id in $(views); do
            [ "$id" = "$first" ] && continue
            SWAYSOCK="$swaysock" swaymsg -q "[con_id=$id] kill"
            sleep 0.4
        done
    else
        for i in $(seq "$tabs"); do
            WAYLAND_DISPLAY="$display" wtype -s 60 -M ctrl -k w -m ctrl -s 60
            sleep 0.15
        done
    fi
    for _ in $(seq 50); do [ "$(pages)" -le 1 ] && break; sleep 0.2; done
    sleep 3
    echo "$r,$peak,$(pages),$(rss "$pid"),$(session_rss),$(anon_mem "$pid")"
done
