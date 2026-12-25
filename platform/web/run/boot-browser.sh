#!/bin/bash
# Boots the web build in headless Chromium (engine in a Worker) inside the Playwright image.
#   platform/web/run/boot-browser.sh [seconds] [scenario]
# Scenarios are in platform/web/run/scenarios.mjs. Screenshots go to platform/web/run/out/<scenario>/.
# The page server listens on 127.0.0.1 inside the container. No port is published.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SECONDS_TO_RUN=${1:-90}
SCENARIO=${2:-boot}
GAME_DIR=${TRON_GAME_DIR:-$HOME/games/tron2}
IMAGE=tron-web-browser:1.65.1-2
docker image inspect "$IMAGE" >/dev/null 2>&1 || docker build -t "$IMAGE" "$ROOT/platform/web/docker/browser"
mkdir -p "$ROOT/platform/web/run/out/$SCENARIO"
docker run --rm --init --name "web-engine-browser-$$" --shm-size=2g -e CHROMIUM_ARGS -e BROWSER_PROFILE -e PAGE_PORT -e PAGE_QUERY -e BOT_FILE -e DEBUG \
  -v "$ROOT/platform/web/run":/src/platform/web/run -v "${WEB_BUILD_VOLUME:-web-engine-build}":/build:ro -v "$GAME_DIR":/game:ro \
  ${WEB_PROFILE_VOLUME:+-v "$WEB_PROFILE_VOLUME":/profile} \
  -w /src/platform/web/run "$IMAGE" node boot-browser.mjs /build /game "$SECONDS_TO_RUN" \
  "/src/platform/web/run/out/$SCENARIO/browser.log" "$SCENARIO" "/src/platform/web/run/out/$SCENARIO"
