#!/bin/bash
# Usage: tron-app.sh <build dir> <Tron 2.0 install dir> <run dir> [app path]
# Makes a Tron.app that starts the game in the run dir (make the run dir first with tron-rundir.sh).
# The bundle holds links to the build, a launcher script and an icon made from the retail Tron.exe.
# Nothing of the retail data goes into the repository.
set -euo pipefail

build=$(cd "$1" && pwd)
game=$(cd "$2" && pwd)
rundir=$(cd "$3" && pwd)
app=${4:-$(dirname "$rundir")/Tron.app}
tools=$(cd "$(dirname "$0")" && pwd)

[ -x "$rundir/Lithtech" ] || { echo "No Lithtech in $rundir: run tron-rundir.sh first" >&2; exit 1; }

rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"

# dyld resolves @executable_path through the links, so ANGLE loads from the build dir.
for f in Lithtech libEGL.dylib libGLESv2.dylib; do
  ln -s "$build/OUT/$f" "$app/Contents/MacOS/$f"
done

cat > "$app/Contents/MacOS/Tron" <<EOF
#!/bin/bash
cd "$rundir"
exec "\$(dirname "\$0")/Lithtech" -rez GameDLL.rez -rez Gamep3.rez -rez Gamep4.rez -rez gamep5.rez -rez gamep6.rez "\$@"
EOF
chmod +x "$app/Contents/MacOS/Tron"

cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>Tron 2.0</string>
  <key>CFBundleDisplayName</key><string>Tron 2.0</string>
  <key>CFBundleIdentifier</key><string>org.lithtech.tron2</string>
  <key>CFBundleExecutable</key><string>Tron</string>
  <key>CFBundleIconFile</key><string>Tron</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

# The retail Tron.exe has one 32x32 icon. sips scales it up for each size of the icon set.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
python3 -I "$tools/pe-icon.py" "$game/Tron.exe" "$work/tron.ico"
sips -s format png "$work/tron.ico" --out "$work/tron.png" >/dev/null
mkdir "$work/Tron.iconset"
for size in 16 32 128 256 512; do
  sips -z $size $size "$work/tron.png" --out "$work/Tron.iconset/icon_${size}x${size}.png" >/dev/null
  sips -z $((size * 2)) $((size * 2)) "$work/tron.png" --out "$work/Tron.iconset/icon_${size}x${size}@2x.png" >/dev/null
done
iconutil -c icns "$work/Tron.iconset" -o "$app/Contents/Resources/Tron.icns"

echo "App ready: $app"
