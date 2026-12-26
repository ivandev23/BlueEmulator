Arquitectura Técnica
====================

Pipeline principal y aislamiento OpenGL
---------------------------------------

El objetivo central de diseño de **BlueEmulator** es mantener desacoplado el núcleo ``ppsspp_libretro`` (`.so` en Linux / `.dll` en Windows) de la ventana, el lanzador y la presentación en pantalla:

.. mermaid::

   flowchart TB
       subgraph Host["BlueEmulator (Frontend C++17)"]
           Main["main.cpp<br/>(Bucle temporal y eventos SDL2)"]
           Cfg["HostConfig<br/>(Portable / XDG / AppData)"]
           Iso["psp_iso_reader<br/>(ISO-9660, PARAM.SFO, ICON0/PIC1)"]
           Audio["InputAudioSystem<br/>(RetroPad + Audio <= 95 ms + SFX UI)"]
           GL["GLRenderer<br/>(FBO GL_RGBA8 + Scanlines CRT)"]
           UI["OverlayUI<br/>(Splash, Lista/Galería, Guía, Overlay)"]
           Bridge["LibretroHost<br/>(dlopen/LoadLibraryW + Core ABI)"]
       end

       subgraph Core["Núcleo Emulador"]
           PSP["ppsspp_libretro (.so / .dll)"]
           Sys["system/PPSSPP/"]
           Disc["Imagen .iso / .cso / .pbp"]
       end

       Main --> Cfg
       Main --> Audio
       Main --> Bridge
       Main --> GL
       Main --> UI
       UI --> Iso
       Iso --> Disc
       Bridge <-->|"libretro.h"| PSP
       Bridge -->|"FBO ID + GetProcAddress"| GL
       Bridge -->|"PCM int16 estéreo"| Audio
       PSP --> Sys
       PSP --> Disc

Ciclo de vida de cada fotograma
-------------------------------

1. **Eventos SDL2:** ``main.cpp`` drena eventos de teclado, ratón, arrastrar archivos (``SDL_DROPFILE``) y mandos (``SDL_CONTROLLERDEVICEADDED`` cambia automáticamente a **Modo Galería**).
2. **Emulación (`LibretroHost::run_frame`):** cuando hay juego cargado y el overlay está cerrado, ``InputAudioSystem::poll_input`` construye la máscara de 16 bits + sticks y llama a ``retro_run()``.
3. **Renderizado en FBO (`GLRenderer`):** PPSSPP dibuja sobre el FBO intermedio (`GL_RGBA8` + `GL_DEPTH24_STENCIL8`). ``GLRenderer::render_to_screen`` restaura ``FBO 0``, desactiva *depth/stencil/cull/scissor* que el core haya modificado y vuelca el cuadro en ``16:9``.
4. **Interfaz Dear ImGui (`OverlayUI::render`):** dibuja el lanzador, el splash inicial de 3 segundos o el menú superpuesto ``F1`` / ``Tab`` / ``Guía``.
5. **Control temporal (`steady_clock`):** se espera hasta el siguiente instante exacto ``1 / target_fps`` en lugar de depender únicamente de VSync del monitor.

Documento de arquitectura original
----------------------------------

También se conserva la nota técnica original con los ADRs iniciales en ``docs/architecture.md``.
