# The retail files that the game reads, and the links of a run dir.
# The launchers of the macOS and Linux release archives source this file (bash 3.2 and later).

# Name in the run dir, then name in the retail folder. The client opens the first four in lower case.
# GameDLL.rez holds the retail string table; Gamep3.rez to gamep6.rez come from the retail updates.
RETAIL_REZ="engine.rez:Engine.REZ game.rez:Game.rez game2.rez:Game2.rez sound.rez:Sound.rez GameDLL.rez:GameDLL.rez
Gamep3.rez:Gamep3.rez Gamep4.rez:Gamep4.rez gamep5.rez:gamep5.rez gamep6.rez:gamep6.rez"

# Prints the path of a file or folder of the retail folder. The case of the name does not matter.
retail_find() {
  find "$1" -maxdepth 1 -iname "$2" -print -quit 2>/dev/null
}

# Prints the names of the needed retail files that the folder does not hold.
retail_missing() {
  local pair missing=""
  for pair in $RETAIL_REZ autoexec.cfg:autoexec.cfg Profiles:Profiles; do
    [ -n "$(retail_find "$1" "${pair#*:}")" ] || missing="$missing ${pair#*:}"
  done
  echo "${missing# }"
}

# Links the retail archives and the Movies folder into the current folder.
# The first start copies the retail autoexec.cfg and Profiles: the game writes to them.
link_retail() {
  local pair movies
  for pair in $RETAIL_REZ; do
    ln -sfn "$(retail_find "$1" "${pair#*:}")" "${pair%%:*}"
  done
  movies=$(retail_find "$1" Movies)
  if [ -n "$movies" ]; then
    ln -sfn "$movies" Movies
  else
    rm -f Movies
    echo "No Movies folder in $1: the game starts without the logo movies." >&2
  fi
  [ -f autoexec.cfg ] || cp "$(retail_find "$1" autoexec.cfg)" autoexec.cfg
  [ -d Profiles ] || cp -R "$(retail_find "$1" Profiles)" Profiles
}

# Links the game modules of the release into the current folder, where the engine loads them.
link_modules() {
  local name
  for name in libCRes.so libSRes.so libCShell.so libServerDir.so; do
    [ ! -f "$1/$name" ] || ln -sfn "$1/$name" "$name"
  done
  mkdir -p Game
  for name in libObject.lto libClientFx.fxd; do
    ln -sfn "$1/Game/$name" "Game/$name"
    ln -sfn "Game/$name" "$name"
  done
}
