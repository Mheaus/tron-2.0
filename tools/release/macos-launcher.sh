#!/bin/bash
# The launcher of the release Tron.app (Contents/MacOS/Tron).
#   Tron.app/Contents/MacOS/Tron [--game-dir <Tron 2.0 folder>] [game arguments...]
# It links the game modules of the bundle and the player's retail Tron 2.0 files into a data folder,
# then starts the game there. The saves and the settings stay in that folder, never in the bundle.
# TRON_DATA_DIR changes the data folder (default: ~/Library/Application Support/Tron2).
# TRON_GAME_DIR gives the retail folder for this start only.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
modules=$(cd "$here/../Resources/game" && pwd)
data=${TRON_DATA_DIR:-$HOME/Library/Application Support/Tron2}
saved="$data/game-dir.txt"
. "$here/../Resources/retail-files.sh"

fail() {
  echo "Tron 2.0: $1" >&2
  # Started from the Finder, nobody reads stderr: show the message in a dialog.
  if [ ! -t 2 ]; then
    osascript -e 'on run argv' -e 'display alert "Tron 2.0" message (item 1 of argv) as critical' -e 'end run' "$1" \
      >/dev/null 2>&1 || true
  fi
  exit 1
}

game=""
if [ "${1:-}" = --game-dir ]; then
  [ $# -ge 2 ] || fail "--game-dir needs the folder of your Tron 2.0 installation."
  game=$2
  shift 2
elif [ -n "${TRON_GAME_DIR:-}" ]; then
  game=$TRON_GAME_DIR
elif [ -f "$saved" ]; then
  game=$(cat "$saved")
fi
if [ -z "$game" ]; then
  [ ! -t 0 ] || fail "no Tron 2.0 folder yet. Start once with: $0 --game-dir <folder>"
  game=$(osascript -e 'POSIX path of (choose folder with prompt "Choose the folder of your Tron 2.0 installation. It holds Game.rez.")' \
    2>/dev/null) || fail "no Tron 2.0 folder was chosen."
fi
[ -d "$game" ] || fail "the folder $game does not exist."
game=$(cd "$game" && pwd)
missing=$(retail_missing "$game")
[ -z "$missing" ] || fail "the folder $game does not hold these Tron 2.0 files: $missing"

mkdir -p "$data/Game"
echo "$game" > "$saved"
cd "$data"
# The links are made again at each start, so a moved Tron.app or Tron 2.0 folder keeps working.
link_modules "$modules"
link_retail "$game"

args=(-rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez "$@")
if [ -t 1 ]; then
  exec "$here/Lithtech" "${args[@]}"
fi
exec "$here/Lithtech" "${args[@]}" > "$data/Tron.log" 2>&1
