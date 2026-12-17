#!/usr/bin/env bash
# Memory of the browser process over windows opened and closed (scripts/measure-soak.sh with
# NDS_SOAK_WINDOWS=1, 18 rounds of 5 windows) on the current seat (NDS_UI_SEAT).
#   tests/window-soak.sh <app-bin> <client-bin> <dir>
# Measures browser_anon_kb (RssAnon + RssShmem + VmSwap), so kernel file-cache eviction and
# swap-out/swap-in never disguise a leak or cause a false spike. Warm-up settles by round 8.
# Fails when the OLS slope over rounds 8-18 exceeds 15,000 KB/round (3 MB/window) OR when the
# median of rounds 14-18 exceeds round 0 by more than 400,000 KB. Before the heap trim in
# src/windows.cpp the browser grew ~25-32 MB/round after warm-up (~950-1,150 MB above round 0);
# with it the slope stays well below 15 MB/round and total growth ~160-250 MB
# (plans/delusional/proof/06).
set -uo pipefail
unset LC_ALL
export LC_NUMERIC=C
here="$(cd "$(dirname "$0")" && pwd)"
out="$(NDS_SOAK_WINDOWS=1 "$here/../scripts/measure-soak.sh" "$1" "$2" "$3" 18 5)" || {
    printf '%s\n' "$out" >&2
    echo "window soak: FAIL (the soak did not finish)" >&2
    exit 1
}
printf '%s\n' "$out" > "$3/soak.csv"
median() { sort -n | awk '{v[NR] = $1} END {print v[int((NR + 1) / 2)]}'; }
rows() { printf '%s\n' "$out" | awk -F, -v a="$1" -v b="$2" 'NR > 1 && $1 >= a && $1 <= b {print $6}'; }
nrows="$(printf '%s\n' "$out" | awk -F, 'NR > 1 && $1 ~ /^[0-9]+$/ {c++} END {print c + 0}')"
bad="$(printf '%s\n' "$out" | awk -F, 'NR > 1 && $1 > 0 && ($2 != 6 || $3 != 1)' | head -1)"
base="$(rows 0 0)"
late="$(rows 14 18 | median)"
slope="$(printf '%s\n' "$out" | awk -F, '
    NR > 1 && $1 >= 8 && $1 <= 18 {
        x = $1; y = $6; n++; sx += x; sy += y; sxx += x * x; sxy += x * y
    }
    END {
        if (n < 2) { print "NaN"; exit }
        den = n * sxx - sx * sx
        s = (den > 0 ? (n * sxy - sx * sy) / den : 0)
        printf "%d", (s >= 0 ? int(s + 0.5) : -int(-s + 0.5))
    }
')"
if [ "$nrows" -lt 19 ] || [ -z "$base" ] || [ -z "$late" ] || [ "$slope" = "NaN" ]; then
    echo "window soak: FAIL (incomplete soak data: rows=$nrows)" >&2
    exit 1
fi
total=$((late - base))
echo "window soak: r0 ${base} KB, rounds 14-18 median ${late} KB (+${total} KB), rounds 8-18 slope ${slope} KB/round"
if [ -n "$bad" ]; then
    echo "window soak: FAIL (a round did not open 5 windows and close them again: $bad)" >&2
    exit 1
fi
failed=0
if [ "$slope" -gt 15000 ]; then
    echo "window soak: FAIL (slope ${slope} KB/round exceeds 15000 KB/round limit)" >&2
    failed=1
fi
if [ "$total" -gt 400000 ]; then
    echo "window soak: FAIL (total growth ${total} KB exceeds 400000 KB limit)" >&2
    failed=1
fi
exit "$failed"
