#!/bin/bash
# Writes the SHA-256 list of the retail files that check-retail.sh uses: one hash per line, sorted, no file names.
#   retail-sha256.sh <retail Tron 2.0 folder> > tools/release/retail-sha256.txt
# Empty files are left out: every empty file has the same hash.
set -euo pipefail
[ -d "${1:-}" ] || { echo "usage: retail-sha256.sh <retail Tron 2.0 folder>" >&2; exit 1; }
if command -v sha256sum >/dev/null; then sum() { sha256sum "$@"; }; else sum() { shasum -a 256 "$@"; }; fi
empty=$(sum < /dev/null | cut -d' ' -f1)
echo "# SHA-256 of each non-empty file of a retail Tron 2.0 1.042 folder. Hashes only: tools/release/retail-sha256.sh."
find "$1" -type f -print0 | xargs -0 bash -c 'if command -v sha256sum >/dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi' _ | cut -d' ' -f1 | grep -v "^$empty\$" | sort -u
