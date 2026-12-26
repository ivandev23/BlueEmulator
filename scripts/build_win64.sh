#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PKG_NAME="BlueEmulator"
PKG_VERSION="1.0.0"
STAGE_DIR="$ROOT_DIR/build/win64_stage/${PKG_NAME}-${PKG_VERSION}-win64"
OUT_DIR="$ROOT_DIR/dist"
OUT_ZIP="$OUT_DIR/${PKG_NAME}-${PKG_VERSION}-win64-portable.zip"
OUT_SETUP="$OUT_DIR/${PKG_NAME}-${PKG_VERSION}-win64-setup.exe"

cd "$ROOT_DIR"

# Download Windows core, native SDL2 MinGW SDK, PPSSPP system assets, libretro.h, and Dear ImGui if missing
SDL2_MINGW_VERSION="2.32.10"
SDL2_MINGW_URL="https://github.com/libsdl-org/SDL/releases/download/release-${SDL2_MINGW_VERSION}/SDL2-devel-${SDL2_MINGW_VERSION}-mingw.tar.gz"
SDL2_MINGW_PREFIX="$ROOT_DIR/third_party/sdl2-mingw/x86_64-w64-mingw32"

mkdir -p cores system third_party/libretro third_party/tmp
if [ ! -f "$SDL2_MINGW_PREFIX/bin/SDL2.dll" ]; then
  echo "[0/4] Descargando SDL2 MinGW nativo ${SDL2_MINGW_VERSION} (sin sdl2-compat/SDL3)..."
  rm -rf "$ROOT_DIR/third_party/sdl2-mingw"
  mkdir -p "$ROOT_DIR/third_party/sdl2-mingw"
  curl -fsSL "$SDL2_MINGW_URL" -o third_party/tmp/SDL2-devel-mingw.tar.gz
  tar -xzf third_party/tmp/SDL2-devel-mingw.tar.gz --strip-components=1 -C "$ROOT_DIR/third_party/sdl2-mingw"
fi

if [ ! -f "cores/ppsspp_libretro.dll" ]; then
  echo "[1/4] Descargando ppsspp_libretro.dll (Windows x64)..."
  curl -fsSL "https://buildbot.libretro.com/nightly/windows/x86_64/latest/ppsspp_libretro.dll.zip" \
    -o third_party/tmp/ppsspp_libretro.dll.zip
  unzip -o third_party/tmp/ppsspp_libretro.dll.zip -d cores/
fi

if [ ! -d "system/PPSSPP" ]; then
  echo "[2/4] Descargando system/PPSSPP..."
  curl -fsSL "https://buildbot.libretro.com/assets/system/PPSSPP.zip" -o third_party/tmp/PPSSPP.zip
  unzip -qo third_party/tmp/PPSSPP.zip -d system/
fi

if [ ! -f "third_party/libretro/libretro.h" ]; then
  echo "[3/4] Descargando libretro.h..."
  curl -fsSL "https://raw.githubusercontent.com/libretro/libretro-common/master/include/libretro.h" \
    -o third_party/libretro/libretro.h
fi

if [ ! -d "third_party/imgui" ]; then
  echo "[4/4] Clonando Dear ImGui..."
  git clone --depth 1 https://github.com/ocornut/imgui.git third_party/imgui
  rm -rf third_party/imgui/.git
fi
rm -rf third_party/tmp

rm -rf build/win64
make TARGET=win64 -j"$(nproc 2>/dev/null || echo 4)"

rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR/cores" "$STAGE_DIR/system" "$STAGE_DIR/assets" "$OUT_DIR"

cp -f "$ROOT_DIR/BlueEmulator.exe" "$STAGE_DIR/BlueEmulator.exe"
if command -v strip >/dev/null 2>&1; then
  strip --strip-unneeded "$STAGE_DIR/BlueEmulator.exe" || true
fi

cp -f "$SDL2_MINGW_PREFIX/bin/SDL2.dll" "$STAGE_DIR/SDL2.dll"
cp -f "$ROOT_DIR/cores/ppsspp_libretro.dll" "$STAGE_DIR/cores/ppsspp_libretro.dll"
cp -a "$ROOT_DIR/system/PPSSPP" "$STAGE_DIR/system/"
cp -a "$ROOT_DIR/assets/." "$STAGE_DIR/assets/"

# Bundle non-system runtime DLLs required by BlueEmulator.exe & ppsspp_libretro.dll
if command -v ldd >/dev/null 2>&1; then
  collect_dlls() {
    local target="$1"
    ldd "$target" 2>/dev/null | awk '{for(i=1;i<=NF;i++) if($i ~ /^\//) print $i}' | while read -r dll; do
      case "$dll" in
        /mingw64/*|/ucrt64/*|/mingw32/*|/usr/*)
          if [ -f "$dll" ] && [ ! -f "$STAGE_DIR/$(basename "$dll")" ]; then
            cp -f "$dll" "$STAGE_DIR/"
          fi
          ;;
      esac
    done
  }
  collect_dlls "$STAGE_DIR/BlueEmulator.exe"
  collect_dlls "$STAGE_DIR/cores/ppsspp_libretro.dll"
  # Second pass for transitive MinGW DLL dependencies
  for d in "$STAGE_DIR"/*.dll; do
    [ -f "$d" ] && collect_dlls "$d"
  done
fi

if [ -f "$STAGE_DIR/SDL3.dll" ]; then
  echo "ERROR: SDL3.dll detectado en staging; se requiere SDL2 nativo sin sdl2-compat." >&2
  exit 1
fi

echo "--- Contenido empaquetado ---"
ls -la "$STAGE_DIR"

rm -f "$OUT_ZIP" "$OUT_SETUP"
(cd "$ROOT_DIR/build/win64_stage" && zip -r -9 "$OUT_ZIP" "${PKG_NAME}-${PKG_VERSION}-win64")
echo "Portable ZIP: $OUT_ZIP ($(du -h "$OUT_ZIP" | awk '{print $1}'))"

if command -v makensis >/dev/null 2>&1; then
  WIN_STAGE="$STAGE_DIR"
  WIN_OUT="$OUT_SETUP"
  WIN_ICON="$ROOT_DIR/assets/icon.ico"
  WIN_NSI="$ROOT_DIR/scripts/blue_emulator.nsi"
  if command -v cygpath >/dev/null 2>&1; then
    WIN_STAGE="$(cygpath -w "$STAGE_DIR")"
    WIN_OUT="$(cygpath -w "$OUT_SETUP")"
    WIN_ICON="$(cygpath -w "$ROOT_DIR/assets/icon.ico")"
    WIN_NSI="$(cygpath -w "$ROOT_DIR/scripts/blue_emulator.nsi")"
  fi
  makensis -DOUT_EXE="$WIN_OUT" -DSTAGE_DIR="$WIN_STAGE" -DICON_FILE="$WIN_ICON" "$WIN_NSI"
  echo "Installer EXE: $OUT_SETUP ($(du -h "$OUT_SETUP" | awk '{print $1}'))"
else
  echo "AVISO: makensis no encontrado; solo se genero el ZIP portable."
fi
