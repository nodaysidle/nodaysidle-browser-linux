#!/usr/bin/env bash
# Memory of the browser process over windows opened and closed (scripts/measure-soak.sh with
# NDS_SOAK_WINDOWS=1, 16 rounds of 5 windows) on the current seat (NDS_UI_SEAT).
#   tests/window-soak.sh <app-bin> <client-bin> <dir>
# Warm-up ends by round 6. Fails when the median browser RSS of rounds 14-16 is more than 60 MB
# (1.5 MB per window) above that of rounds 6-8. Before the heap trim in src/windows.cpp the
# browser grew about 24 MB per round after warm-up; with it the line is flat
# (plans/delusional/proof/06).
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(NDS_SOAK_WINDOWS=1 "$here/../scripts/measure-soak.sh" "$1" "$2" "$3" 16 5)" || {
    printf '%s\n' "$out" >&2
    echo "window soak: FAIL (the soak did not finish)" >&2
    exit 1
}
printf '%s\n' "$out" > "$3/soak.csv"
median() { sort -n | awk '{v[NR] = $1} END {print v[int((NR + 1) / 2)]}'; }
rows() { printf '%s\n' "$out" | awk -F, -v a="$1" -v b="$2" 'NR > 1 && $1 >= a && $1 <= b {print $4}'; }
bad="$(printf '%s\n' "$out" | awk -F, 'NR > 1 && $1 > 0 && ($2 != 6 || $3 != 1)' | head -1)"
early="$(rows 6 8 | median)"
late="$(rows 14 16 | median)"
growth=$((late - early))
echo "window soak: rounds 6-8 ${early} KB, rounds 14-16 ${late} KB, growth ${growth} KB"
if [ -n "$bad" ]; then
    echo "window soak: FAIL (a round did not open 5 windows and close them again: $bad)" >&2
    exit 1
fi
if [ "$growth" -gt 60000 ]; then
    echo "window soak: FAIL (limit: 60000 KB growth)" >&2
    exit 1
fi
