#!/usr/bin/env bash
# The nodaysidle-browser command, as built: it must stay free of Qt (that is what makes a
# second launch hand over in milliseconds), answer like the app, never hand a private or
# unusual launch to the running window, and run the app in its own process otherwise.
#   tests/launcher.sh <build folder>     (run by scripts/validate.sh)
# Needs python3 for a stand-in window. Starts no browser: the app here is a shell script.
set -euo pipefail

build="$(realpath "${1:?usage: $0 <build folder>}")"
launcher="$build/nodaysidle-browser"
app="$build/nodaysidle-browser-app"
fail() { echo "launcher: $*" >&2; exit 1; }
passed=0
ok() { passed=$((passed + 1)); }

needed="$(readelf -d "$launcher" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')"
case " $needed" in *" libQt"*) fail "links Qt, so every launch loads it: $needed" ;; esac
[ -n "$needed" ] || fail "readelf found no libraries in $launcher"
ok
[ -x "$app" ] || fail "no nodaysidle-browser-app next to $launcher"

# The launcher links with the Makefile's LFLAGS, so makepkg's -z relro -z now reach it as they
# reach the app (a link line fixed when qmake ran would drop them).
if [ -f "$build/Makefile" ]; then
  link="$(make -n -B -C "$build" nodaysidle-browser LFLAGS=-Wl,--nds-lflags-marker 2>&1)" || fail "make -n: $link"
  case "$link" in *--nds-lflags-marker*) ;; *) fail "the launcher ignores LFLAGS, so makepkg's RELRO/BIND_NOW miss it" ;; esac
  ok
fi
ok
[ "$("$launcher" --version)" = "$(prlimit --core=1:1 -- "$app" --version)" ] || fail "--version differs from the app's"
ok
diff <("$launcher" --help) <(prlimit --core=1:1 -- "$app" --help) >/dev/null || fail "--help differs from the app's"
ok

scratch="$(mktemp -d)"
listener=""
cleanup() { [ -n "$listener" ] && kill "$listener" 2>/dev/null; rm -rf "$scratch"; }
trap cleanup EXIT
mkdir -m 700 "$scratch/run"
mkdir -p "$scratch/usr/bin" "$scratch/usr/lib/nodaysidle-browser" "$scratch/build"
cp "$launcher" "$scratch/usr/bin/nodaysidle-browser"
cp "$launcher" "$scratch/build/nodaysidle-browser"
fake='#!/bin/sh
echo "pid=$$"
for a in "$@"; do echo "arg=$a"; done
'
printf '%s' "$fake" > "$scratch/usr/lib/nodaysidle-browser/nodaysidle-browser-app"
printf '%s' "${fake/pid=/sibling pid=}" > "$scratch/build/nodaysidle-browser-app"
chmod +x "$scratch/usr/lib/nodaysidle-browser/nodaysidle-browser-app" "$scratch/build/nodaysidle-browser-app"

# Runs a launcher copy from a shell that prints its own PID first: exec keeps the PID.
run() {
    local bin="$1"; shift
    XDG_RUNTIME_DIR="$scratch/run" HOME="$scratch" sh -c 'echo "shell=$$"; exec "$0" "$@"' "$bin" "$@"
}
expect_app() {
    local what="$1" out; shift
    out="$(run "$@")"
    local shell_pid app_pid
    shell_pid="$(sed -n 's/^shell=//p' <<<"$out")"
    app_pid="$(sed -n 's/^\(sibling \)\{0,1\}pid=//p' <<<"$out")"
    [ -n "$app_pid" ] || fail "$what: the app did not run: $out"
    [ "$shell_pid" = "$app_pid" ] || fail "$what: the app ran in another process ($shell_pid, $app_pid)"
    printf '%s\n' "$out"
}

# No window listening: the installed layout finds ../lib/nodaysidle-browser/, keeps the PID and
# passes every argument through untouched.
out="$(expect_app "no window" "$scratch/usr/bin/nodaysidle-browser" a.example "two words" --new-window)"
[ "$(grep '^arg=' <<<"$out")" = "$(printf 'arg=a.example\narg=two words\narg=--new-window')" ] || fail "arguments changed: $out"
ok
# A build folder: the app next to the launcher.
out="$(expect_app "build folder" "$scratch/build/nodaysidle-browser" x)"
grep -q '^sibling pid=' <<<"$out" || fail "the app next to the launcher was not the one run: $out"
ok

# A stand-in window: greets with protocol 2 and records what it receives, one file per launch.
python3 -I - "$scratch/run/nodaysidle-browser.sock" "$scratch/got" <<'PY' &
import os, socket, sys
path, prefix = sys.argv[1], sys.argv[2]
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.bind(path)
s.listen(8)
n = 0
while True:
    c, _ = s.accept()
    c.sendall(b"nodaysidle 2\n")
    data = b""
    while True:
        chunk = c.recv(65536)
        if not chunk:
            break
        data += chunk
    c.close()
    n += 1
    with open(f"{prefix}.{n}.tmp", "wb") as f:
        f.write(data)
    os.rename(f"{prefix}.{n}.tmp", f"{prefix}.{n}")
PY
listener=$!
for _ in $(seq 50); do [ -S "$scratch/run/nodaysidle-browser.sock" ] && break; sleep 0.1; done
[ -S "$scratch/run/nodaysidle-browser.sock" ] || fail "the stand-in window did not listen"

received() {
    for _ in $(seq 50); do [ -f "$scratch/got.$1" ] && break; sleep 0.05; done
    [ -f "$scratch/got.$1" ] || fail "the window received nothing for launch $1"
    cat "$scratch/got.$1"
}

# A plain launch is handed over: the app never runs, the window gets the lines.
mkdir -p "$scratch/cwd"; touch "$scratch/cwd/page.html"
out="$(cd "$scratch/cwd" && run "$scratch/usr/bin/nodaysidle-browser" https://a.example/ ./page.html "two words")"
grep -q 'pid=' <<<"$out" && fail "a plain launch ran the app instead of handing over: $out"
[ "$(received 1)" = "$(printf 'https://a.example/\n%s/cwd/page.html\ntwo words' "$scratch")" ] || fail "handed over: $(received 1)"
ok
out="$(run "$scratch/usr/bin/nodaysidle-browser" --new-window)"
[ "$(received 2 | od -c | head -1)" = "$(printf 'nodaysidle:new-window\n\n' | od -c | head -1)" ] || fail "--new-window: $(received 2 | od -c)"
ok

out="$(run "$scratch/usr/bin/nodaysidle-browser" '--app=https://example.test/a?b=1&c=2')"
[ "$(received 3)" = "$(printf 'nodaysidle:app-window\nhttps://example.test/a?b=1&c=2')" ] || fail "app handoff"
ok

# Never handed over, even with a window listening: a private launch (it must not reach the
# normal profile), and an unknown flag (a Qt option may take the next word as its value).
for args in "--private https://a.example/" "--incognito" "--private-window x" "-platform xcb" "--enable-features=X y"; do
    # shellcheck disable=SC2086
    expect_app "$args" "$scratch/usr/bin/nodaysidle-browser" $args >/dev/null
    ok
done
[ ! -e "$scratch/got.4" ] || fail "a private or flagged launch reached the window: $(cat "$scratch/got.4")"
ok

# A runtime folder others can read: the launcher does not trust the socket in it.
chmod 755 "$scratch/run"
expect_app "0755 runtime folder" "$scratch/usr/bin/nodaysidle-browser" https://a.example/ >/dev/null
[ ! -e "$scratch/got.4" ] || fail "handed over through a 0755 runtime folder"
ok

echo "launcher: $passed passed"
