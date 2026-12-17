#!/usr/bin/env bash
# Build and lint gates for release validation.
set -euo pipefail

# --perf also gates speed: the suggest and history benches in the checks (tests/perf.inc) and
# the second-launch handoff on a private seat (scripts/measure-handoff.sh). Limits are about
# twice the slowest of five runs on the owner's machine; see plans/delusional/05-be-empirical.md.
# It also gates the idle network (no socket while idle) and memory over closed windows.
perf=0
[ "${1:-}" = "--perf" ] && perf=1

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "${ROOT}"

# Build out of tree so the gate never dirties the repository. Each checkout (a worktree too)
# gets its own build folders: make goes by file times, so a folder shared by two trees can
# link objects compiled from the other one.
tree="$(printf '%s' "$ROOT" | md5sum | cut -c1-8)"
BUILD_DIR="${BUILD_DIR:-/tmp/nds-browser-validate-$tree}"
BUILD_DIR="$BUILD_DIR" ./bin/build

# The nodaysidle-browser command in front of the app: no Qt, same answers, safe handoff.
tests/launcher.sh "$BUILD_DIR"

# qmllint's "unqualified" warnings are context-property noise here (theme, backend,
# vault and importer are context properties), so only real findings gate.
lint_output="$(/usr/lib/qt6/bin/qmllint -I /usr/lib/qt6/qml src/*.qml 2>&1 || true)"
findings="$(printf '%s\n' "$lint_output" | grep -v '\[unqualified\]' | grep -E '^(Warning|Error)' || true)"
if [ -n "$findings" ]; then
    printf '%s\n' "$findings" >&2
    echo "qmllint: fix the findings above" >&2
    exit 1
fi
echo "qmllint: clean"

# Window-less checks: URL handling, history, the password clipboard, the ad blocker and
# WCAG contrast for every installed Omarchy theme plus the fixtures in tests/themes.
CHECKS_DIR="${CHECKS_DIR:-/tmp/nds-browser-checks-$tree}"
mkdir -p "$CHECKS_DIR"
(cd "$CHECKS_DIR" && qmake6 "${ROOT}/tests/checks.pro" >/dev/null && make -j"$(nproc)" >/dev/null)
# Core limit 1: a crashing check is not reported on the owner's desktop (see ui-browser.sh).
if [ "$perf" = 1 ]; then
    NDS_PERF_GATE=1 QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$CHECKS_DIR/nds-checks"
else
    QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$CHECKS_DIR/nds-checks"
fi

# QML components driven by key presses (QtQuickTest, part of qt6-declarative).
QMLTESTS_DIR="${QMLTESTS_DIR:-/tmp/nds-browser-qmltests-$tree}"
mkdir -p "$QMLTESTS_DIR"
(cd "$QMLTESTS_DIR" && qmake6 "${ROOT}/tests/qml/qmltests.pro" >/dev/null && make -j"$(nproc)" >/dev/null)
QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$QMLTESTS_DIR/nds-qmltests" -input "${ROOT}/tests/qml" -silent

if [ "$perf" = 1 ]; then
    # A second launch hands its pages to the running window: median under 25 ms (10.4 ms
    # measured), and every page arrives.
    export NDS_UI_SEAT=nds-perf-gate
    scripts/ui-seat.sh start >/dev/null
    trap 'scripts/ui-seat.sh stop >/dev/null 2>&1 || true' EXIT
    out="$(scripts/measure-handoff.sh "$BUILD_DIR/nodaysidle-browser-app" "${NDS_PERF_CLIENT:-$BUILD_DIR/nodaysidle-browser}" "$BUILD_DIR/perf-handoff" 20)"
    summary="$(printf '%s\n' "$out" | tail -1)"
    echo "perf handoff: $summary"
    median="$(printf '%s' "$summary" | sed -n 's/.*median_us=\([0-9]*\).*/\1/p')"
    arrived="$(printf '%s' "$summary" | sed -n 's/.*arrived=\([0-9]*\/[0-9]*\).*/\1/p')"
    if [ -z "$median" ] || [ "$median" -ge 25000 ] || [ "$arrived" != "20/20" ]; then
        echo "perf handoff: FAIL (limit: median under 25000 us, 20/20 arrived)" >&2
        exit 1
    fi
    # Zero telemetry: idle on a local page for 15 s, the browser opens no socket to anywhere.
    # The measure itself is checked first, with stand-in apps (a crash, a short connection).
    tests/idle-net.sh
    idle="$(scripts/measure-idle-net.sh "$BUILD_DIR/nodaysidle-browser-app" "$BUILD_DIR/perf-idle" 15)"
    echo "perf idle network: $(printf '%s\n' "$idle" | tail -1)"
    if ! printf '%s\n' "$idle" | tail -1 | grep -q ' remote_sockets=0$'; then
        printf '%s\n' "$idle" >&2
        echo "perf idle network: FAIL (a socket to a remote address while idle)" >&2
        exit 1
    fi
    # Memory: 80 windows opened and closed give back what they took (heap trim, plan 06).
    tests/window-soak.sh "$BUILD_DIR/nodaysidle-browser-app" "${NDS_PERF_CLIENT:-$BUILD_DIR/nodaysidle-browser}" "$BUILD_DIR/perf-soak"
    echo "perf: all gates passed"
fi
