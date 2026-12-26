BlueEmulator — Documentación Técnica
=====================================

Cliente nativo multiplataforma (**Linux x86\_64** y **Windows x64**) en **C++17** para el núcleo **PPSSPP (`ppsspp_libretro`)** con ventana **SDL2 + OpenGL 3.3 Core**, interfaz **Dear ImGui** en modo **Lista / Galería** y guía visual integrada.

Guías principales
-----------------

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: Arquitectura y Pipeline
      :link: arquitectura
      :link-type: doc

      Diseño modular del frontend, aislamiento del FBO OpenGL 3.3 Core, ciclo de fotograma a 60 Hz y lectura ISO-9660 nativa.

   .. grid-item-card:: Rendimiento y Telemetría
      :link: rendimiento
      :link-type: doc

      *Frame pacing* con ``steady_clock``, escala GPU ``1x–4x``, interfaz SIMD/Perf, cola de audio ``<= 95 ms`` y savestates ``BEZ1``.

   .. grid-item-card:: Perfiles por Juego y Roadmap
      :link: perfiles_juegos
      :link-type: doc

      Observaciones de *Guilty Gear* y *Tekken 6*, plantilla lista para nuevos títulos y hoja de ruta de métricas avanzadas.

   .. grid-item-card:: Compilación, Releases y CLI
      :link: compilacion
      :link-type: doc

      Compilación en Linux (``.deb``) y Windows x64 (``.exe``), regeneración con ``make docs`` y flags de pruebas CLI.

Referencia API C++ (Doxygen + Breathe)
--------------------------------------

.. grid:: 3
   :gutter: 2

   .. grid-item-card:: Puente Libretro
      :link: api/libretro_host
      :link-type: doc

      ``LibretroHost``, carga dinámica ``.so``/``.dll``, opciones del core y savestates ``BEZ1``.

   .. grid-item-card:: Renderizador OpenGL
      :link: api/gl_renderer
      :link-type: doc

      ``GLRenderer``, gestión de FBO ``1920x1088``, vía HW/SW y *scanlines* CRT.

   .. grid-item-card:: Entrada y Audio SDL2
      :link: api/input_audio
      :link-type: doc

      ``InputAudioSystem``, mandos *hotplug*, tope de latencia ``~95 ms`` y SFX de UI.

   .. grid-item-card:: Lector PSP ISO-9660
      :link: api/psp_iso_reader
      :link-type: doc

      ``PspGameMetadata``, lectura de ``PARAM.SFO``, ``ICON0.PNG``, ``PIC1.PNG`` y ``libpng``.

   .. grid-item-card:: Interfaz Dear ImGui
      :link: api/overlay_ui
      :link-type: doc

      ``OverlayUI``, ``OverlayActions``, splash animado, Lista/Galería y menú en partida.

   .. grid-item-card:: Configuración y CLI
      :link: api/config
      :link-type: doc

      ``HostConfig``, rutas portables / XDG / AppData y argumentos CLI.

.. toctree::
   :hidden:
   :maxdepth: 1
   :caption: Guías Técnicas

   arquitectura
   rendimiento
   perfiles_juegos
   compilacion

.. toctree::
   :hidden:
   :maxdepth: 2
   :caption: Referencia API C++

   api/index
