#!/usr/bin/env bash
# Build and lint gates for release validation.
set -euo pipefail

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
QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$CHECKS_DIR/nds-checks"

# QML components driven by key presses (QtQuickTest, part of qt6-declarative).
QMLTESTS_DIR="${QMLTESTS_DIR:-/tmp/nds-browser-qmltests-$tree}"
mkdir -p "$QMLTESTS_DIR"
(cd "$QMLTESTS_DIR" && qmake6 "${ROOT}/tests/qml/qmltests.pro" >/dev/null && make -j"$(nproc)" >/dev/null)
QT_QPA_PLATFORM=offscreen prlimit --core=1:1 -- "$QMLTESTS_DIR/nds-qmltests" -input "${ROOT}/tests/qml" -silent
