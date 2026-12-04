#!/bin/bash
# Usage: tools/release/make-release.sh <version>
# Builds the release archives of Tron 2.0 into dist/<version>/ on an Apple Silicon Mac:
#   tron2-<version>-macos-arm64.zip     a self-contained Tron.app
#   tron2-<version>-linux-x86_64.tar.gz the Linux build (Docker image lithtech-tron-build)
#   tron2-<version>-linux-arm64.tar.gz  the Linux build (Docker image lithtech-tron-build:arm64)
#   tron2-<version>-web.zip             the browser build and a small local server
#   SHA256SUMS, RELEASE_NOTES.md
# First it brings each build up to date (ninja, in Docker for Linux and the browser).
# At the end it checks that no archive holds retail data (check-retail.sh), and that no archive and
# not RELEASE_NOTES.md holds a path or the name of the build machine (check-paths.sh). It fails if one does.
# No archive holds retail data: the player brings their own Tron 2.0 files.
#
# Environment:
#   MACOS_BUILD, LINUX_ARM64_BUILD, LINUX_X86_64_BUILD  the build dirs (build-macos-release, build-tron-arm64, build-tron)
#   MACOS_MIN            the oldest macOS that the app supports (26.0, as the Homebrew libraries that it holds)
#   WEB_BUILD_VOLUME     the Docker volume of the browser build (web-engine-build)
#   TRON_GAME_DIR        the retail Tron 2.0 folder for the retail data check (~/games/tron2)
#   RELEASE_TARGETS      the archives to make (default: "macos-arm64 linux-x86_64 linux-arm64 web")
#   RELEASE_NO_BUILD=1   package the build dirs as they are
#   RELEASE_VIDEO        an MP4 to add to the release as tron2-<version>-gameplay.mp4
#   RELEASE_ALLOW_DIRTY=1  allow uncommitted changes (the archives then do not match a commit)
set -euo pipefail

version=${1:?usage: make-release.sh <version>}
root=$(cd "$(dirname "$0")/../.." && pwd)
here="$root/tools/release"
cd "$root"
macos_build=${MACOS_BUILD:-build-macos-release}
macos_min=${MACOS_MIN:-26.0}
arm64_build=${LINUX_ARM64_BUILD:-build-tron-arm64}
x86_64_build=${LINUX_X86_64_BUILD:-build-tron}
web_volume=${WEB_BUILD_VOLUME:-web-engine-build}
game_dir=${TRON_GAME_DIR:-$HOME/games/tron2}
targets=${RELEASE_TARGETS:-macos-arm64 linux-x86_64 linux-arm64 web}
dist="$root/dist/$version"

say() { echo "make-release: $*"; }
die() { echo "make-release: $*" >&2; exit 1; }
wants() { [[ " $targets " == *" $1 "* ]]; }

[ -d "$game_dir" ] || die "no retail folder $game_dir for the retail data check (set TRON_GAME_DIR)"
if [ -n "$(git status --porcelain --untracked-files=no)" ] && [ "${RELEASE_ALLOW_DIRTY:-}" != 1 ]; then
  die "the work tree has uncommitted changes: commit them first, or set RELEASE_ALLOW_DIRTY=1"
fi
commit=$(tools/build/git-commit.sh)
say "version $version, commit $commit, targets: $targets"

rm -rf "$dist"
mkdir -p "$dist"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# install_name_tool, with its error text on a failure. It always warns that the signature breaks: codesign runs later.
int() {
  install_name_tool "$@" 2> "$work/int.err" || { cat "$work/int.err" >&2; die "install_name_tool $* failed"; }
}

# True if the Mach-O file loads a library through @rpath (its own id excepted).
uses_rpath() {
  otool -L "$1" | tail -n +2 | awk "{ print \$1 }" | grep "^@rpath/" | grep -qv "^@rpath/$(basename "$1")\$"
}

# Licence texts that every archive holds.
common_licences() {
  local to=$1
  mkdir -p "$to"
  cp engine/sdk/Legal.txt "$to/LithTech-Legal.txt"
  cp engine/runtime/ui/src/freetype-2.0.1/docs/FTL.txt "$to/FreeType-FTL.txt"
  cp json/LICENSE.MIT "$to/nlohmann-json-LICENSE.MIT"
  cp cppcodec/LICENSE "$to/cppcodec-LICENSE"
}

# The licence of a Homebrew library: the LICENSE or COPYING files of its keg.
keg_licences() {
  local dylib=$1 to=$2 prefix=$3 keg found=0 f
  keg=$(dirname "$(dirname "$(realpath "$dylib")")")
  for f in "$keg"/LICENSE* "$keg"/COPYING*; do
    [ -f "$f" ] || continue
    cp "$f" "$to/$prefix-$(basename "$f")"
    found=1
  done
  [ "$found" = 1 ] || die "no licence file in $keg for $dylib"
}

# The ANGLE licence, from the Electron release that the macOS build downloads.
angle_licence() {
  local zip="$macos_build/_deps/electron-v43.8.12-darwin-arm64.zip"
  [ -f "$zip" ] || die "no $zip: configure the macOS build first"
  unzip -p "$zip" LICENSES.chromium.html > "$work/LICENSES.chromium.html"
  awk '/Almost Native Graphics Layer Engine/ { on = 1 } on && /<pre>/ { p = 1; sub(/.*<pre>/, "") } p && /<\/pre>/ { exit } p { print }' "$work/LICENSES.chromium.html" |
    sed 's/&quot;/"/g; s/&amp;/\&/g; s/&lt;/</g; s/&gt;/>/g' > "$1/ANGLE-LICENSE"
  grep -q 'ANGLE Project Authors' "$1/ANGLE-LICENSE" || die "the ANGLE licence was not found in $zip"
  unzip -p "$zip" LICENSE > "$1/Electron-LICENSE"
}

dxvk_licence() {
  local tarball="$macos_build/_deps/dxvk-native-1.9.2b.tar.gz"
  [ -f "$tarball" ] || die "no $tarball: configure the macOS build first"
  tar -xzOf "$tarball" dxvk-native-native-1.9.2b/LICENSE > "$1/dxvk-native-LICENSE"
}

# The minimum macOS version of a Mach-O file.
macho_minos() {
  vtool -show-build "$1" 2>/dev/null | awk '$1 == "minos" { print $2; exit }'
}


linux_image() { [ "$1" = arm64 ] && echo lithtech-tron-build:arm64 || echo lithtech-tron-build; }
linux_platform() { [ "$1" = arm64 ] && echo linux/arm64 || echo linux/amd64; }

if [ "${RELEASE_NO_BUILD:-}" != 1 ]; then
  if wants macos-arm64; then
    say "build macOS ($macos_build)"
    # The FFmpeg build of CMake reads the target from the environment.
    export MACOSX_DEPLOYMENT_TARGET=$macos_min
    [ -f "$macos_build/build.ninja" ] ||
      cmake -S . -B "$macos_build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET="$macos_min"
    ninja -C "$macos_build"
  fi
  for arch in x86_64 arm64; do
    wants "linux-$arch" || continue
    build=$arm64_build
    [ "$arch" = arm64 ] || build=$x86_64_build
    say "build Linux $arch ($build)"
    docker run --rm --platform "$(linux_platform $arch)" -e LT_GIT_COMMIT="$commit" -v "$root":/src -w /src \
      "$(linux_image $arch)" bash -c "[ -f $build/build.ninja ] || cmake -S . -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release
        ninja -C $build"
  done
  if wants web; then
    say "build the browser version (volume $web_volume)"
    WEB_BUILD_VOLUME=$web_volume platform/web/build.sh
  fi
fi


make_macos() {
  local top="$work/macos/tron2-$version-macos-arm64" app macos res f dep base changed minos m
  app="$top/Tron.app"
  macos="$app/Contents/MacOS"
  res="$app/Contents/Resources"
  say "macOS: assemble $app"
  mkdir -p "$macos" "$res/game/Game" "$top/LICENSES"
  cp "$macos_build/OUT/Lithtech" "$macos_build/OUT/libEGL.dylib" "$macos_build/OUT/libGLESv2.dylib" \
    "$macos_build"/OUT/libavformat.*.dylib "$macos_build"/OUT/libavcodec.*.dylib "$macos_build"/OUT/libavutil.*.dylib "$macos/"
  cp "$macos_build/game/res/client/libCRes.so" "$macos_build/game/res/server/libSRes.so" \
    "$macos_build/game/client/libCShell.so" "$res/game/"
  cp "$macos_build/game/server/libObject.lto" "$macos_build/game/clientfx/libClientFx.fxd" "$res/game/Game/"
  cp "$here/macos-launcher.sh" "$macos/Tron"
  chmod 755 "$macos/Tron"
  cp "$here/retail-files.sh" "$res/"

  # Copy each library from outside the system into Contents/MacOS, and point every reference to it at @rpath.
  # Repeat until no file names a library outside the bundle and the system.
  changed=1
  while [ "$changed" = 1 ]; do
    changed=0
    for f in "$macos"/Lithtech "$macos"/*.dylib "$res"/game/*.so "$res"/game/Game/*; do
      while read -r dep; do
        case "$dep" in
          /usr/lib/*|/System/*|@rpath/*|@executable_path/*|@loader_path/*) continue ;;
        esac
        base=$(basename "$dep")
        if [ ! -f "$macos/$base" ]; then
          [ -f "$dep" ] || die "$f needs $dep, which does not exist"
          cp -L "$dep" "$macos/$base"
          chmod 644 "$macos/$base"
          int -id "@rpath/$base" "$macos/$base"
          case "$base" in
            libSDL2*) keg_licences "$dep" "$top/LICENSES" SDL2 ;;
            libopenal*) keg_licences "$dep" "$top/LICENSES" OpenAL-Soft ;;
            libmpg123*) keg_licences "$dep" "$top/LICENSES" mpg123 ;;
            *) die "no licence rule for $base: add one to make-release.sh" ;;
          esac
          changed=1
        fi
        int -change "$dep" "@rpath/$base" "$f"
      done < <(otool -L "$f" | tail -n +2 | awk '{ print $1 }' | grep -v "^@rpath/$(basename "$f")\$")
    done
  done
  # Remove each rpath that leaves the bundle: /opt/homebrew/lib (Homebrew can hold an FFmpeg of the same
  # version with GPL parts) and the Linux $ORIGIN, which dyld does not know.
  for f in "$macos"/Lithtech "$macos"/*.dylib "$res"/game/*.so "$res"/game/Game/*; do
    while read -r rp; do
      int -delete_rpath "$rp" "$f"
    done < <(otool -l "$f" | awk '$1 == "path" { print $2 }' | grep -Ev '^@(executable|loader)_path(/|$)' || true)
  done
  for f in "$macos"/*.dylib; do
    ! uses_rpath "$f" || otool -l "$f" | grep -q "path @loader_path " || int -add_rpath @loader_path "$f"
  done
  for f in "$res"/game/*.so "$res"/game/Game/*; do
    ! uses_rpath "$f" || otool -l "$f" | grep -q "path @executable_path " || int -add_rpath @executable_path "$f"
  done

  # Check: no file names a path outside the bundle and the system, and no rpath leaves the bundle.
  for f in "$macos"/Lithtech "$macos"/*.dylib "$res"/game/*.so "$res"/game/Game/*; do
    if otool -L "$f" | tail -n +2 | awk '{ print $1 }' | grep -Ev '^(/usr/lib/|/System/|@rpath/|@executable_path/|@loader_path/)'; then
      die "$f still names a library outside the bundle"
    fi
    if otool -l "$f" | awk '$1 == "path" { print $2 }' | grep -Ev '^@(executable|loader)_path(/|$)'; then
      die "$f has an rpath outside the bundle"
    fi
  done

  minos=11.0
  for f in "$macos"/Lithtech "$macos"/*.dylib "$res"/game/*.so "$res"/game/Game/*; do
    m=$(macho_minos "$f")
    [ -n "$m" ] || die "no minimum macOS version in $f"
    [ "$(printf '%s\n%s\n' "$minos" "$m" | sort -V | tail -1)" = "$minos" ] || minos=$m
  done
  [ "$minos" = "$macos_min" ] || die "the app needs macOS $minos, not $macos_min: build $macos_build with MACOS_MIN"
  echo "$minos" > "$work/macos-minos"
  say "macOS: minimum version $minos"

  cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>Tron 2.0</string>
  <key>CFBundleDisplayName</key><string>Tron 2.0</string>
  <key>CFBundleIdentifier</key><string>org.lithtech.tron2</string>
  <key>CFBundleExecutable</key><string>Tron</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>${version#v}</string>
  <key>CFBundleVersion</key><string>${version#v}</string>
  <key>LSMinimumSystemVersion</key><string>$minos</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

  cp "$macos_build/_deps/ffmpeg-bink/share/ffmpeg/COPYING.LGPLv2.1" "$top/LICENSES/FFmpeg-COPYING.LGPLv2.1"
  angle_licence "$top/LICENSES"
  common_licences "$top/LICENSES"
  grep -a -o -- '--prefix=[^[:cntrl:]]*' "$macos"/libavutil.*.dylib | head -1 | sed 's/^[^:]*://' > "$work/macos-ffmpeg"
  readme macos > "$top/README.txt"

  # EXE_Lithtech compiles with -g, so the linker writes a debug map with the absolute path of each object file.
  # The release has no object files: remove the debug map. Keep it in the build folder for lldb.
  for f in "$macos"/Lithtech "$res"/game/*.so "$res"/game/Game/*; do
    strip -S "$f"
  done

  # install_name_tool breaks the ad hoc signature, and arm64 macOS stops a binary with a broken signature.
  for f in "$macos"/Lithtech "$macos"/*.dylib "$res"/game/*.so "$res"/game/Game/*; do
    codesign --force -s - "$f" 2>/dev/null
  done
  codesign --force -s - "$app"
  codesign --verify --deep --strict "$app"
  (cd "$work/macos" && ditto -c -k --norsrc --noextattr --noqtn --keepParent "tron2-$version-macos-arm64" "$dist/tron2-$version-macos-arm64.zip")
}


make_linux() {
  local arch=$1 build=$2 top
  top="$work/linux-$arch/tron2-$version-linux-$arch"
  say "Linux $arch: assemble $top"
  mkdir -p "$top/LICENSES"
  docker run --rm --platform "$(linux_platform "$arch")" -v "$root":/src:ro -v "$work/linux-$arch":/out \
    "$(linux_image "$arch")" bash /src/tools/release/linux-collect.sh "/src/$build" "/out/tron2-$version-linux-$arch"
  cp "$here/linux-launcher.sh" "$top/tron2"
  chmod 755 "$top/tron2"
  cp "$here/retail-files.sh" "$top/share/"
  docker run --rm --platform "$(linux_platform "$arch")" "$(linux_image "$arch")" \
    cat /opt/ffmpeg-bink/share/ffmpeg/COPYING.LGPLv2.1 > "$top/LICENSES/FFmpeg-COPYING.LGPLv2.1"
  dxvk_licence "$top/LICENSES"
  common_licences "$top/LICENSES"
  readme "linux-$arch" > "$top/README.txt"
  COPYFILE_DISABLE=1 tar -czf "$dist/tron2-$version-linux-$arch.tar.gz" --no-xattrs --no-mac-metadata --uid 0 --gid 0 --uname root --gname root \
    -C "$work/linux-$arch" "tron2-$version-linux-$arch"
}


make_web() {
  local top="$work/web/tron2-$version-web"
  say "web: assemble $top"
  mkdir -p "$top/build" "$top/run" "$top/site" "$top/LICENSES"
  docker run --rm -v "$web_volume":/build:ro -v "$top/build":/out emscripten/emsdk:7.0.1-arm64 bash -c '
    cd /build && for f in OUT/Lithtech.mjs OUT/Lithtech.wasm OUT/libffmpeg-bink.so OUT/libffmpeg-bink.COPYING.LGPLv2.1 \
      game/client/libCShell.so game/server/libObject.lto game/clientfx/libClientFx.fxd; do
      [ -f "$f" ] || { echo "no $f in the web build" >&2; exit 1; }
      cp -p --parents "$f" /out/; [ ! -f "$f.br" ] || cp -p --parents "$f.br" /out/
    done
    grep -a -o -- "--prefix=[^[:cntrl:]]*" OUT/libffmpeg-bink.so | head -1 > /out/ffmpeg-configure.txt'
  mv "$top/build/ffmpeg-configure.txt" "$work/web-ffmpeg"
  cp platform/web/run/browser/* "$top/site/"
  cp platform/web/run/rundir.mjs platform/web/run/serve.mjs "$top/run/"
  cp "$here/web-serve.mjs" "$top/serve.mjs"
  mv "$top/build/OUT/libffmpeg-bink.COPYING.LGPLv2.1" "$top/LICENSES/FFmpeg-COPYING.LGPLv2.1"
  # The web build links mpg123 into Lithtech.wasm. Its licence text comes from the mpg123 that the macOS build links.
  local mpg123
  mpg123=$(otool -L "$macos_build/OUT/Lithtech" | awk '/libmpg123/ { print $1 }')
  [ -n "$mpg123" ] || die "the macOS build links no mpg123: its licence text is needed for the web archive"
  keg_licences "$mpg123" "$top/LICENSES" mpg123
  common_licences "$top/LICENSES"
  readme web > "$top/README.txt"
  (cd "$work/web" && zip -q -r -X "$dist/tron2-$version-web.zip" "tron2-$version-web")
}


guide="https://github.com/Mheaus/tron-2.0/blob/$version/docs/getting-started.md"

readme() {
  cat <<EOF
Tron 2.0 port $version ($1), commit $commit

This archive holds no Tron 2.0 game data. You need your own copy of Tron 2.0 for Windows,
updated to version 1.042. The guide tells you what to do, step by step:
$guide

The LICENSES folder holds the licence texts of the code in this archive.
Source: https://github.com/Mheaus/tron-2.0
EOF
}


archives=()
if wants macos-arm64; then make_macos; archives+=("$dist/tron2-$version-macos-arm64.zip"); fi
if wants linux-x86_64; then make_linux x86_64 "$x86_64_build"; archives+=("$dist/tron2-$version-linux-x86_64.tar.gz"); fi
if wants linux-arm64; then make_linux arm64 "$arm64_build"; archives+=("$dist/tron2-$version-linux-arm64.tar.gz"); fi
if wants web; then make_web; archives+=("$dist/tron2-$version-web.zip"); fi

if [ -n "${RELEASE_VIDEO:-}" ]; then
  cp "$RELEASE_VIDEO" "$dist/tron2-$version-gameplay.mp4"
fi

say "release notes"
build_info() { sed -n "s/^$2: //p" "$work/linux-$1/tron2-$version-linux-$1/share/build-info.txt" 2>/dev/null || echo "not built"; }
notes=$(cat "$here/RELEASE_NOTES.md.in")
notes=${notes//@VERSION@/$version}
notes=${notes//@COMMIT@/$commit}
notes=${notes//@GUIDE@/$guide}
notes=${notes//@MACOS_MIN@/$(cat "$work/macos-minos" 2>/dev/null || echo "not built")}
notes=${notes//@GLIBC_ARM64@/$(build_info arm64 glibc)}
notes=${notes//@GLIBC_X86_64@/$(build_info x86_64 glibc)}
notes=${notes//@DEBIAN_PACKAGES@/$(build_info arm64 debian-packages)}
notes=${notes//@FFMPEG_MACOS@/$(cat "$work/macos-ffmpeg" 2>/dev/null || echo "not built")}
notes=${notes//@FFMPEG_LINUX@/$(build_info arm64 ffmpeg-configure)}
notes=${notes//@FFMPEG_WEB@/$(cat "$work/web-ffmpeg" 2>/dev/null || echo "not built")}
printf '%s\n' "$notes" > "$dist/RELEASE_NOTES.md"

(cd "$dist" && shopt -s nullglob && shasum -a 256 -- *.zip *.tar.gz *.mp4 > SHA256SUMS)

say "retail data check against $game_dir"
"$here/check-retail.sh" "$game_dir" "${archives[@]}"

say "build machine path check"
path_strings=(-s "$HOME" -s "$(id -un)" -s "$root")
for build in "$macos_build" "$arm64_build" "$x86_64_build"; do
  [ ! -d "$build" ] || path_strings+=(-s "$(cd "$build" && pwd -P)")
done
[ "$(pwd -P)" = "$root" ] || path_strings+=(-s "$(pwd -P)")
checked=("${archives[@]}" "$dist/RELEASE_NOTES.md" "$dist/SHA256SUMS")
[ ! -f "$dist/tron2-$version-gameplay.mp4" ] || checked+=("$dist/tron2-$version-gameplay.mp4")
"$here/check-paths.sh" "${path_strings[@]}" "${checked[@]}"

say "done: $dist"
ls -l "$dist"
cat "$dist/SHA256SUMS"
