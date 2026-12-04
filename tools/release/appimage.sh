#!/bin/bash
# Runs in the AppImage build image (docker/appimage/Dockerfile). make-release.sh starts it.
# Makes the AppImage of a Linux build:
#   appimage.sh <build dir> <AppDir> <extra folder> <AppImage file>
# The AppDir has the tree of the release archive (linux-collect.sh), with the launcher as AppRun.
# lib/ holds each library that the game needs, except the libraries of the AppImage excludelist
# (glibc, libstdc++, libgcc_s, X11, ALSA...) and the Vulkan loader: the host system gives these.
# The licence text of each bundled library comes from its Ubuntu package.
# The files of <extra folder> (LICENSES/, README.txt) go to the top of the AppDir.
# It writes share/build-info.txt: the glibc and libstdc++ symbol versions that the AppImage needs.
set -euo pipefail

build=$1
appdir=$2
extra=$3
out=$4
here=$(cd "$(dirname "$0")" && pwd)

rm -rf "$appdir"
bash "$here/linux-collect.sh" "$build" "$appdir" >/dev/null
appdir=$(cd "$appdir" && pwd)
cp -R "$extra"/. "$appdir/"
cp "$here/linux-launcher.sh" "$appdir/AppRun"
chmod 755 "$appdir/AppRun"
cp "$here/retail-files.sh" "$appdir/share/"
cp "$here/appimage/tron2.desktop" "$here/appimage/tron2.svg" "$appdir/"
ln -s tron2.svg "$appdir/.DirIcon"
mkdir -p "$appdir/LICENSES"

# The Vulkan loader must match the Vulkan driver of the host, so it stays on the host too.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
{ sed 's/#.*//; s/[[:space:]]//g' /opt/appimage/excludelist | grep .; echo libvulkan.so.1; } | sort -u > "$work/exclude"

elfs() { echo "$appdir/bin/Lithtech" "$appdir"/game/*.so "$appdir"/game/Game/* "$appdir"/lib/*; }

# Copy each needed library that is not excluded, until no file of the AppDir needs a new one.
changed=1
while [ "$changed" = 1 ]; do
  changed=0
  # shellcheck disable=SC2046
  while read -r name _ path _; do
    [ -n "${path:-}" ] && [ "$path" != not ] || { echo "appimage: $name not found" >&2; exit 1; }
    case "$path" in "$appdir"/*) continue ;; esac
    ! grep -qxF "$name" "$work/exclude" || continue
    [ ! -f "$appdir/lib/$name" ] || continue
    cp -L "$path" "$appdir/lib/$name"
    chmod 644 "$appdir/lib/$name"
    real=$(realpath "$path")
    pkg=$(dpkg -S "$real" 2>/dev/null || dpkg -S "/usr$real" 2>/dev/null || dpkg -S "${real#/usr}" 2>/dev/null || true)
    [ -n "$pkg" ] || { echo "appimage: no package owns $real ($name), so its licence is unknown" >&2; exit 1; }
    pkg=${pkg%%:*}
    [ -f "/usr/share/doc/$pkg/copyright" ] || { echo "appimage: no licence text for $pkg ($name)" >&2; exit 1; }
    cp "/usr/share/doc/$pkg/copyright" "$appdir/LICENSES/$pkg-copyright"
    echo "$name $pkg" >> "$work/bundled"
    changed=1
  done < <(for f in $(elfs); do LD_LIBRARY_PATH="$appdir/lib" ldd "$f"; done | grep '=>' | sort -u)
done

# shellcheck disable=SC2046
needed=$(objdump -p $(elfs) 2>/dev/null | awk '$1 == "NEEDED" { print $2 }' | sort -u)
host=$(printf '%s\n' "$needed" | grep -xF -f "$work/exclude" | tr '\n' ' ' | sed 's/ $//')
# shellcheck disable=SC2046
symbols=$(objdump -T $(elfs) 2>/dev/null)
newest() { printf '%s\n' "$symbols" | grep -o "$1[0-9.]*" | sort -uV | tail -1; }
ffmpeg_conf=$(sed -n 's/^ffmpeg-configure: //p' "$appdir/share/build-info.txt")
{
  echo "base: $(. /etc/os-release && echo "$PRETTY_NAME")"
  echo "glibc: $(newest GLIBC_ | sed 's/^GLIBC_//')"
  echo "libstdc++: $(newest GLIBCXX_ | sed 's/^GLIBCXX_//'), $(newest CXXABI_)"
  echo "host-libraries: $host"
  echo "bundled-libraries: $(sort "$work/bundled" 2>/dev/null | awk '{ print $1 }' | tr '\n' ' ' | sed 's/ $//')"
  echo "ffmpeg-configure: $ffmpeg_conf"
} > "$appdir/share/build-info.txt"
cat "$appdir/share/build-info.txt"

# mksquashfs and the runtime make the same file as appimagetool, without its downloads.
rm -f "$work/image.squashfs"
mksquashfs "$appdir" "$work/image.squashfs" -root-owned -noappend -comp zstd -b 1M -mkfs-time 0 -all-time 0 -no-xattrs -quiet >/dev/null
cat /opt/appimage/runtime "$work/image.squashfs" > "$out"
chmod 755 "$out"
echo "appimage: $out ($(stat -c %s "$out") bytes)"
