#!/bin/bash
# Checks that no release file holds a path or a name of the build machine.
#   check-paths.sh -s <string> [-s <string>]... <file>...
# A <file> is an archive (.zip, .tar.gz) or any other file (RELEASE_NOTES.md, an MP4).
# It unpacks each archive and searches every file, binaries included (grep -a), for each <string>.
# It also searches the names of the files and the Brotli files (*.br) after decompression.
# It fails if a <string> is found. The release script gives $HOME, the user name and the
# absolute source and build folders.
set -euo pipefail

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
: > "$work/strings"
while [ "${1:-}" = -s ]; do
  [ -n "${2:-}" ] || { echo "check-paths: empty string after -s" >&2; exit 1; }
  printf '%s\n' "$2" >> "$work/strings"
  shift 2
done
[ -s "$work/strings" ] && [ $# -gt 0 ] || { echo "usage: check-paths.sh -s <string>... <file>..." >&2; exit 1; }

# The hits of one tree: each file that holds a string, with the count of each string.
scan_tree() {
  local label=$1 dir=$2 f rel s n hits=0
  while IFS= read -r -d '' f; do
    rel=${f#"$dir"/}
    while IFS= read -r s; do
      n=$({ grep -a -o -F -- "$s" "$f" || true; } | wc -l | tr -d ' ')
      [ "$n" = 0 ] || { echo "  PATH HIT: $label: $rel: $n x '$s'"; hits=$((hits + n)); }
    done < "$work/strings"
  done < <(grep -a -r -l --null -F -f "$work/strings" "$dir" || true)
  while IFS= read -r rel; do
    echo "  NAME HIT: $label: $rel"
    hits=$((hits + 1))
  done < <(cd "$dir" && find . -mindepth 1 | sed 's|^\./||' | grep -F -f "$work/strings" || true)
  echo "$hits" > "$work/hits"
}

total=0
i=0
for file in "$@"; do
  i=$((i + 1))
  dir="$work/$i"
  mkdir -p "$dir"
  case "$file" in
    *.zip) ditto -x -k "$file" "$dir" ;;
    *.tar.gz) tar -xzf "$file" -C "$dir" ;;
    *) cp "$file" "$dir/" ;;
  esac
  # grep cannot read compressed text: add the decompressed copy of each .br file.
  find "$dir" -type f -name '*.br' -print0 | xargs -0 -r -n 50 node -e '
    const fs = require("fs"), zlib = require("zlib");
    for (const f of process.argv.slice(1)) fs.writeFileSync(f + ".unbrotli", zlib.brotliDecompressSync(fs.readFileSync(f)));'
  files=$(find "$dir" -type f ! -name '*.unbrotli' | wc -l | tr -d ' ')
  brs=$(find "$dir" -type f -name '*.unbrotli' | wc -l | tr -d ' ')
  scan_tree "$(basename "$file")" "$dir"
  hits=$(cat "$work/hits")
  echo "$(basename "$file"): $files files ($brs Brotli files decompressed), $hits hits"
  total=$((total + hits))
done

if [ "$total" != 0 ]; then
  echo "check-paths: FAILED, $total hits of a build machine path or name" >&2
  exit 1
fi
echo "check-paths: OK, no file holds a build machine path or name"
