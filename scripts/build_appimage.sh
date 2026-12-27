#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PKG_NAME="BlueEmulator"
PKG_VERSION="1.0.0"
ARCH="x86_64"

APP_DIR="$ROOT_DIR/build/appimage/AppDir"
TOOLS_DIR="$ROOT_DIR/build/appimage/tools"
OUT_DIR="$ROOT_DIR/dist"
OUT_FILE="$OUT_DIR/${PKG_NAME}-${PKG_VERSION}-${ARCH}.AppImage"

cd "$ROOT_DIR"

for required in "$ROOT_DIR/blue_emulator" "$ROOT_DIR/cores/ppsspp_libretro.so" "$ROOT_DIR/system/PPSSPP" "$ROOT_DIR/assets"; do
  if [ ! -e "$required" ]; then
    echo "ERROR: missing $required (run scripts/setup_deps.sh and make first)" >&2
    exit 1
  fi
done

rm -rf "$APP_DIR"
mkdir -p \
  "$APP_DIR/usr/bin" \
  "$APP_DIR/cores" \
  "$APP_DIR/system" \
  "$APP_DIR/assets" \
  "$APP_DIR/usr/share/applications" \
  "$APP_DIR/usr/share/icons/hicolor/256x256/apps" \
  "$TOOLS_DIR" \
  "$OUT_DIR"

install -m 0755 "$ROOT_DIR/blue_emulator" "$APP_DIR/usr/bin/blue_emulator"
if command -v strip >/dev/null 2>&1; then
  strip --strip-unneeded "$APP_DIR/usr/bin/blue_emulator"
fi
install -m 0755 "$ROOT_DIR/cores/ppsspp_libretro.so" "$APP_DIR/cores/ppsspp_libretro.so"
cp -a "$ROOT_DIR/system/PPSSPP" "$APP_DIR/system/"
cp -a "$ROOT_DIR/assets/." "$APP_DIR/assets/"

find "$APP_DIR/cores" "$APP_DIR/system" "$APP_DIR/assets" -type d -exec chmod 0755 {} +
find "$APP_DIR/system" "$APP_DIR/assets" -type f -exec chmod 0644 {} +

cat > "$APP_DIR/BlueEmulator.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=BlueEmulator
Comment=Emulador de PSP dedicado con interfaz consola
Exec=blue_emulator
Icon=BlueEmulator
Terminal=false
Categories=Game;Emulator;
StartupNotify=true
StartupWMClass=BlueEmulator
EOF
cp "$APP_DIR/BlueEmulator.desktop" "$APP_DIR/usr/share/applications/BlueEmulator.desktop"
install -m 0644 "$ROOT_DIR/assets/icon.png" "$APP_DIR/usr/share/icons/hicolor/256x256/apps/BlueEmulator.png"
install -m 0644 "$ROOT_DIR/assets/icon.png" "$APP_DIR/BlueEmulator.png"
ln -sf BlueEmulator.png "$APP_DIR/.DirIcon"

LINUXDEPLOY="$TOOLS_DIR/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_PLUGIN="$TOOLS_DIR/linuxdeploy-plugin-appimage-x86_64.AppImage"
if [ ! -x "$LINUXDEPLOY" ]; then
  curl -fL "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" -o "$LINUXDEPLOY"
  chmod +x "$LINUXDEPLOY"
fi
if [ ! -x "$LINUXDEPLOY_PLUGIN" ]; then
  curl -fL "https://github.com/linuxdeploy/linuxdeploy-plugin-appimage/releases/download/continuous/linuxdeploy-plugin-appimage-x86_64.AppImage" -o "$LINUXDEPLOY_PLUGIN"
  chmod +x "$LINUXDEPLOY_PLUGIN"
fi

export ARCH
export APPIMAGE_EXTRACT_AND_RUN=1
"$LINUXDEPLOY" --appimage-extract-and-run \
  --appdir="$APP_DIR" \
  --executable="$APP_DIR/usr/bin/blue_emulator" \
  --desktop-file="$APP_DIR/BlueEmulator.desktop" \
  --icon-file="$APP_DIR/BlueEmulator.png" \
  --output=appimage

GENERATED="$(find "$ROOT_DIR" -maxdepth 1 -name "${PKG_NAME}*.AppImage" -printf "%T@ %p\n" | sort -nr | head -n1 | cut -d' ' -f2-)"
if [ -z "$GENERATED" ] || [ ! -f "$GENERATED" ]; then
  echo "ERROR: linuxdeploy did not produce an AppImage in $ROOT_DIR" >&2
  exit 1
fi
mv -f "$GENERATED" "$OUT_FILE"
chmod +x "$OUT_FILE"
echo "Built AppImage: $OUT_FILE ($(du -h "$OUT_FILE" | awk '{print $1}'))"
