#!/bin/sh
# Builds MandelF-swift.app + DMG for publishing. Usage: make-app-dmg.sh <version>
# (version must match source/MandelCore/AppVersion.swift).
# Build happens on SSD scratch: the repo lives on NAS (slow disks).
set -e
cd "$(dirname "$0")/.."
VER="${1:?usage: make-app-dmg.sh <version>}"
SCRATCH="${TMPDIR}mandel-swift-build"
# Auto-incremented build number (X.Y.Z.B scheme): bump the local counter
# and stamp it into AppVersion.build for this packaging run.
COUNTER="packaging/.build-counter"
N=0
[ -f "$COUNTER" ] && N=$(cat "$COUNTER")
N=$((N + 1))
printf '%s\n' "$N" > "$COUNTER"
echo "build number: $N"
sed -i '' -E "s/public static let build = [0-9]+/public static let build = $N/" source/MandelCore/AppVersion.swift
swift build -c release --scratch-path "$SCRATCH"
# Binary location varies with the toolchain's build-dir layout — resolve it
# instead of hardcoding (Xcode 27 puts it under out/Products/Release/).
BIN="$(swift build -c release --scratch-path "$SCRATCH" --show-bin-path)/MandelF"
STAGE="${TMPDIR}mandel-swift-stage"
APP="$STAGE/MandelF-swift.app"
DMG="MandelF-swift-$VER-arm64.dmg"

rm -rf "$STAGE" "dist/$DMG"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN" "$APP/Contents/MacOS/"
sed "s/__VERSION__/$VER/g" packaging/Info.plist > "$APP/Contents/Info.plist"
cp packaging/app.icns "$APP/Contents/Resources/AppIcon.icns"
codesign --force --deep --sign - "$APP"
codesign --verify "$APP"
mkdir -p "$STAGE"
ln -s /Applications "$STAGE/Applications"
hdiutil create -volname "MandelF-swift $VER" -srcfolder "$STAGE" -ov -format UDZO \
  "${TMPDIR}$DMG"
rm -rf "dist/MandelF-swift.app" "dist/$DMG"
cp -R "$APP" dist/
cp "${TMPDIR}$DMG" dist/
rm -rf "$STAGE" "${TMPDIR}$DMG"
ls -la dist/
