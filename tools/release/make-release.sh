#!/bin/bash
# Usage: tools/release/make-release.sh <version>
# Builds the release archives of Tron 2.0 into dist/<version>/:
#   tron2-<version>-macos-arm64.zip        a self-contained Tron.app (on an Apple Silicon Mac)
#   tron2-<version>-linux-x86_64.tar.gz    the Linux build (Docker image $LINUX_IMAGE_X86_64)
#   tron2-<version>-linux-arm64.tar.gz     the Linux build (Docker image $LINUX_IMAGE_ARM64)
#   tron2-<version>-linux-x86_64.AppImage  one file for Linux with glibc 2.35 or later (Docker image $APPIMAGE_IMAGE_X86_64)
#   tron2-<version>-linux-arm64.AppImage   the same for arm64 (Docker image $APPIMAGE_IMAGE_ARM64)
#   tron2-<version>-web.zip                the browser build and a small local server
#   SHA256SUMS, RELEASE_NOTES.md
# Each target first brings its build up to date (ninja, in Docker for Linux and the browser).
# No archive holds retail data: the player brings their own Tron 2.0 files.
#
# RELEASE_STEP:
#   all (default)  build and package RELEASE_TARGETS, then finish. One machine makes the whole release.
#   parts          build and package RELEASE_TARGETS into dist/<version>/, with their metadata in dist/<version>/meta/.
#                  Each runner of .github/workflows/release.yml does this step for its own platform.
#   finish         write RELEASE_NOTES.md and SHA256SUMS from the archives and the metadata in dist/<version>/.
#                  The archives of all parts must come from the same commit.
# Each step ends with two checks of its files. It fails if one fails:
#   check-retail.sh: no archive holds retail data (the SHA-256 list $RETAIL_SHA256, no retail data needed);
#   check-paths.sh: no file holds a path or the name of the build machine.
#
# Environment:
#   RELEASE_TARGETS      the archives to make (default: "macos-arm64 linux-x86_64 linux-arm64 appimage-x86_64
#                        appimage-arm64 web")
#   MACOS_BUILD          the macOS build dir (build-macos-release)
#   MACOS_MIN            the oldest macOS that the app supports (15.0). Every Mach-O of the app must have this
#                        minos, the Homebrew libraries too. The CI release meets it (Homebrew of the macos-15
#                        runner). Homebrew built on a newer Mac gives a newer minos: use MACOS_MIN=<that version>
#                        for a local test package only.
#   LINUX_X86_64_BUILD, LINUX_ARM64_BUILD        the Linux build dirs (build-tron, build-tron-arm64)
#   APPIMAGE_X86_64_BUILD, APPIMAGE_ARM64_BUILD  the AppImage build dirs (build-appimage, build-appimage-arm64)
#   LINUX_IMAGE_X86_64, LINUX_IMAGE_ARM64        the images of docker/linux (lithtech-tron-build, lithtech-tron-build:arm64)
#   APPIMAGE_IMAGE_X86_64, APPIMAGE_IMAGE_ARM64  the images of docker/appimage (lithtech-tron-appimage[:arm64])
#   WEB_BUILD_VOLUME     the Docker volume of the browser build (web-engine-build)
#   RETAIL_SHA256        the SHA-256 list of the retail files (tools/release/retail-sha256.txt), or a retail folder
#   RELEASE_PATH_STRINGS more strings for check-paths.sh, separated by spaces (for example the home folders of other runners)
#   RELEASE_NO_BUILD=1   package the build dirs as they are
#   RELEASE_VIDEO        an MP4 to add to the release as tron2-<version>-gameplay.mp4 (finish)
#   RELEASE_ALLOW_DIRTY=1  allow uncommitted changes (the archives then do not match a commit)
set -euo pipefail

version=${1:?usage: make-release.sh <version>}
root=$(cd "$(dirname "$0")/../.." && pwd)
here="$root/tools/release"
cd "$root"
step=${RELEASE_STEP:-all}
macos_build=${MACOS_BUILD:-build-macos-release}
macos_min=${MACOS_MIN:-15.0}
web_volume=${WEB_BUILD_VOLUME:-web-engine-build}
retail_sha256=${RETAIL_SHA256:-$here/retail-sha256.txt}
targets=${RELEASE_TARGETS:-macos-arm64 linux-x86_64 linux-arm64 appimage-x86_64 appimage-arm64 web}
emsdk_image=emscripten/emsdk:7.0.1-arm64
dist="$root/dist/$version"
meta="$dist/meta"

say() { echo "make-release: $*"; }
die() { echo "make-release: $*" >&2; exit 1; }
wants() { [[ " $targets " == *" $1 "* ]]; }

case "$step" in all|parts|finish) ;; *) die "RELEASE_STEP must be all, parts or finish, not $step" ;; esac
if [ -n "$(git status --porcelain --untracked-files=no)" ] && [ "${RELEASE_ALLOW_DIRTY:-}" != 1 ]; then
  die "the work tree has uncommitted changes: commit them first, or set RELEASE_ALLOW_DIRTY=1"
fi
[ -e "$retail_sha256" ] || die "no retail SHA-256 list $retail_sha256 (tools/release/retail-sha256.sh writes it)"
commit=$(tools/build/git-commit.sh)
say "version $version, commit $commit, step $step, targets: $targets"

if [ "$step" != finish ]; then
  rm -rf "$dist"
fi
mkdir -p "$dist" "$meta"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# On a Linux host, the containers run as the user: the files that they write in the work tree stay the user's.
docker_user=()
[ "$(uname -s)" != Linux ] || docker_user=(--user "$(id -u):$(id -g)" -e HOME=/tmp)
# The compiler cache of CI (.github/workflows/build.yml). An unset variable stays unset in the container.
ccache_env=(-e CCACHE_DIR -e CCACHE_BASEDIR -e CCACHE_MAXSIZE -e CMAKE_C_COMPILER_LAUNCHER -e CMAKE_CXX_COMPILER_LAUNCHER)

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }

# A .tar.gz of one folder, with root as the owner of each file and no macOS metadata.
tar_root() {
  local archive=$1 dir=$2 name=$3
  if tar --version 2>/dev/null | grep -q 'GNU tar'; then
    tar -czf "$archive" --owner=root:0 --group=root:0 --no-xattrs -C "$dir" "$name"
  else
    COPYFILE_DISABLE=1 tar -czf "$archive" --no-xattrs --no-mac-metadata --uid 0 --gid 0 --uname root --gname root \
      -C "$dir" "$name"
  fi
}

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

# SDL3 for sdl2-compat, as Contents/MacOS/libSDL3.dylib: sdl2-compat looks for @loader_path/libSDL3.dylib first.
bundle_sdl3() {
  local to=$1 licences=$2 sdl3
  sdl3="$(brew --prefix sdl3 2>/dev/null)/lib/libSDL3.0.dylib"
  [ -f "$sdl3" ] || die "sdl2-compat needs SDL3, and there is no $sdl3 (brew install sdl3)"
  cp -L "$sdl3" "$to/libSDL3.dylib"
  chmod 644 "$to/libSDL3.dylib"
  int -id @rpath/libSDL3.dylib "$to/libSDL3.dylib"
  keg_licences "$sdl3" "$licences" SDL3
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

# The dxvk-native licence, from the source tarball of the tag that the Linux images build.
# The macOS build downloads that tarball too; without it, the function downloads it.
dxvk_licence() {
  local tarball="$macos_build/_deps/dxvk-native-1.9.2b.tar.gz"
  if [ ! -f "$tarball" ]; then
    tarball="$work/dxvk-native-1.9.2b.tar.gz"
    [ -f "$tarball" ] ||
      curl -fsSL -o "$tarball" https://github.com/Joshua-Ashton/dxvk-native/archive/refs/tags/native-1.9.2b.tar.gz
  fi
  echo "cc8779310632793f8ef3e9111584bcf3260d82f447ebed83dee91acf5af7ae71  $tarball" | sha256 -c - >/dev/null ||
    die "$tarball does not have the SHA-256 of dxvk-native native-1.9.2b"
  tar -xzOf "$tarball" dxvk-native-native-1.9.2b/LICENSE > "$1/dxvk-native-LICENSE"
}

# The minimum macOS version of a Mach-O file.
macho_minos() {
  vtool -show-build "$1" 2>/dev/null | awk '$1 == "minos" { print $2; exit }'
}

linux_image() { if [ "$1" = arm64 ]; then echo "${LINUX_IMAGE_ARM64:-lithtech-tron-build:arm64}"; else echo "${LINUX_IMAGE_X86_64:-lithtech-tron-build}"; fi; }
appimage_image() { if [ "$1" = arm64 ]; then echo "${APPIMAGE_IMAGE_ARM64:-lithtech-tron-appimage:arm64}"; else echo "${APPIMAGE_IMAGE_X86_64:-lithtech-tron-appimage}"; fi; }
linux_platform() { [ "$1" = arm64 ] && echo linux/arm64 || echo linux/amd64; }
linux_build() { if [ "$1" = arm64 ]; then echo "${LINUX_ARM64_BUILD:-build-tron-arm64}"; else echo "${LINUX_X86_64_BUILD:-build-tron}"; fi; }
appimage_build() { if [ "$1" = arm64 ]; then echo "${APPIMAGE_ARM64_BUILD:-build-appimage-arm64}"; else echo "${APPIMAGE_X86_64_BUILD:-build-appimage}"; fi; }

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


build_macos() {
  say "build macOS ($macos_build)"
  # The FFmpeg build of CMake reads the target from the environment.
  export MACOSX_DEPLOYMENT_TARGET=$macos_min
  [ -f "$macos_build/build.ninja" ] ||
    cmake -S . -B "$macos_build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET="$macos_min"
  ninja -C "$macos_build"
}

build_linux() {
  local arch=$1 build
  build=$(linux_build "$arch")
  say "build Linux $arch ($build)"
  docker run --rm --platform "$(linux_platform "$arch")" ${docker_user[@]+"${docker_user[@]}"} "${ccache_env[@]}" -e LT_GIT_COMMIT="$commit" -v "$root":/src -w /src \
    "$(linux_image "$arch")" bash -c "[ -f $build/build.ninja ] || cmake -S . -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release
      ninja -C $build"
}

build_appimage() {
  local arch=$1 build
  build=$(appimage_build "$arch")
  say "build the AppImage $arch ($build)"
  docker run --rm --platform "$(linux_platform "$arch")" ${docker_user[@]+"${docker_user[@]}"} "${ccache_env[@]}" -e LT_GIT_COMMIT="$commit" -v "$root":/src -w /src \
    "$(appimage_image "$arch")" tools/release/appimage-build.sh "$build"
}

build_web() {
  say "build the browser version (volume $web_volume)"
  WEB_BUILD_VOLUME=$web_volume platform/web/build.sh
}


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
            libSDL2*)
              keg_licences "$dep" "$top/LICENSES" SDL2
              # The Homebrew sdl2 is sdl2-compat: it opens SDL3 with dlopen at start, so otool does not show SDL3.
              # Without SDL3 the app stops at start with an SDL error dialog.
              if grep -q sdl2-compat "$dep"; then
                say "macOS: $base is sdl2-compat, so the bundle also gets SDL3"
                bundle_sdl3 "$macos" "$top/LICENSES"
              fi
              ;;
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
  local newer=()
  for f in "$macos"/Lithtech "$macos"/*.dylib "$res"/game/*.so "$res"/game/Game/*; do
    m=$(macho_minos "$f")
    [ -n "$m" ] || die "no minimum macOS version in $f"
    [ "$(printf '%s\n%s\n' "$minos" "$m" | sort -V | tail -1)" = "$minos" ] || minos=$m
    [ "$(printf '%s\n%s\n' "$macos_min" "$m" | sort -V | tail -1)" = "$macos_min" ] || newer+=("$(basename "$f") ($m)")
  done
  if [ ${#newer[@]} -gt 0 ]; then
    die "these files need a macOS newer than $macos_min: ${newer[*]}. Homebrew libraries built on this Mac follow its macOS: the official macOS app comes from the release workflow, or set MACOS_MIN=$minos for a local test package"
  fi
  [ "$minos" = "$macos_min" ] || die "the app needs macOS $minos, not $macos_min: build $macos_build with MACOS_MIN"
  echo "$minos" > "$meta/macos-minos"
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
  grep -a -o -- '--prefix=[^[:cntrl:]]*' "$macos"/libavutil.*.dylib | head -1 | sed 's/^[^:]*://' > "$meta/macos-ffmpeg"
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


# The licence texts and the README of a Linux archive or AppImage.
linux_extras() {
  local arch=$1 kind=$2 to=$3
  mkdir -p "$to/LICENSES"
  docker run --rm --platform "$(linux_platform "$arch")" "$4" \
    cat /opt/ffmpeg-bink/share/ffmpeg/COPYING.LGPLv2.1 > "$to/LICENSES/FFmpeg-COPYING.LGPLv2.1"
  dxvk_licence "$to/LICENSES"
  common_licences "$to/LICENSES"
  readme "$kind" > "$to/README.txt"
}

make_linux() {
  local arch=$1 top
  top="$work/linux-$arch/tron2-$version-linux-$arch"
  say "Linux $arch: assemble $top"
  mkdir -p "$work/linux-$arch"
  docker run --rm --platform "$(linux_platform "$arch")" ${docker_user[@]+"${docker_user[@]}"} -v "$root":/src:ro -v "$work/linux-$arch":/out \
    "$(linux_image "$arch")" bash /src/tools/release/linux-collect.sh "/src/$(linux_build "$arch")" "/out/tron2-$version-linux-$arch"
  cp "$here/linux-launcher.sh" "$top/tron2"
  chmod 755 "$top/tron2"
  cp "$here/retail-files.sh" "$top/share/"
  linux_extras "$arch" "linux-$arch" "$top" "$(linux_image "$arch")"
  cp "$top/share/build-info.txt" "$meta/build-info-linux-$arch.txt"
  tar_root "$dist/tron2-$version-linux-$arch.tar.gz" "$work/linux-$arch" "tron2-$version-linux-$arch"
}

make_appimage() {
  local arch=$1 dir="$work/appimage-$arch" file="tron2-$version-linux-$arch.AppImage"
  say "AppImage $arch: assemble $dir/AppDir"
  mkdir -p "$dir/extra"
  linux_extras "$arch" "linux-$arch AppImage" "$dir/extra" "$(appimage_image "$arch")"
  docker run --rm --platform "$(linux_platform "$arch")" ${docker_user[@]+"${docker_user[@]}"} -v "$root":/src:ro -v "$dir":/out -w /src \
    "$(appimage_image "$arch")" bash tools/release/appimage.sh "$(appimage_build "$arch")" /out/AppDir /out/extra "/out/$file"
  cp "$dir/AppDir/share/build-info.txt" "$meta/build-info-appimage-$arch.txt"
  mv "$dir/$file" "$dist/$file"
}

make_web() {
  local top="$work/web/tron2-$version-web"
  say "web: assemble $top"
  mkdir -p "$top/build" "$top/run" "$top/site" "$top/LICENSES"
  docker run --rm ${docker_user[@]+"${docker_user[@]}"} -v "$web_volume":/build:ro -v "$top/build":/out -v "$root":/src:ro "$emsdk_image" bash -c '
    set -e
    cd /build && for f in OUT/Lithtech.mjs OUT/Lithtech.wasm OUT/libffmpeg-bink.so OUT/libffmpeg-bink.COPYING.LGPLv2.1 \
      game/client/libCShell.so game/server/libObject.lto game/clientfx/libClientFx.fxd; do
      [ -f "$f" ] || { echo "no $f in the web build" >&2; exit 1; }
      cp -p --parents "$f" /out/; [ ! -f "$f.br" ] || cp -p --parents "$f.br" /out/
    done
    grep -a -o -- "--prefix=[^[:cntrl:]]*" OUT/libffmpeg-bink.so | head -1 > /out/ffmpeg-configure.txt
    # The web build links mpg123 into Lithtech.wasm: its licence text comes from the same source tarball.
    /src/platform/web/scripts/fetch-mpg123.sh /tmp/mpg123
    tar -xjOf /tmp/mpg123/mpg123-1.33.7.tar.bz2 mpg123-1.33.7/COPYING > /out/mpg123-COPYING'
  mv "$top/build/ffmpeg-configure.txt" "$meta/web-ffmpeg"
  mv "$top/build/mpg123-COPYING" "$top/LICENSES/mpg123-COPYING"
  cp platform/web/run/browser/* "$top/site/"
  cp platform/web/run/rundir.mjs platform/web/run/serve.mjs "$top/run/"
  cp "$here/web-serve.mjs" "$top/serve.mjs"
  mv "$top/build/OUT/libffmpeg-bink.COPYING.LGPLv2.1" "$top/LICENSES/FFmpeg-COPYING.LGPLv2.1"
  common_licences "$top/LICENSES"
  readme web > "$top/README.txt"
  (cd "$work/web" && zip -q -r -X "$dist/tron2-$version-web.zip" "tron2-$version-web")
}


# The checks of the release files: no retail data, no path or name of the build machine.
check_files() {
  local archives=() files=() f build strings
  for f in "$@"; do
    case "$f" in *.zip|*.tar.gz|*.AppImage) archives+=("$f") ;; esac
    files+=("$f")
  done
  if [ ${#archives[@]} -gt 0 ]; then
    say "retail data check against $retail_sha256"
    "$here/check-retail.sh" "$retail_sha256" "${archives[@]}"
  fi
  say "build machine path check"
  strings=(-s "$HOME" -s "$root")
  if [ "${GITHUB_ACTIONS:-}" = true ] && [ "$(id -un)" = runner ]; then
    # Emscripten code holds "MainLoop.runner". The home folders of the runners cover their user name.
    say "GitHub runner: the check looks for /home/runner and /Users/runner, not for the user name runner"
    strings+=(-s /home/runner -s /Users/runner)
  else
    strings+=(-s "$(id -un)")
  fi
  for build in "$macos_build" "$(linux_build x86_64)" "$(linux_build arm64)" "$(appimage_build x86_64)" "$(appimage_build arm64)"; do
    [ ! -d "$build" ] || strings+=(-s "$(cd "$build" && pwd -P)")
  done
  [ "$(pwd -P)" = "$root" ] || strings+=(-s "$(pwd -P)")
  for f in ${RELEASE_PATH_STRINGS:-}; do strings+=(-s "$f"); done
  "$here/check-paths.sh" "${strings[@]}" "${files[@]}"
}


if [ "$step" != finish ]; then
  produced=()
  if wants macos-arm64; then
    [ "${RELEASE_NO_BUILD:-}" = 1 ] || build_macos
    make_macos
    produced+=("$dist/tron2-$version-macos-arm64.zip")
  fi
  for arch in x86_64 arm64; do
    if wants "linux-$arch"; then
      [ "${RELEASE_NO_BUILD:-}" = 1 ] || build_linux "$arch"
      make_linux "$arch"
      produced+=("$dist/tron2-$version-linux-$arch.tar.gz")
    fi
    if wants "appimage-$arch"; then
      [ "${RELEASE_NO_BUILD:-}" = 1 ] || build_appimage "$arch"
      make_appimage "$arch"
      produced+=("$dist/tron2-$version-linux-$arch.AppImage")
    fi
  done
  if wants web; then
    [ "${RELEASE_NO_BUILD:-}" = 1 ] || build_web
    make_web
    produced+=("$dist/tron2-$version-web.zip")
  fi
  [ ${#produced[@]} -gt 0 ] || die "no known target in RELEASE_TARGETS: $targets"
  echo "$commit" > "$meta/commit-$(echo "$targets" | tr ' ' '\n' | grep . | head -1)"
  if [ "$step" = parts ]; then
    check_files "${produced[@]}"
    say "done: $dist"
    ls -l "$dist"
    exit 0
  fi
fi


# finish: the release notes and SHA256SUMS of every archive in $dist.
shopt -s nullglob
archives=("$dist"/*.zip "$dist"/*.tar.gz "$dist"/*.AppImage)
shopt -u nullglob
[ ${#archives[@]} -gt 0 ] || die "no archive in $dist"
for f in "$meta"/commit-*; do
  [ "$(cat "$f")" = "$commit" ] || die "$(basename "$f") was made from commit $(cat "$f"), not $commit"
done

if [ -n "${RELEASE_VIDEO:-}" ]; then
  cp "$RELEASE_VIDEO" "$dist/tron2-$version-gameplay.mp4"
fi

say "release notes"
info() { sed -n "s/^$2: //p" "$meta/build-info-$1.txt" 2>/dev/null | grep . || echo "not built"; }
value() { cat "$meta/$1" 2>/dev/null | grep . || echo "not built"; }
notes=$(cat "$here/RELEASE_NOTES.md.in")
notes=${notes//@VERSION@/$version}
notes=${notes//@COMMIT@/$commit}
notes=${notes//@GUIDE@/$guide}
notes=${notes//@MACOS_MIN@/$(value macos-minos)}
notes=${notes//@GLIBC_ARM64@/$(info linux-arm64 glibc)}
notes=${notes//@GLIBC_X86_64@/$(info linux-x86_64 glibc)}
notes=${notes//@GLIBC_APPIMAGE_ARM64@/$(info appimage-arm64 glibc)}
notes=${notes//@GLIBC_APPIMAGE_X86_64@/$(info appimage-x86_64 glibc)}
notes=${notes//@APPIMAGE_BASE@/$(info appimage-x86_64 base)}
notes=${notes//@APPIMAGE_HOST_LIBRARIES@/$(info appimage-x86_64 host-libraries)}
notes=${notes//@DEBIAN_PACKAGES@/$(info linux-arm64 debian-packages)}
notes=${notes//@FFMPEG_MACOS@/$(value macos-ffmpeg)}
notes=${notes//@FFMPEG_LINUX@/$(info linux-arm64 ffmpeg-configure)}
notes=${notes//@FFMPEG_WEB@/$(value web-ffmpeg)}
printf '%s\n' "$notes" > "$dist/RELEASE_NOTES.md"

(cd "$dist" && shopt -s nullglob && sha256 -- *.zip *.tar.gz *.AppImage *.mp4 > SHA256SUMS)

checked=("${archives[@]}" "$dist/RELEASE_NOTES.md" "$dist/SHA256SUMS")
[ ! -f "$dist/tron2-$version-gameplay.mp4" ] || checked+=("$dist/tron2-$version-gameplay.mp4")
check_files "${checked[@]}"

say "done: $dist"
ls -l "$dist"
cat "$dist/SHA256SUMS"
