#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

mkdir -p cores system saves config third_party/libretro third_party/audio third_party/tmp

if [ ! -f third_party/audio/dr_mp3.h ]; then
  echo "[0/4] Descargando dr_mp3.h..."
  curl -fsSL "https://raw.githubusercontent.com/mackron/dr_libs/master/dr_mp3.h" -o third_party/audio/dr_mp3.h
fi

echo "[1/4] Descargando ppsspp_libretro.so..."
curl -fsSL "https://buildbot.libretro.com/nightly/linux/x86_64/latest/ppsspp_libretro.so.zip" -o third_party/tmp/ppsspp_libretro.so.zip
unzip -o third_party/tmp/ppsspp_libretro.so.zip -d cores/

echo "[2/4] Descargando assets de sistema de PPSSPP..."
curl -fsSL "https://buildbot.libretro.com/assets/system/PPSSPP.zip" -o third_party/tmp/PPSSPP.zip
unzip -qo third_party/tmp/PPSSPP.zip -d system/

echo "[3/4] Descargando libretro.h y Dear ImGui..."
curl -fsSL "https://raw.githubusercontent.com/libretro/libretro-common/master/include/libretro.h" -o third_party/libretro/libretro.h
if [ ! -d "third_party/imgui" ]; then
  git clone --depth 1 https://github.com/ocornut/imgui.git third_party/imgui
  rm -rf third_party/imgui/.git
fi

if ! pkg-config --exists sdl2 2>/dev/null; then
  echo "[4/4] Extrayendo cabeceras locales de SDL2 (libsdl2-dev no detectado en sistema)..."
  mkdir -p third_party/sdl2/include/SDL2 third_party/sdl2/lib
  (cd third_party/tmp && apt-get download libsdl2-dev >/dev/null && dpkg -x libsdl2-dev_*.deb extracted)
  cp -a third_party/tmp/extracted/usr/include/SDL2/* third_party/sdl2/include/SDL2/
  cp -a third_party/tmp/extracted/usr/include/x86_64-linux-gnu/SDL2/_real_SDL_config.h third_party/sdl2/include/SDL2/
  ln -sf /usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0 third_party/sdl2/lib/libSDL2.so
else
  echo "[4/4] SDL2 del sistema detectado via pkg-config."
fi

rm -rf third_party/tmp
if [ ! -f config/host.cfg ] && [ -f config/host.example.cfg ]; then
  cp config/host.example.cfg config/host.cfg
fi
echo "Listo. Ahora ejecuta: make -j\$(nproc) && ./blue_emulator"
