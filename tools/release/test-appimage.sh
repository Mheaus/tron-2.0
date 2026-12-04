#!/bin/bash
# Boots an AppImage to a level in a plain distribution container, with the retail data mounted read-only.
#   test-appimage.sh <AppImage> <image> [<output folder>]
#   for example: test-appimage.sh dist/v0.2.0/tron2-v0.2.0-linux-arm64.AppImage ubuntu:22.04
# The container gets only the host libraries that the AppImage needs (build-info.txt: host-libraries),
# a Vulkan driver (Mesa lavapipe) and Xvfb. The test bot waits for "playing" in m01-01 at TimeScale 1.
# Docker has no FUSE, so the AppImage runs with --appimage-extract-and-run.
# The output folder gets game.log, bot.log and screen.png.
# Environment: TRON_GAME_DIR (default ~/games/tron2), TEST_LEVEL, TEST_TIMEOUT (seconds, default 600).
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

docker run --rm --name "tron-appimage-test-$$" --platform "$platform" \
  -v "$appimage":/test/tron2.AppImage:ro -v "$game":/game:ro -v "$out":/out \
  -e TEST_LEVEL="$level" -e TEST_TIMEOUT="${TEST_TIMEOUT:-600}" "$image" bash -c '
set -euo pipefail
. /etc/os-release
echo "system: $PRETTY_NAME, $(ldd --version | head -1)" | tee /out/system.txt
pkgs="libvulkan1 mesa-vulkan-drivers libgpg-error0 libgbm1 libwayland-client0 libx11-xcb1 xvfb xauth x11-apps imagemagick"
apt-get update -qq
if apt-cache show libasound2t64 >/dev/null 2>&1; then pkgs="$pkgs libasound2t64"; else pkgs="$pkgs libasound2"; fi
DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends $pkgs >/dev/null
export HOME=/tmp/home DISPLAY=:99 ALSOFT_DRIVERS=null LT_TESTBOT=/tmp/bot.txt
mkdir -p "$HOME"
Xvfb :99 -screen 0 1024x768x24 >/dev/null 2>&1 &
xvfb=$!
sleep 2
# A downloaded release file has no exec bit: the player runs chmod +x, so the test does too.
cp /test/tron2.AppImage /tmp/tron2.AppImage
chmod +x /tmp/tron2.AppImage
echo "wait-for playing timeout 300" > /tmp/bot.txt
start=$(date +%s)
/tmp/tron2.AppImage --appimage-extract-and-run --game-dir /game +TimeScale 1 +runworld "$TEST_LEVEL" > /out/game.log 2>&1 &
game=$!
result=""
while [ $(( $(date +%s) - start )) -lt "$TEST_TIMEOUT" ] && kill -0 "$game" 2>/dev/null; do
  result=$(grep -E "LTBOT [^ ]+ (ok|fail)" /tmp/bot.txt.log 2>/dev/null | head -1 || true)
  [ -z "$result" ] || break
  sleep 1
done
elapsed=$(( $(date +%s) - start ))
sleep 5
xwd -root -silent | convert xwd:- /out/screen.png || true
cp /tmp/bot.txt.log /out/bot.log 2>/dev/null || true
kill "$game" 2>/dev/null || true
wait "$game" 2>/dev/null || true
kill "$xvfb" 2>/dev/null || true
echo "result after ${elapsed} s: ${result:-none}" | tee -a /out/system.txt
case "$result" in *" ok"*) exit 0 ;; *) tail -20 /out/game.log; exit 1 ;; esac
'
