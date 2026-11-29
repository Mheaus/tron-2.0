#!/bin/bash
# Boots the web build in headless Chromium (engine in a Worker) inside the Playwright image.
#   web/run/boot-browser.sh [seconds]
# The page server listens on 127.0.0.1 inside the container. No port is published.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SECONDS_TO_RUN=${1:-90}
GAME_DIR=${TRON_GAME_DIR:-$HOME/games/tron2}
IMAGE=web-browser-spikes:1.65.1-2
docker image inspect "$IMAGE" >/dev/null 2>&1 || docker build -t "$IMAGE" "$ROOT/web/spikes/common"
mkdir -p "$ROOT/web/run/out"
docker run --rm --init --name "web-engine-browser-$$" --shm-size=2g \
  -v "$ROOT/web/run":/src/web/run -v web-engine-build:/build:ro -v "$GAME_DIR":/game:ro \
  -w /src/web/run "$IMAGE" node boot-browser.mjs /build /game "$SECONDS_TO_RUN" /src/web/run/out/browser.log
