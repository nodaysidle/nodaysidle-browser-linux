#!/bin/bash
# No system file or default handler is changed.
set -euo pipefail
source_file="$(dirname "$0")/../desktop/omarchy-launch-webapp"
target="$HOME/.local/bin/omarchy-launch-webapp"
[[ -x /usr/share/omarchy/bin/omarchy-launch-webapp ]] || { echo "Omarchy launcher not found" >&2; exit 1; }
if [[ -e "$target" || -L "$target" ]]; then
    if [[ -x "$target" ]] && cmp -s "$source_file" "$target"; then
        exit 0
    fi
    echo "Keeping existing launcher at $target" >&2
    exit 1
fi
install -Dm755 "$source_file" "$target"
