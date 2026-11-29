#!/bin/bash
# Play the Linux build from a web browser on this machine.
#   tron-play.sh start   start the game and open http://localhost:6080/vnc.html
#   tron-play.sh stop    stop the game
# The port listens on 127.0.0.1 only. The game has no sound here (dummy audio driver).
# Mouse look stops when the browser pointer reaches the edge of the page; move it back to keep turning.
set -euo pipefail

name=tron-play
repo=$(cd "$(dirname "$0")/../.." && pwd)
game_dir=${TRON_GAME_DIR:-$HOME/games/tron2}
port=${TRON_PLAY_PORT:-6080}
run() { docker exec "$name" bash -c "export DISPLAY=:99; $1"; }

case "${1:-}" in
  start)
    docker rm -f "$name" >/dev/null 2>&1 || true
    docker run -d --name "$name" --platform linux/amd64 \
      -p "127.0.0.1:$port:6080" \
      -v "$repo":/src -v "$game_dir":/game:ro -w /src/build-tron/rundir \
      lithtech-tron-build sleep infinity >/dev/null
    run 'Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 &'
    sleep 2
    run 'x11vnc -display :99 -forever -shared -nopw -localhost -quiet >/tmp/x11vnc.log 2>&1 &'
    run 'websockify --web /usr/share/novnc 6080 localhost:5900 >/tmp/websockify.log 2>&1 &'
    # VNC sends absolute pointer positions: see LT_MOUSE_ABSOLUTE in runtime/kernel/src/sys/linux/client.cpp.
    run 'export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1) SDL_AUDIODRIVER=dummy ALSOFT_DRIVERS=null LT_MOUSE_ABSOLUTE=1;
         nohup ./Lithtech -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez > lithtech.log 2>&1 &'
    url="http://localhost:$port/vnc.html?autoconnect=1&resize=scale"
    echo "Game starting. Open: $url"
    command -v open >/dev/null && open "$url" || true
    ;;
  stop)
    docker rm -f "$name" >/dev/null && echo stopped
    ;;
  *)
    sed -n 2,5p "$0"
    exit 1
    ;;
esac
