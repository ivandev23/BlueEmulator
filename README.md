# BlueEmulator

Cliente de escritorio dedicado en **C++17** que embebe el núcleo **PPSSPP (`ppsspp_libretro`)** dentro de una ventana propia con **SDL2 + OpenGL 3.3 Core** y una interfaz gráfica detallada en **Dear ImGui**, pensado para gestionar tu biblioteca PSP y ejecutar *Guilty Gear XX Accent Core Plus* con una experiencia de cliente propio.

**[Documentación oficial (GitHub Pages)](https://ivandev23.github.io/BlueEmulator/)** | **[Descargas (Releases)](https://github.com/ivandev23/BlueEmulator/releases)**

---

## Características principales

- **Lanzador dual Lista / Galería y Biblioteca PSP integrada (sin terminal ni arrastrar archivos):**
  - Escaneo automático de carpetas configuradas (por defecto `Descargas` y `games/`).
  - **Modo Galería interactivo:** cuadrícula superior izquierda con carátulas de `180×260 px`, cambio automático a Galería al conectar un mando USB/Bluetooth, y vista de detalles al tocar o pulsar `A` con la carátula del juego como fondo completo.
  - **Lectura nativa de ISOs PSP (ISO-9660 + `PARAM.SFO` + `libpng`):** extrae automáticamente el título oficial, código de disco (`ULUS10409`), versión, firmware PSP requerido, icono (`ICON0.PNG`) y fondo panorámico (`PIC1.PNG`) directamente desde cada `.iso`.
  - **Explorador de archivos y carpetas (interno + selector nativo del sistema):** navega con el explorador integrado o abre `zenity` / `kdialog` para elegir `.iso`, `.cso`, `.pbp` o añadir carpetas a la biblioteca.
  - **Gestor de estados guardados comprimidos (`BEZ1` / `zlib`):** visualiza miniaturas `16:9`, lanza o elimina cualquiera de los 5 *slots* de guardado rápido antes de iniciar la partida.
  - Opción **"Arrancar este juego automáticamente al abrir"** y pantalla de carga animada de 3 segundos.
- **Renderizado por hardware OpenGL 3.3 Core:** el núcleo PPSSPP dibuja sobre un *Framebuffer Object* (FBO) dedicado con profundidad/stencil, escalable internamente (`1440x816` / 3x por defecto) y con filtro opcional de *scanlines* CRT.
- **Audio de baja latencia:** cola estéreo SDL2 con control de volumen y acotado automático de búfer (~95 ms) para evitar desfase en juegos de lucha.
- **Soporte dual de teclado + mando USB (*hotplug*):** mapeo inmediato para estilo arcade (`WASD` + `U I J K O L`), clásico (`Flechas` + `Z X C V Q E`) y mandos Xbox/PlayStation.
- **Menú superpuesto (*Overlay*) durante la partida (`F1` o `Tab`):**
  - Guardar / cargar estados rápidos (`F5` / `F8`), reiniciar, pantalla completa (`F11`) y **"Volver a la Biblioteca"** para cambiar de juego sin cerrar la aplicación.
  - **Guía de movimientos de *Guilty Gear XX Accent Core Plus*** (mecánicas del sistema y lista de comandos por personaje).
  - Ajuste en vivo de volumen, *scanlines* CRT, opciones internas de PPSSPP y consola de diagnóstico.

---

## Vistas previas

![Vista Galería navegable](docs/images/gallery_preview.png)

![Ficha de juego con carátula de fondo](docs/images/gallery_detail_preview.png)

![Interfaz de Biblioteca y Lanzador](docs/images/launcher_preview.png)

![Vista del juego en ventana propia](docs/images/gameplay_preview.png)

![Gran Turismo a 59.9 FPS y 2400x1350 en BlueEmulator](docs/images/granturismo_preview.png)

![Menú integrado Dear ImGui](docs/images/overlay_preview.png)

---

## Estructura del proyecto

```text
BlueEmulator/
├── assets/                  # Iconos, fuentes, pantalla de carga, fondo y sonido UI
├── config/
│   ├── host.example.cfg     # Plantilla de configuración portable (para Git)
│   └── host.cfg             # Configuración local activa (carpetas, auto_boot, vídeo)
├── cores/                   # Binario ppsspp_libretro.so (descargado con setup_deps.sh)
├── docs/
│   ├── architecture.md      # Diagramas, lectura ISO-9660 y hoja de ruta Web/WASM
│   └── images/              # Capturas del lanzador, galería, juego y overlay
├── include/                 # Cabeceras C++ (config, psp_iso_reader, gl_renderer, libretro_host, input_audio, overlay_ui)
├── saves/                   # Partidas guardadas (Memstick PSP) y savestates (.stateN + .png)
├── scripts/
│   ├── blue_emulator.nsi    # Instalador NSIS para Windows x64 (.exe)
│   ├── build_deb.sh         # Empaquetado Debian (.deb) con acceso directo e icono
│   ├── build_win64.sh       # Empaquetado Windows x64 (Setup.exe + ZIP portable)
│   └── setup_deps.sh        # Script para descargar core, assets, ImGui y libretro.h
├── src/                     # Implementación en C++17 (incluye launcher_ui.cpp y psp_iso_reader.cpp)
├── system/PPSSPP/           # Assets y fuentes de PPSSPP (flash0, lang, Roboto, shaders)
├── third_party/
│   ├── audio/               # dr_mp3.h (decodificador MP3 ligero de cabecera única)
│   └── ...                  # Dear ImGui, libretro.h y SDL2 locales (setup_deps.sh)
└── Makefile
```

---

## Compilación y ejecución

### 1. Preparar dependencias (si clonas el repo limpio)
```bash
chmod +x scripts/setup_deps.sh
./scripts/setup_deps.sh
```

### 2. Compilar
```bash
make -j$(nproc)
```

### 3. Ejecutar
```bash
./blue_emulator
```

### 4. Generar paquete `.deb` (Linux) o `.exe` (Windows x64)
```bash
# Linux (.deb)
make deb
# Salida: dist/blue-emulator_1.0.0_amd64.deb

# Windows x64 (desde MSYS2 MINGW64 o compilación cruzada)
make win64
# Salidas: dist/BlueEmulator-1.0.0-win64-setup.exe y dist/BlueEmulator-1.0.0-win64-portable.zip
```
Los usuarios finales pueden instalar el `.deb` o el instalador `.exe` publicados en GitHub Releases.

Al iniciarse abrirá la **Biblioteca gráfica**, donde verás tu juego con su carátula, metadatos y botones para jugar o explorar más carpetas/ISOs. Si activas el checkbox **"Arrancar este juego automáticamente al abrir"** (o pasas `--autoboot`), en las siguientes ejecuciones entrará directo al juego.

### Opciones de línea de comandos (opcionales)
| Opción | Descripción |
| :--- | :--- |
| `--autoboot` | Inicia directamente el juego configurado en `iso_path` |
| `--iso <ruta>` | Arranca directamente un archivo `.iso` o `.cso` concreto |
| `--core <ruta>` | Ruta alternativa a `ppsspp_libretro.so` |
| `--fullscreen` / `--windowed` | Inicia en pantalla completa o ventana |
| `--scanlines` | Activa el sombreado sutil de líneas CRT |
| `--res <WxH>` | Resolución interna preferida para PPSSPP (ej. `1440x816`) |
| `--max-frames <N>` | Ejecuta `N` fotogramas y cierra limpiamente (útil para pruebas) |
| `--screenshot <ruta.ppm>` | Guarda captura al finalizar o junto a `--max-frames` |
| `--verbose` / `-v` | Imprime todos los registros del núcleo PPSSPP en consola |

---

## Controles por defecto

| Acción PSP / *Guilty Gear* | Teclado (Arcade) | Teclado (Clásico) | Mando USB |
| :--- | :--- | :--- | :--- |
| **Cruceta (Movimiento)** | `W A S D` | `Flechas` | D-Pad / Stick Izq. |
| **Cuadrado (`P` - Punch)** | `U` | `Z` | `X` (Xbox) / `□` (PS) |
| **Triángulo (`S` - Slash)** | `I` | `X` | `Y` (Xbox) / `△` (PS) |
| **Cruz (`K` - Kick)** | `J` | `C` | `A` (Xbox) / `✕` (PS) |
| **Círculo (`HS` - Heavy Slash)** | `K` | `V` | `B` (Xbox) / `○` (PS) |
| **L (`D` - Dust)** | `O` | `Q` | `LB` / `LT` |
| **R (Taunt / Macro)** | `L` | `E` | `RB` / `RT` |
| **Start / Select** | `Enter` / `Backspace` o `Shift Der.` | `Enter` / `Backspace` | `Start` / `Back` |

### Atajos de la ventana
- **`F1` o `Tab`**: Abrir / cerrar el menú superpuesto y guía de movimientos.
- **`F5` / `F8`**: Guardar / cargar estado rápido en el *slot* activo.
- **`F11` o `Alt + Enter`**: Alternar pantalla completa.
- **`F12`**: Guardar captura de pantalla en `screenshots/`.

---

## Licencias y notas legales

- **PPSSPP** (`ppsspp_libretro`) está licenciado bajo **GNU GPLv2+**. Al enlazar o distribuir un frontend junto al núcleo compilado, deben respetarse los términos de la licencia GPL y conservar los avisos de licencia de PPSSPP en `system/PPSSPP/LICENSE.TXT`.
- **Dear ImGui** y **libretro.h** usan licencias permisivas (MIT).
- Este repositorio **no incluye ni distribuye** archivos ISO ni ROMs comerciales con derechos de autor; cada usuario aporta sus propias copias locales desde su carpeta de juegos.

---

Para ver la documentación completa (arquitectura, API C++/Doxygen, rendimiento y perfiles por juego), visita **[https://ivandev23.github.io/BlueEmulator/](https://ivandev23.github.io/BlueEmulator/)** o consulta [docs/architecture.md](docs/architecture.md).
