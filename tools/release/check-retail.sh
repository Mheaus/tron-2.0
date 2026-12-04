#!/bin/bash
# Checks that no release archive holds retail Tron 2.0 data.
#   check-retail.sh <retail Tron 2.0 folder> <archive>...
# It unpacks each archive (.zip, .tar.gz) and lists every file. It fails if a file has:
#   - the SHA-256 of a file of the retail folder (empty files excepted), or
#   - a retail data extension: .rez .dtx .ltb .dat .wav .bik .exe .dll (any case).
set -euo pipefail

retail=$1
shift
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

empty=$(shasum -a 256 < /dev/null | cut -d' ' -f1)
find "$retail" -type f -print0 | xargs -0 shasum -a 256 | cut -d' ' -f1 | grep -v "^$empty\$" | sort -u > "$work/retail.sha"
echo "retail folder $retail: $(find "$retail" -type f | wc -l | tr -d ' ') files, $(wc -l < "$work/retail.sha" | tr -d ' ') distinct non-empty hashes"

bad=0
for archive in "$@"; do
  dir="$work/$(basename "$archive")"
  mkdir -p "$dir"
  case "$archive" in
    *.zip) ditto -x -k "$archive" "$dir" ;;
    *.tar.gz) tar -xzf "$archive" -C "$dir" ;;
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
      sum=$(shasum -a 256 "$f" | cut -d' ' -f1)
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
