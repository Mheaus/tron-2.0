# Unpacks a release file into a folder. check-retail.sh and check-paths.sh source this file.
#   unpack <file> <folder>
# .zip, .tar.gz and .AppImage files are unpacked. Any other file is copied into the folder.
# An AppImage is an ELF runtime followed by a SquashFS image. If the host has no unsquashfs,
# it runs in Docker, in the image $UNSQUASHFS_IMAGE (default: the AppImage build image).

# Prints the byte offset of the SquashFS image: the end of the section header table of the runtime (ELF64).
appimage_offset() {
  local shoff shentsize shnum
  shoff=$(od -An -t u8 -j 40 -N 8 "$1" | tr -d ' ')
  shentsize=$(od -An -t u2 -j 58 -N 2 "$1" | tr -d ' ')
  shnum=$(od -An -t u2 -j 60 -N 2 "$1" | tr -d ' ')
  echo $((shoff + shentsize * shnum))
}

unpack() {
  local file=$1 dir=$2 offset abs user
  mkdir -p "$dir"
  case "$file" in
    *.zip)
      if command -v ditto >/dev/null; then ditto -x -k "$file" "$dir"; else unzip -q "$file" -d "$dir"; fi
      ;;
    *.tar.gz) tar -xzf "$file" -C "$dir" ;;
    *.AppImage)
      offset=$(appimage_offset "$file")
      [ "$(od -An -c -j "$offset" -N 4 "$file" | tr -d ' ')" = hsqs ] || { echo "unpack: no SquashFS image in $file" >&2; return 1; }
      if command -v unsquashfs >/dev/null; then
        unsquashfs -q -n -f -o "$offset" -d "$dir" "$file" >/dev/null
      else
        abs=$(cd "$(dirname "$file")" && pwd)/$(basename "$file")
        user=()
        [ "$(uname -s)" != Linux ] || user=(--user "$(id -u):$(id -g)")
        docker run --rm ${user[@]+"${user[@]}"} -v "$abs":/in.AppImage:ro -v "$(cd "$dir" && pwd)":/out \
          "${UNSQUASHFS_IMAGE:-lithtech-tron-appimage:arm64}" \
          unsquashfs -q -n -f -o "$offset" -d /out /in.AppImage >/dev/null
      fi
      ;;
    *) cp "$file" "$dir/" ;;
  esac
}
