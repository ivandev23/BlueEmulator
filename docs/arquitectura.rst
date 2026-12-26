Arquitectura Técnica
====================

Pipeline principal y aislamiento OpenGL
---------------------------------------

El objetivo central de diseño de **BlueEmulator** es mantener desacoplado el núcleo ``ppsspp_libretro`` (``.so`` en Linux / ``.dll`` en Windows) de la ventana, el lanzador y la presentación en pantalla.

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

1. **Eventos SDL2:** ``main.cpp`` drena teclado, ratón, arrastrar archivos (``SDL_DROPFILE``) y mandos (``SDL_CONTROLLERDEVICEADDED`` cambia automáticamente al **Modo Galería**).
2. **Emulación (`LibretroHost::run_frame`):** cuando hay juego cargado y el overlay está cerrado, ``InputAudioSystem::poll_input`` construye la máscara de 16 bits + sticks y llama a ``retro_run()``.
3. **Renderizado en FBO (`GLRenderer`):** PPSSPP dibuja sobre el FBO intermedio (``GL_RGBA8`` + ``GL_DEPTH24_STENCIL8``). ``GLRenderer::render_to_screen`` restaura ``FBO 0``, limpia los estados OpenGL alterados por el core y vuelca el cuadro en ``16:9``.
4. **Interfaz Dear ImGui (`OverlayUI::render`):** dibuja el splash de 3 segundos, el lanzador Lista/Galería o el menú superpuesto en partida.
5. **Control temporal (`steady_clock`):** sincroniza al siguiente intervalo ``1 / target_fps`` independientemente del refresco del monitor.

Decisiones técnicas clave
-------------------------

.. grid:: 2
   :gutter: 2

   .. grid-item-card:: API Libretro desacoplada
      Permite actualizar PPSSPP reemplazando el binario del core y ``system/PPSSPP/`` sin recompilar todo el emulador ni mezclar backends gráficos.

   .. grid-item-card:: FBO intermedio + GL 3.3 Core
      Aísla resolución interna, aspect ratio ``16:9`` y *shaders* del frontend respecto al estado OpenGL interno que altera PPSSPP cada fotograma.

   .. grid-item-card:: Lectura ISO-9660 sin arranque
      Extrae ``PARAM.SFO``, ``ICON0.PNG`` y ``PIC1.PNG`` directamente desde disco con ``libpng16`` para poblar la biblioteca en milisegundos.

   .. grid-item-card:: Multiplataforma Linux + Windows
      Un único núcleo de código C++17 con abstracción limpia en ``config.cpp``, ``libretro_host.cpp`` y selectores de archivos nativos en ``launcher_ui.cpp``.

Vistas del flujo de ejecución
-----------------------------

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: Pantalla de carga inicial (`3 s`)

      .. figure:: images/splash_preview.png
         :alt: Pantalla de carga animada de BlueEmulator

         Splash compuesto con capas vectoriales exportadas de ``pantalla_de_carga.svg`` antes de dar paso al lanzador.

   .. grid-item-card:: Menú superpuesto durante la partida (`F1` / `Tab`)

      .. figure:: images/overlay_preview.png
         :alt: Menú superpuesto Dear ImGui en partida

         Overlay ``Dear ImGui`` sobre la ventana OpenGL sin detener la sesión del núcleo, con estados ``F5``/``F8`` y acceso directo a la biblioteca.
