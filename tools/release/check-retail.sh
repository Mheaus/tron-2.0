#!/bin/bash
# Checks that no release archive holds retail Tron 2.0 data.
#   check-retail.sh <retail SHA-256 list | retail Tron 2.0 folder> <archive>...
# The list is tools/release/retail-sha256.txt (retail-sha256.sh writes it), so the check needs no retail data.
# It unpacks each archive (.zip, .tar.gz, .AppImage) and lists every file. It fails if a file has:
#   - the SHA-256 of a retail file (empty files excepted), or
#   - a retail data extension: .rez .dtx .ltb .dat .wav .bik .exe .dll (any case).
set -euo pipefail

retail=$1
shift
here=$(cd "$(dirname "$0")" && pwd)
. "$here/unpack.sh"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

if command -v sha256sum >/dev/null; then sha() { sha256sum "$@"; }; else sha() { shasum -a 256 "$@"; }; fi
if [ -d "$retail" ]; then
  "$here/retail-sha256.sh" "$retail" > "$work/retail.list"
else
  cp "$retail" "$work/retail.list"
fi
grep -E '^[0-9a-f]{64}$' "$work/retail.list" | sort -u > "$work/retail.sha"
[ -s "$work/retail.sha" ] || { echo "check-retail: no SHA-256 in $retail" >&2; exit 1; }
echo "retail hashes: $(wc -l < "$work/retail.sha" | tr -d ' ') distinct non-empty files ($retail)"

bad=0
for archive in "$@"; do
  dir="$work/$(basename "$archive")"
  case "$archive" in
    *.zip|*.tar.gz|*.AppImage) unpack "$archive" "$dir" ;;
    *) echo "check-retail: unknown archive type: $archive" >&2; exit 1 ;;
  esac
  files=0
  hits=0
  while IFS= read -r -d '' f; do
    files=$((files + 1))
    rel=${f#"$dir"/}
    lower=$(printf '%s' "$rel" | tr '[:upper:]' '[:lower:]')
    case "$lower" in
      *.rez|*.dtx|*.ltb|*.dat|*.wav|*.bik|*.exe|*.dll)
        echo "  RETAIL EXTENSION: $rel"
        hits=$((hits + 1))
        ;;
    esac
    if [ -f "$f" ] && [ ! -L "$f" ]; then
      sum=$(sha "$f" | cut -d' ' -f1)
      if grep -qx "$sum" "$work/retail.sha"; then
        echo "  SAME SHA-256 AS A RETAIL FILE: $rel ($sum)"
        hits=$((hits + 1))
      fi
    fi
  done < <(find "$dir" \( -type f -o -type l \) -print0)
  echo "$(basename "$archive"): $files files, $hits retail matches"
  bad=$((bad + hits))
done

if [ "$bad" -gt 0 ]; then
  echo "RETAIL CHECK FAILED: $bad matches"
  exit 1
fi
echo "RETAIL CHECK PASSED"
