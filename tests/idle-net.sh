#!/usr/bin/env bash
# Checks scripts/measure-idle-net.sh against small stand-in apps on a private seat, so the idle
# network gate of validate.sh --perf cannot pass a broken browser or miss a short connection.
#   tests/idle-net.sh            (NDS_IDLE_NET_SCRIPT picks another copy of the script)
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
script="${NDS_IDLE_NET_SCRIPT:-$ROOT/scripts/measure-idle-net.sh}"
work="$(mktemp -d "${TMPDIR:-/tmp}/nds-idle-net.XXXXXX")"
export NDS_UI_SEAT=nds-idle-net-test
"$ROOT/scripts/ui-seat.sh" start >/dev/null || { echo "idle-net: no seat" >&2; exit 1; }
server=""
cleanup() {
    [ -n "$server" ] && kill "$server" 2>/dev/null
    "$ROOT/scripts/ui-seat.sh" stop >/dev/null 2>&1
    rm -rf "$work"
}
trap cleanup EXIT

passed=0; failed=0
ok() { echo "ok   $1"; passed=$((passed + 1)); }
bad() { echo "FAIL $1" >&2; failed=$((failed + 1)); }

# Stand-ins, each started the way the browser is (ui-browser.sh, a sealed session).
printf '#!/bin/sh\nexec sleep 600\n' > "$work/quiet"
printf '#!/bin/sh\nsleep 1\nkill -SEGV $$\n' > "$work/crash"
cat > "$work/udp" <<'EOF'
#!/usr/bin/python3
import socket, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("0.0.0.0", 0))
time.sleep(600)
EOF
chmod +x "$work/quiet" "$work/crash" "$work/udp"

run() {  # name app seconds -> output in $work/<name>.out, exit code in $work/<name>.code
    "$script" "$2" "$work/$1.d" "$3" > "$work/$1.out" 2>&1
    echo $? > "$work/$1.code"
}
last() { tail -1 "$work/$1.out"; }

run quiet "$work/quiet" 3
if [ "$(cat "$work/quiet.code")" = 0 ] && last quiet | grep -q ' remote_sockets=0$'; then
    ok "an app with no socket: exit 0, remote_sockets=0"
else bad "an app with no socket: $(last quiet)"; fi

run crash "$work/crash" 4
if [ "$(cat "$work/crash.code")" != 0 ] && ! last crash | grep -q 'remote_sockets='; then
    ok "an app that crashes during the wait fails the measure"
else bad "an app that crashes during the wait passed: $(last crash)"; fi

run udp "$work/udp" 3
if [ "$(cat "$work/udp.code")" = 0 ] && last udp | grep -q ' udp_unbound=1 remote_sockets=0$'; then
    ok "a UDP socket that is only bound is listed apart, not counted as remote"
else bad "a bound UDP socket: $(last udp)"; fi

# A connection to a local address that is not loopback, open about 1 s and closed 2 s before
# the end of the wait: no socket is left at the end, but it was made.
ip="$(ip -4 -o addr show scope global 2>/dev/null | awk '{sub("/.*", "", $4); print $4; exit}')"
if [ -z "$ip" ]; then
    echo "skip a short connection: no address other than loopback"
else
    port=$((20000 + RANDOM % 20000))
    python3 - "$ip" "$port" <<'EOF' &
import socket, sys, time
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind((sys.argv[1], int(sys.argv[2]))); srv.listen(4)
while True:
    c, _ = srv.accept(); time.sleep(1); c.close()
EOF
    server=$!
    cat > "$work/short" <<EOF
#!/usr/bin/python3
import socket, time
time.sleep(1)
c = socket.create_connection(("$ip", $port))
c.recv(1)
c.close()
time.sleep(600)
EOF
    chmod +x "$work/short"
    run short "$work/short" 5
    if [ "$(cat "$work/short.code")" = 0 ] && last short | grep -qE ' remote_sockets=[1-9][0-9]*$'; then
        ok "a connection that closed before the end of the wait is counted"
    else bad "a short connection was missed: $(last short)"; fi
fi

echo "idle-net: $passed passed, $failed failed"
[ "$failed" = 0 ]
