#!/bin/bash
# Downloads the pinned mpg123 source into <dir> and checks its hash.
#   fetch-mpg123.sh <dir>
set -euo pipefail
mkdir -p "$1" && cd "$1"
MPG123=mpg123-1.33.7.tar.bz2
[ -f $MPG123 ] || curl -sSLO https://www.mpg123.de/download/$MPG123
echo "31d0e35a4ca567ec9b5ebda6c3062bb4435d6d3eacd6ef0d95cadd7854dc03ee  $MPG123" | sha256sum -c - >/dev/null
