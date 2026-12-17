#!/usr/bin/env bash
# Sockets the browser opens while it sits on a local page, on a private seat (ui-seat.sh;
# NDS_UI_SEAT picks it). Zero telemetry means none but its own local ones.
#   scripts/measure-idle-net.sh <app-bin> <dir> <seconds> [page]
# Starts <app-bin> sealed (scripts/ui-browser.sh) on [page] (a blank local page by default) and,
# for <seconds>, looks about 5 times a second at every TCP and UDP socket of the browser and the other
# processes of its session. A socket to an address that is not local counts once, whatever
# state it was seen in, so a connection that opens and closes within the wait counts too
# (one that lives less than about 0.2 s can still slip between two looks). A UDP socket that is
# only bound (no peer) is not a connection: it is listed apart, as udp_unbound.
# Prints the sockets, then "browser_pids=N samples=N udp_unbound=N remote_sockets=N".
# Exits 1, without that line, when the browser is gone before the end: a browser that crashed
# holds no socket, and that is not a pass.
set -uo pipefail
unset LC_ALL
export LC_NUMERIC=C
here="$(cd "$(dirname "$0")" && pwd)"
app="$(realpath "$1")"; dir="$2"; secs="$3"
rm -rf "$dir"; mkdir -p "$dir"; dir="$(realpath "$dir")"
page="${4:-$dir/idle.html}"
echo '<title>idle</title>' > "$dir/idle.html"
"$here/ui-browser.sh" "$app" "$dir" "$page" > "$dir/owner.env" || exit 1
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
sid="$(ps -o sid= -p "$pid" | tr -d ' ')"
[ -n "$sid" ] || { echo "measure-idle-net: the browser exited at start; see $dir/app.log" >&2; exit 1; }

alive() { [ -d "/proc/$1" ] && ! grep -q '^State:.*Z' "/proc/$1/status" 2>/dev/null; }
: > "$dir/seen.txt"
samples=0
maxpids=0
end=$((SECONDS + secs))
while [ "$SECONDS" -lt "$end" ]; do
    alive "$pid" || { echo "measure-idle-net: the browser exited during the wait; see $dir/app.log" >&2; exit 1; }
    pids="$(printf '%s\n' "$pid" $(pgrep -s "$sid" || true) | awk 'NF && !seen[$1]++')"
    n=$(printf '%s\n' "$pids" | wc -l); [ "$n" -gt "$maxpids" ] && maxpids=$n
    pat="$(printf 'pid=%s,|' $pids | sed 's/|$//')"
    ss -tunapH 2>/dev/null | grep -E "$pat" | grep -v LISTEN | awk '{print $1, $2, $5, $6}' >> "$dir/seen.txt"
    samples=$((samples + 1))
    sleep 0.1
done
alive "$pid" || { echo "measure-idle-net: the browser exited during the wait; see $dir/app.log" >&2; exit 1; }

# Fields: proto state local peer. One line per socket (proto, local, peer), first state seen.
awk '!seen[$1" "$3" "$4]++' "$dir/seen.txt" | grep -vE ' (127\.|\[::1\]|\[::ffff:127\.)[^ ]*$' > "$dir/sockets.txt"
grep -E '^udp .* [^ ]*:\*$' "$dir/sockets.txt" > "$dir/udp-unbound.txt" || true
grep -vE '^udp .* [^ ]*:\*$' "$dir/sockets.txt" > "$dir/remote.txt" || true
cat "$dir/remote.txt"
sed 's/^/unbound: /' "$dir/udp-unbound.txt"
echo "browser_pids=$maxpids samples=$samples udp_unbound=$(wc -l < "$dir/udp-unbound.txt") remote_sockets=$(wc -l < "$dir/remote.txt")"
