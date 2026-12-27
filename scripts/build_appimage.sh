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
APPIMAGETOOL="$TOOLS_DIR/appimagetool-x86_64.AppImage"
if [ ! -x "$LINUXDEPLOY" ]; then
  curl -fL "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" -o "$LINUXDEPLOY"
  chmod +x "$LINUXDEPLOY"
fi
if [ ! -x "$APPIMAGETOOL" ]; then
  curl -fL "https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage" -o "$APPIMAGETOOL"
  chmod +x "$APPIMAGETOOL"
fi

export ARCH
export APPIMAGE_EXTRACT_AND_RUN=1

# Bundle library dependencies (SDL2, libpng, ...) into usr/lib.
# glibc is deliberately blacklisted by linuxdeploy: it is copied
# manually below so the AppImage also runs on hosts whose glibc is
# older than the build machine's.
"$LINUXDEPLOY" --appimage-extract-and-run \
  --appdir="$APP_DIR" \
  --executable="$APP_DIR/usr/bin/blue_emulator" \
  --desktop-file="$APP_DIR/BlueEmulator.desktop" \
  --icon-file="$APP_DIR/BlueEmulator.png"

# Bundle a copy of glibc: loader + libc/libm + NSS modules (loaded by
# libc via dlopen, must match the bundled libc) + gconv modules.
GLIBC_DIR="$APP_DIR/usr/lib/glibc"
mkdir -p "$GLIBC_DIR"
LIB_DIR=""
for candidate in /lib/x86_64-linux-gnu /usr/lib/x86_64-linux-gnu; do
  if [ -e "$candidate/ld-linux-x86-64.so.2" ]; then
    LIB_DIR="$candidate"
    break
  fi
done
if [ -z "$LIB_DIR" ]; then
  echo "ERROR: could not find ld-linux-x86-64.so.2 in /lib/x86_64-linux-gnu or /usr/lib/x86_64-linux-gnu" >&2
  exit 1
fi
for lib in ld-linux-x86-64.so.2 libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0 librt.so.1 \
           libnss_files.so.2 libnss_dns.so.2 libnss_compat.so.2; do
  if [ -e "$LIB_DIR/$lib" ]; then
    cp -L "$LIB_DIR/$lib" "$GLIBC_DIR/$lib"
  fi
done
if [ ! -x "$GLIBC_DIR/ld-linux-x86-64.so.2" ] || [ ! -e "$GLIBC_DIR/libc.so.6" ]; then
  echo "ERROR: bundled glibc copy is incomplete in $GLIBC_DIR" >&2
  exit 1
fi
chmod 0755 "$GLIBC_DIR/ld-linux-x86-64.so.2"
if [ -d "$LIB_DIR/gconv" ]; then
  cp -a "$LIB_DIR/gconv" "$GLIBC_DIR/gconv"
fi
if [ -f /usr/lib/locale/locale-archive ]; then
  mkdir -p "$GLIBC_DIR/locale"
  cp -a /usr/lib/locale/locale-archive "$GLIBC_DIR/locale/locale-archive"
fi

# AppRun launches the app through the bundled loader against the bundled
# glibc: the host loader cannot be mixed with a copied libc, and forcing
# the bundled pair makes the AppImage independent of the host glibc
# version (the kernel is the only remaining floor).
# NOTE: linuxdeploy may leave AppRun as a symlink to the binary, so it
# must be removed first or the heredoc below would overwrite the binary.
rm -f "$APP_DIR/AppRun"
cat > "$APP_DIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
GLIBC_LIB="$HERE/usr/lib/glibc"
exec "$GLIBC_LIB/ld-linux-x86-64.so.2" \
  --library-path "$GLIBC_LIB:$HERE/usr/lib:/lib/x86_64-linux-gnu:/usr/lib/x86_64-linux-gnu" \
  "$HERE/usr/bin/blue_emulator" "$@"
EOF
chmod +x "$APP_DIR/AppRun"

"$APPIMAGETOOL" --appimage-extract-and-run "$APP_DIR" "$OUT_FILE"
chmod +x "$OUT_FILE"
echo "Built AppImage: $OUT_FILE ($(du -h "$OUT_FILE" | awk '{print $1}'))"
