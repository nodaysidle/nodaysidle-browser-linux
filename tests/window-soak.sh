#!/usr/bin/env bash
# Memory of the browser process over windows opened and closed (scripts/measure-soak.sh with
# NDS_SOAK_WINDOWS=1, 12 rounds of 5 windows) on the current seat (NDS_UI_SEAT).
#   tests/window-soak.sh <app-bin> <client-bin> <dir>
# Fails when the median browser RSS of rounds 10-12 is more than 100 MB above that of rounds
# 4-6, the first ones after warm-up. Before the heap trim in src/windows.cpp it grew about
# 430 MB over those rounds; with it about 40 MB (plans/delusional/proof/06).
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(NDS_SOAK_WINDOWS=1 "$here/../scripts/measure-soak.sh" "$1" "$2" "$3" 12 5)" || {
    printf '%s\n' "$out" >&2
    echo "window soak: FAIL (the soak did not finish)" >&2
    exit 1
}
printf '%s\n' "$out" > "$3/soak.csv"
median() { sort -n | awk '{v[NR] = $1} END {print v[int((NR + 1) / 2)]}'; }
rows() { printf '%s\n' "$out" | awk -F, -v a="$1" -v b="$2" 'NR > 1 && $1 >= a && $1 <= b {print $4}'; }
bad="$(printf '%s\n' "$out" | awk -F, 'NR > 1 && $1 > 0 && ($2 != 6 || $3 != 1)' | head -1)"
early="$(rows 4 6 | median)"
late="$(rows 10 12 | median)"
growth=$((late - early))
echo "window soak: rounds 4-6 ${early} KB, rounds 10-12 ${late} KB, growth ${growth} KB"
if [ -n "$bad" ]; then
    echo "window soak: FAIL (a round did not open 5 windows and close them again: $bad)" >&2
    exit 1
fi
if [ "$growth" -gt 100000 ]; then
    echo "window soak: FAIL (limit: 100000 KB growth)" >&2
    exit 1
fi
