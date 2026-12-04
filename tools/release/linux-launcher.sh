#!/bin/bash
# The launcher of the Linux release archive (tron2 at the top of the archive).
#   ./tron2 [--game-dir <Tron 2.0 folder>] [game arguments...]
# It links the game modules of the archive and the player's retail Tron 2.0 files into a data folder,
# then starts the game there. The saves and the settings stay in that folder.
# TRON_DATA_DIR changes the data folder (default: ~/.local/share/tron2).
# TRON_GAME_DIR gives the retail folder for this start only.
set -euo pipefail

here=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
data=${TRON_DATA_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}/tron2}
saved="$data/game-dir.txt"
. "$here/share/retail-files.sh"

fail() {
  echo "tron2: $1" >&2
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
[ -n "$game" ] || fail "no Tron 2.0 folder yet. Start once with: $0 --game-dir <folder>"
[ -d "$game" ] || fail "the folder $game does not exist."
game=$(cd "$game" && pwd)
missing=$(retail_missing "$game")
[ -z "$missing" ] || fail "the folder $game does not hold these Tron 2.0 files: $missing"

mkdir -p "$data/Game"
echo "$game" > "$saved"
cd "$data"
# The links are made again at each start, so a moved archive or Tron 2.0 folder keeps working.
link_modules "$here/game"
link_retail "$game"

export LD_LIBRARY_PATH="$here/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$here/bin/Lithtech" -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez "$@"
