#!/bin/bash
# Boots an AppImage to a level in a plain distribution container, with the retail data mounted read-only.
#   test-appimage.sh <AppImage> <image> [<output folder>]
#   for example: test-appimage.sh dist/v0.2.0/tron2-v0.2.0-linux-arm64.AppImage ubuntu:22.04
# The image is a Debian, Ubuntu, Fedora or Arch Linux image. The container gets only the host libraries
# that docs/getting-started.md gives for that distribution, a Vulkan driver (Mesa lavapipe) and Xvfb.
# The test bot waits for "playing" in m01-01 at TimeScale 1.
# Docker has no FUSE, so the AppImage runs with --appimage-extract-and-run.
# The output folder gets system.txt, game.log, bot.log and screen.png.
# Environment:
#   TRON_GAME_DIR  the retail folder (default ~/games/tron2)
#   TEST_LEVEL     the start world (default worlds/retailsingleplayer/m01-01)
#   TEST_TIMEOUT   seconds (default 600)
#   TEST_SCRIPT    a file of test bot commands (docs/test-bot.md), in place of "wait-for playing"
#   TEST_SAVES     a folder to copy into Save/Player/SinglePlayer of the data folder before the start
set -euo pipefail

appimage=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
image=$2
out=${3:-$(mktemp -d)}
mkdir -p "$out"
out=$(cd "$out" && pwd)
game=${TRON_GAME_DIR:-$HOME/games/tron2}
level=${TEST_LEVEL:-worlds/retailsingleplayer/m01-01}
case "$(od -An -t u1 -j 18 -N 1 "$appimage" | tr -d ' ')" in
  62) platform=linux/amd64 ;;
  183) platform=linux/arm64 ;;
  *) echo "test-appimage: unknown machine type in $appimage" >&2; exit 1 ;;
esac
mounts=()
if [ -n "${TEST_SCRIPT:-}" ]; then
  mounts+=(-v "$(cd "$(dirname "$TEST_SCRIPT")" && pwd)/$(basename "$TEST_SCRIPT")":/test/script.txt:ro)
fi
if [ -n "${TEST_SAVES:-}" ]; then
  mounts+=(-v "$(cd "$TEST_SAVES" && pwd)":/test/saves:ro)
fi

docker run --rm --name "tron-appimage-test-$$" --platform "$platform" \
  -v "$appimage":/test/tron2.AppImage:ro -v "$game":/game:ro -v "$out":/out ${mounts[@]+"${mounts[@]}"} \
  -e TEST_LEVEL="$level" -e TEST_TIMEOUT="${TEST_TIMEOUT:-600}" "$image" bash -c '
set -euo pipefail
. /etc/os-release
echo "system: $PRETTY_NAME ($(uname -m)), $(ldd --version | head -1)" | tee /out/system.txt
# The host libraries of docs/getting-started.md first, alone.
if command -v apt-get >/dev/null; then
  apt-get update -qq
  asound=libasound2
  if apt-cache show libasound2t64 >/dev/null 2>&1; then asound=libasound2t64; fi
  libs="libvulkan1 mesa-vulkan-drivers libgpg-error0 libgbm1 libwayland-client0 libx11-6 libx11-xcb1 $asound"
  tools="xvfb xauth x11-apps imagemagick"
  install() { DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends "$@" >/dev/null; }
elif command -v dnf >/dev/null; then
  libs="vulkan-loader mesa-vulkan-drivers libgpg-error mesa-libgbm libwayland-client libX11 libX11-xcb alsa-lib"
  tools="xorg-x11-server-Xvfb xwd ImageMagick"
  install() { dnf install -y -q "$@" >/dev/null; }
elif command -v pacman >/dev/null; then
  libs="vulkan-icd-loader vulkan-swrast libgpg-error mesa wayland libx11 alsa-lib"
  tools="xorg-server-xvfb xorg-xwd imagemagick"
  # The download sandbox of pacman needs seccomp, which Docker under Rosetta refuses (error 22).
  echo "pacman: --disable-sandbox" | tee -a /out/system.txt
  install() { pacman -Syu --noconfirm --needed -q --disable-sandbox "$@" >/dev/null; }
else
  echo "test-appimage: no apt-get, dnf or pacman in this image" >&2
  exit 1
fi
install $libs
echo "host packages: $libs" | tee -a /out/system.txt
# Before the test tools come in: each ELF file of the AppImage must find its libraries (ldd).
# A library that the game opens with dlopen shows only in the boot below.
cp /test/tron2.AppImage /tmp/check.AppImage
chmod +x /tmp/check.AppImage
(cd /tmp && ./check.AppImage --appimage-extract >/dev/null)
missing=$(find /tmp/squashfs-root -type f | while read -r f; do
  [ "$(head -c 4 "$f" | od -An -c | tr -d " ")" = "177ELF" ] || continue
  LD_LIBRARY_PATH=/tmp/squashfs-root/lib ldd "$f" 2>/dev/null | grep "not found" | sed "s|^|${f#/tmp/squashfs-root/}: |" || true
done | sort -u)
rm -rf /tmp/squashfs-root /tmp/check.AppImage
if [ -n "$missing" ]; then
  echo "test-appimage: libraries missing with the host packages only:" | tee -a /out/system.txt
  echo "$missing" | tee -a /out/system.txt
  exit 1
fi
echo "ldd: every ELF file of the AppImage finds its libraries with the host packages only" | tee -a /out/system.txt
install $tools
export HOME=/tmp/home DISPLAY=:99 ALSOFT_DRIVERS=null LT_TESTBOT=/tmp/bot.txt
mkdir -p "$HOME"
if [ -d /test/saves ]; then
  mkdir -p "$HOME/.local/share/tron2/Save/Player"
  cp -R /test/saves "$HOME/.local/share/tron2/Save/Player/SinglePlayer"
fi
Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 &
xvfb=$!
sleep 2
# A downloaded release file has no exec bit: the player runs chmod +x, so the test does too.
cp /test/tron2.AppImage /tmp/tron2.AppImage
chmod +x /tmp/tron2.AppImage
if [ -f /test/script.txt ]; then
  grep -Ev "^[[:space:]]*(#|$)" /test/script.txt > /tmp/script.txt
else
  echo "wait-for playing timeout 300" > /tmp/script.txt
fi
commands=$(wc -l < /tmp/script.txt)
cp /tmp/script.txt /tmp/bot.txt
start=$(date +%s)
/tmp/tron2.AppImage --appimage-extract-and-run --game-dir /game +TimeScale 1 +runworld "$TEST_LEVEL" > /out/game.log 2>&1 &
game=$!
result=""
while [ $(( $(date +%s) - start )) -lt "$TEST_TIMEOUT" ] && kill -0 "$game" 2>/dev/null; do
  if grep -qE "LTBOT [^ ]+ fail" /tmp/bot.txt.log 2>/dev/null; then
    result=$(grep -E "LTBOT [^ ]+ fail" /tmp/bot.txt.log | head -1)
    break
  fi
  done_ok=$(grep -cE "LTBOT [^ ]+ ok" /tmp/bot.txt.log 2>/dev/null || true)
  if [ "${done_ok:-0}" -ge "$commands" ]; then
    result="LTBOT all $commands ok"
    break
  fi
  sleep 1
done
elapsed=$(( $(date +%s) - start ))
sleep 5
if command -v magick >/dev/null; then im=magick; else im=convert; fi
xwd -root -silent | $im xwd:- /out/screen.png || true
cp /tmp/bot.txt.log /out/bot.log 2>/dev/null || true
kill "$game" 2>/dev/null || true
wait "$game" 2>/dev/null || true
kill "$xvfb" 2>/dev/null || true
echo "result after ${elapsed} s: ${result:-none}" | tee -a /out/system.txt
case "$result" in *" ok"*) exit 0 ;; *) tail -20 /out/game.log; exit 1 ;; esac
'
