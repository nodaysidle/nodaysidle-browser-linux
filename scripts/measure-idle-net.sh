#!/usr/bin/env bash
# Sockets the browser holds while it sits on a local page, on a private seat (ui-seat.sh;
# NDS_UI_SEAT picks it). Zero telemetry means none but its own local ones.
#   scripts/measure-idle-net.sh <app-bin> <dir> <seconds> [page]
# Starts <app-bin> sealed (scripts/ui-browser.sh) on [page] (a blank local page by default),
# waits <seconds>, then lists every TCP and UDP socket of the browser and its child processes
# that is not a listener and not to a local address. Prints them and "remote_sockets=N".
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
app="$(realpath "$1")"; dir="$2"; secs="$3"
rm -rf "$dir"; mkdir -p "$dir"; dir="$(realpath "$dir")"
page="${4:-$dir/idle.html}"
echo '<title>idle</title>' > "$dir/idle.html"
"$here/ui-browser.sh" "$app" "$dir" "$page" > "$dir/owner.env" || exit 1
pid=$(sed -n 's/^BROWSER_PID=//p' "$dir/owner.env")
trap 'kill "$pid" 2>/dev/null' EXIT
sleep "$secs"
pids="$pid $(pgrep -d ' ' -s "$(ps -o sid= -p "$pid" | tr -d ' ')" || true)"
pat="$(printf 'pid=%s,|' $pids | sed 's/|$//')"
ss -tunapH 2>/dev/null | grep -E "$pat" | grep -v LISTEN \
    | awk '{print $1, $2, $6}' | grep -vE ' (127\.|\[::1\]|\[::ffff:127\.)' > "$dir/remote.txt" || true
cat "$dir/remote.txt"
echo "browser_pids=$(echo $pids | wc -w) remote_sockets=$(wc -l < "$dir/remote.txt")"
