#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PKG_NAME="blue-emulator"
PKG_VERSION="1.0.2"
ARCH="$(dpkg --print-architecture)"
STAGE_DIR="$ROOT_DIR/build/deb/${PKG_NAME}_${PKG_VERSION}_${ARCH}"
OUT_DIR="$ROOT_DIR/dist"
OUT_DEB="$OUT_DIR/${PKG_NAME}_${PKG_VERSION}_${ARCH}.deb"

cd "$ROOT_DIR"
make -j"$(nproc)"

rm -rf "$STAGE_DIR"
mkdir -p \
  "$STAGE_DIR/DEBIAN" \
  "$STAGE_DIR/opt/blueemulator/cores" \
  "$STAGE_DIR/opt/blueemulator/system" \
  "$STAGE_DIR/opt/blueemulator/assets" \
  "$STAGE_DIR/usr/bin" \
  "$STAGE_DIR/usr/share/applications" \
  "$STAGE_DIR/usr/share/icons/hicolor/256x256/apps"

install -m 0755 "$ROOT_DIR/blue_emulator" "$STAGE_DIR/opt/blueemulator/blue_emulator"
if command -v strip >/dev/null 2>&1; then
  strip --strip-unneeded "$STAGE_DIR/opt/blueemulator/blue_emulator"
fi

install -m 0755 "$ROOT_DIR/cores/ppsspp_libretro.so" "$STAGE_DIR/opt/blueemulator/cores/ppsspp_libretro.so"
cp -a "$ROOT_DIR/system/PPSSPP" "$STAGE_DIR/opt/blueemulator/system/"
cp -a "$ROOT_DIR/assets/." "$STAGE_DIR/opt/blueemulator/assets/"

# Normalize packaged permissions cleanly (0755 dirs, 0644 files unless already executable)
find "$STAGE_DIR/opt" "$STAGE_DIR/usr" -type d -exec chmod 0755 {} +
find "$STAGE_DIR/opt/blueemulator/system" "$STAGE_DIR/opt/blueemulator/assets" -type f -exec chmod 0644 {} +

ln -sf /opt/blueemulator/blue_emulator "$STAGE_DIR/usr/bin/blue-emulator"
install -m 0644 "$ROOT_DIR/assets/icon.png" \
  "$STAGE_DIR/usr/share/icons/hicolor/256x256/apps/BlueEmulator.png"

cat > "$STAGE_DIR/usr/share/applications/BlueEmulator.desktop" <<'EOF'
[Desktop Entry]
Version=1.0
Type=Application
Name=BlueEmulator
Comment=Emulador de PSP dedicado con interfaz consola
Exec=/usr/bin/blue-emulator
Icon=BlueEmulator
Terminal=false
Categories=Game;Emulator;
StartupNotify=true
StartupWMClass=BlueEmulator
EOF
chmod 0644 "$STAGE_DIR/usr/share/applications/BlueEmulator.desktop"

if command -v desktop-file-validate >/dev/null 2>&1; then
  desktop-file-validate "$STAGE_DIR/usr/share/applications/BlueEmulator.desktop"
fi

INSTALLED_KB="$(du -ks "$STAGE_DIR" | awk '{print $1}')"

cat > "$STAGE_DIR/DEBIAN/control" <<EOF
Package: $PKG_NAME
Version: $PKG_VERSION
Section: games
Priority: optional
Architecture: $ARCH
Installed-Size: $INSTALLED_KB
Depends: libc6 (>= 2.43), libsdl2-2.0-0 (>= 2.0.18), libpng16-16t64 | libpng16-16, zlib1g, libgl1, libstdc++6 (>= 15)
Recommends: zenity | kdialog
Maintainer: BlueEmulator <blueemulator@local>
Description: Emulador de PSP dedicado basado en PPSSPP Libretro
 Cliente nativo de escritorio en C++ / OpenGL con lanzador Lista/Galeria,
 pantalla de carga animada, savestates comprimidos, soporte para mando y guia visual.
EOF

cat > "$STAGE_DIR/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
exit 0
EOF
chmod 0755 "$STAGE_DIR/DEBIAN/postinst"

cat > "$STAGE_DIR/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
exit 0
EOF
chmod 0755 "$STAGE_DIR/DEBIAN/postrm"

mkdir -p "$OUT_DIR"
fakeroot dpkg-deb --build "$STAGE_DIR" "$OUT_DEB"
echo "Built package: $OUT_DEB ($(du -h "$OUT_DEB" | awk '{print $1}'))"
