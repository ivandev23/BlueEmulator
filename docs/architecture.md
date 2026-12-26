# Arquitectura técnica de BlueEmulator

Este documento describe cómo **BlueEmulator** integra el emulador **PPSSPP** dentro de una aplicación nativa propia en **C++17**, cómo extrae carátulas y metadatos directamente de las ISOs PSP para alimentar el lanzador gráfico y qué decisiones permiten evolucionar el proyecto hacia **WebAssembly** en una fase futura.

---

## 1. Visión general por componentes

```mermaid
flowchart TB
    subgraph Host["BlueEmulator (Frontend C++17)"]
        Main["main.cpp<br/>(Bucle 60 FPS, eventos SDL2)"]
        Cfg["Config<br/>(host.cfg, library_dirs, CLI)"]
        IsoReader["PspIsoReader<br/>(ISO-9660, PARAM.SFO, ICON0/PIC1 via libpng)"]
        InputAudio["InputAudioSystem<br/>(Teclado, GameController, Cola Audio)"]
        GL["GLRenderer<br/>(FBO OpenGL + Quad Shader + Scanlines)"]
        Launcher["Launcher & OverlayUI<br/>(Biblioteca, Explorador Visual, Guía GG, ImGui)"]
        Bridge["LibretroHost<br/>(dlopen, environment_cb, callbacks)"]
    end

    subgraph Core["Núcleo Emulador"]
        PPSSPP["ppsspp_libretro.so<br/>(PPSSPP Core)"]
        Assets["system/PPSSPP/<br/>(flash0, lang, Roboto, shaders)"]
        ISO["Archivo .iso / .cso"]
    end

    Main --> Cfg
    Main --> InputAudio
    Main --> Bridge
    Main --> GL
    Main --> Launcher
    Launcher --> IsoReader
    IsoReader --> ISO

    Bridge <-->|"libretro.h (C ABI)"| PPSSPP
    Bridge -->|"FBO ID + SDL_GL_GetProcAddress"| GL
    Bridge -->|"Samples estéreo int16"| InputAudio
    PPSSPP --> Assets
    PPSSPP --> ISO
```

### Responsabilidad de cada módulo

| Módulo | Archivos | Responsabilidad |
| :--- | :--- | :--- |
| **Orquestador** | [main.cpp](../src/main.cpp) | Inicializa SDL2 y el contexto OpenGL 3.3 Core, decide arranque en Biblioteca o `--autoboot`, coordina el bucle de 60 Hz (`steady_clock`) y gestiona la transición entre Biblioteca y juego activo. |
| **Lector PSP ISO** | [psp_iso_reader.hpp](../include/psp_iso_reader.hpp), [psp_iso_reader.cpp](../src/psp_iso_reader.cpp) | Analiza el sistema de archivos ISO-9660 (`PSP_GAME/PARAM.SFO`, `ICON0.PNG`, `PIC1.PNG`) sin arrancar el emulador y decodifica los PNG en memoria con `libpng16` hacia texturas OpenGL. |
| **Lanzador y Overlay** | [launcher_ui.cpp](../src/launcher_ui.cpp), [overlay_ui.cpp](../src/overlay_ui.cpp) | Dibuja la Biblioteca de juegos con *Hero Banner* y fichas técnicas, el Explorador visual de archivos/carpetas, las ranuras de *savestate*, la guía de movimientos de *Guilty Gear* y el menú *in-game* (`F1`/`Tab`). |
| **Puente Libretro** | [libretro_host.cpp](../src/libretro_host.cpp) | Carga dinámicamente `ppsspp_libretro.so`, negocia renderizado hardware (`RETRO_ENVIRONMENT_SET_HW_RENDER`), registra las 73 opciones del core (`SET_CORE_OPTIONS_V2`) y gestiona *savestates*. |
| **Renderizador GL** | [gl_renderer.cpp](../src/gl_renderer.cpp) | Mantiene un FBO dedicado (`GL_RGBA8` + `GL_DEPTH24_STENCIL8`) donde dibuja PPSSPP, resetea el estado OpenGL y vuelca el frame al *backbuffer* preservando `16:9`. |
| **Entrada y Audio** | [input_audio.cpp](../src/input_audio.cpp) | Mapea teclado + mandos SDL2 a máscara de bits *RetroPad* y reproduce audio PCM estéreo controlando la latencia máxima de cola. |

---

## 2. Lectura nativa de metadatos y carátulas PSP (`PspIsoReader`)

Para que el usuario vea el título real y las ilustraciones oficiales antes de iniciar el juego:
1. Abre el archivo `.iso` en modo binario y lee el *Primary Volume Descriptor* en el sector `16` (offset `0x8000`, firma `\x01CD001`).
2. Localiza el directorio raíz y navega hasta `PSP_GAME/`.
3. Lee `PARAM.SFO` (formato binario `\x00PSF`) extrayendo `TITLE`, `DISC_ID`, `DISC_VERSION`, `PSP_SYSTEM_VER` y `CATEGORY`.
4. Extrae los bytes de `ICON0.PNG` (miniatura) y `PIC1.PNG` (fondo panorámico), los decodifica en memoria mediante `libpng` (`png_set_read_fn`) y los sube a texturas `GL_RGBA8`.

---

## 3. Ciclo de vida de un fotograma (60 FPS)

Un punto delicado al embeber un emulador 3D moderno en OpenGL junto a una UI propia es que el núcleo modifica múltiples estados globales de OpenGL durante `retro_run()`. Para evitar conflictos, el fotograma se divide en fases aisladas:

```mermaid
sequenceDiagram
    participant Loop as Bucle Principal (60 Hz)
    participant SDL as SDL2 (Eventos/Audio)
    participant Core as ppsspp_libretro.so
    participant GL as GLRenderer (FBO -> Pantalla)
    participant ImGui as OverlayUI (Dear ImGui)

    Loop->>SDL: SDL_PollEvent() + poll_input()
    alt Juego activo (overlay cerrado)
        Loop->>Core: retro_run()
        Core->>GL: get_current_framebuffer() -> FBO ID
        Core->>Core: Emula MIPS + GPU PSP en FBO
        Core->>SDL: cb_audio_sample_batch() -> SDL_QueueAudio
        Core->>GL: cb_video_refresh(VALID, w, h)
    end
    Loop->>GL: render_to_screen(draw_w, draw_h)
    Note over GL: Restaura FBO 0, desactiva Depth/Scissor/Cull,<br/>desvincula Samplers y dibuja Quad 16:9
    Loop->>ImGui: NewFrame() + RenderDrawData()
    Loop->>SDL: SDL_GL_SwapWindow() + sleep_until(60 Hz)
```

---

## 4. Decisiones técnicas clave (ADR resumido)

### ¿Por qué usar la API de Libretro en lugar de modificar el código fuente de PPSSPP?
- **Desacoplamiento:** PPSSPP es un proyecto C++ extenso con múltiples backends gráficos. Usar `ppsspp_libretro.so` mediante `libretro.h` permite aislar la ventana, la biblioteca, el audio y la interfaz en un conjunto compacto y legible de módulos C++.
- **Mantenibilidad:** Actualizar el emulador equivale a reemplazar el binario de `cores/` y los archivos de `system/PPSSPP/`.

### ¿Por qué renderizar en un FBO intermedio y no directo al framebuffer `0`?
- PPSSPP renderiza a su resolución interna (ej. `1440x810`) independientemente del tamaño de la ventana del sistema operativo.
- El FBO intermedio permite redimensionar libremente la ventana, mantener el *aspect ratio* `16:9`, aplicar *shaders* propios (como *scanlines* CRT) y dibujar **Dear ImGui** encima sin interferir con el búfer de profundidad del juego.

### ¿Por qué limitar el bucle con `steady_clock` en lugar de depender solo de VSync?
- En portátiles con pantallas de 120 Hz o 144 Hz, depender exclusivamente de `SDL_GL_SetSwapInterval(1)` haría que `retro_run()` se ejecute a 120+ FPS, acelerando el juego al doble de velocidad. Usar un temporizador de alta resolución mantiene la velocidad exacta (`av_info.timing.fps`).

---

## 5. Hoja de ruta hacia la Web (Fase futura)

La arquitectura actual ya separa el emulador detrás de un puente limpio, lo que deja dos rutas claras si en el futuro se desea llevar a navegador:

1. **Compilación cruzada a WebAssembly (Emscripten):**
   - El frontend actual en **SDL2 + OpenGL 3.3 Core** usa un *shader* GLSL estándar fácil de adaptar a **WebGL 2 / GLSL ES 3.00** (`#version 300 es`), junto con Dear ImGui y `SDL2` soportados por Emscripten (`-sUSE_SDL=2`).
   - Requeriría compilar el core PPSSPP a WASM estático y desplegar el servidor con cabeceras de aislamiento de origen (**COOP / COEP**) para habilitar `SharedArrayBuffer` y multihilo (`pthreads`).
2. **Envoltorio Web-First con núcleo WASM existente:**
   - Reutilizar el diseño de biblioteca, guía de movimientos y controles en una aplicación web conectada a un núcleo `ppsspp-wasm` (como el core `ppsspp` de EmulatorJS).
