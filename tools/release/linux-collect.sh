#!/bin/bash
# Runs in the lithtech-tron-build image (make-release.sh starts it).
# Copies a Linux build into a release folder, with the libraries that the image built itself
# (dxvk-native, FFmpeg). The other libraries come from Debian packages: the script lists them.
#   linux-collect.sh <build dir> <release folder>
# It writes share/build-info.txt: the Debian packages, the newest glibc symbol version, the FFmpeg configure line.
set -euo pipefail

build=$1
out=$2
mkdir -p "$out/bin" "$out/game/Game" "$out/lib" "$out/share"
out=$(cd "$out" && pwd)
cp "$build/OUT/Lithtech" "$out/bin/"
cp "$build/game/res/client/libCRes.so" "$build/game/res/server/libSRes.so" "$build/game/client/libCShell.so" \
  "$build/engine/libs/ServerDir/libServerDir.so" "$out/game/"
cp "$build/game/server/libObject.lto" "$build/game/clientfx/libClientFx.fxd" "$out/game/Game/"

# True if a file of the release (bin, game, lib) names the library in its NEEDED entries.
needed_by_release() {
  objdump -p "$out/bin/Lithtech" "$out"/game/*.so "$out"/game/Game/* "$out"/lib/* 2>/dev/null |
    awk '$1 == "NEEDED" { print $2 }' | grep -qx "$1"
}

elfs=("$out/bin/Lithtech" "$out"/game/*.so "$out"/game/Game/*)
packages=()
# Pass 1 copies the libraries of the image, pass 2 lists the packages: it needs the NEEDED entries of those copies.
for pass in 1 2; do
for elf in "${elfs[@]}"; do
  while read -r name _ path _; do
    [ -n "${path:-}" ] && [ "$path" != "not" ] || continue
    case "$path" in
      "$out"/*) ;;
      /opt/ffmpeg-bink/*|/usr/local/*) [ -f "$out/lib/$name" ] || cp -L "$path" "$out/lib/$name" ;;
      *)
        [ "$pass" = 2 ] || continue
        real=$(realpath "$path")
        pkg=$(dpkg -S "$real" 2>/dev/null || dpkg -S "/usr$real" 2>/dev/null || dpkg -S "${real#/usr}" 2>/dev/null || true)
        [ -n "$pkg" ] || { echo "linux-collect: no Debian package owns $real ($name)" >&2; exit 1; }
        # Only the direct needs of the release files: apt installs the rest with them.
        if needed_by_release "$name"; then packages+=("${pkg%%:*}"); fi
        ;;
    esac
  done < <(LD_LIBRARY_PATH="$out/lib" ldd "$elf" | grep '=>')
done
done
if LD_LIBRARY_PATH="$out/lib" ldd "${elfs[@]}" "$out"/lib/* | grep -q 'not found'; then
  echo "linux-collect: a library is missing" >&2
  exit 1
fi

glibc=$(objdump -T "${elfs[@]}" "$out"/lib/* | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
ffmpeg_conf=$(grep -a -o -- '--prefix=[^[:cntrl:]]*' "$out"/lib/libavutil.so.* | head -1 | sed 's/^[^:]*://')
{
  echo "debian-packages: $(printf '%s\n' "${packages[@]}" | sort -u | tr '\n' ' ' | sed 's/ $//')"
  echo "glibc: ${glibc#GLIBC_}"
  echo "ffmpeg-configure: $ffmpeg_conf"
  echo "debian: $(cat /etc/debian_version)"
} > "$out/share/build-info.txt"
cat "$out/share/build-info.txt"
