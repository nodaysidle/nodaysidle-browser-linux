#!/usr/bin/env bash
# Second-launch handoff latency, on a private seat (ui-seat.sh; NDS_UI_SEAT picks it).
#   scripts/measure-handoff.sh <owner-bin> <client-bin> <dir> <runs>
# Starts <owner-bin> sealed (scripts/ui-browser.sh) in <dir> and waits until it listens. Then
# times <runs> launches of <client-bin> in the same sealed environment, each with one local
# page to hand over, and counts the pages that reached the owner (DevTools target titles).
# Prints one line per run and a summary line: median, min and max in microseconds.
set -uo pipefail
unset LC_ALL
export LC_NUMERIC=C
here="$(cd "$(dirname "$0")" && pwd)"
owner="$(realpath "$1")"; client="$(realpath "$2")"; dir="$3"; n="$4"
rm -rf "$dir"; mkdir -p "$dir"; dir="$(realpath "$dir")"
echo '<title>start</title>' > "$dir/start.html"
port=$((20000 + RANDOM % 20000))
QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:$port "$here/ui-browser.sh" "$owner" "$dir" "$dir/start.html" > "$dir/owner.env" || exit 1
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
sock="$dir/run/nodaysidle-browser.sock"
for _ in $(seq 150); do [ -S "$sock" ] && break; sleep 0.1; done
[ -S "$sock" ] || { echo "owner never listened"; tail -20 "$dir/app.log"; exit 1; }
sleep 3
: > "$dir/times.txt"
for i in $(seq "$n"); do
  echo "<title>h$i</title>" > "$dir/h$i.html"
  t0=$EPOCHREALTIME
  env -i PATH=/usr/bin:/bin LANG=C.UTF-8 HOME="$dir/home" XDG_DATA_HOME="$dir/data" XDG_CONFIG_HOME="$dir/config" \
      XDG_CACHE_HOME="$dir/cache" XDG_STATE_HOME="$dir/state" XDG_RUNTIME_DIR="$dir/run" \
      WAYLAND_DISPLAY="$display" QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
      prlimit --core=1:1 -- "$client" "$dir/h$i.html" >> "$dir/client.log" 2>&1
  rc=$?
  t1=$EPOCHREALTIME
  us=$(( ${t1/./} - ${t0/./} ))
  echo "$us" >> "$dir/times.txt"
  echo "run $i rc=$rc us=$us"
  sleep 0.3
done
sleep 2
arrived=$(curl -s "http://127.0.0.1:$port/json" | grep -o '"title": *"h[0-9]*"' | sort -u | wc -l)
sort -n "$dir/times.txt" -o "$dir/times.txt"
echo "median_us=$(sed -n "$(( (n+1)/2 ))p" "$dir/times.txt") min_us=$(head -1 "$dir/times.txt") max_us=$(tail -1 "$dir/times.txt") arrived=$arrived/$n"
