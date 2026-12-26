Referencia API C++ (Doxygen + Breathe)
========================================

Documentación automática generada directamente desde las cabeceras ``include/*.hpp`` mediante **Doxygen XML** y **Breathe**, organizada por subsistema.

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: LibretroHost (`libretro_host.hpp`)
      :link: libretro_host
      :link-type: doc

      Carga dinámica ``.so``/``.dll``, callbacks OpenGL/Perf, opciones de PPSSPP y savestates ``BEZ1``.

   .. grid-item-card:: GLRenderer (`gl_renderer.hpp`)
      :link: gl_renderer
      :link-type: doc

      FBO ``GL_RGBA8`` + ``GL_DEPTH24_STENCIL8``, escalado ``16:9``, *scanlines* CRT y miniaturas PNG.

   .. grid-item-card:: InputAudioSystem (`input_audio.hpp`)
      :link: input_audio
      :link-type: doc

      Cola PCM estéreo limitada a ``~95 ms``, mezclador de 8 voces SFX y mandos SDL2 *hotplug*.

   .. grid-item-card:: Lector ISO-9660 y PNG (`psp_iso_reader.hpp`)
      :link: psp_iso_reader
      :link-type: doc

      ``PspGameMetadata``, escaneo de biblioteca, ``PARAM.SFO`` y texturas ``ICON0`` / ``PIC1``.

   .. grid-item-card:: OverlayUI (`overlay_ui.hpp`)
      :link: overlay_ui
      :link-type: doc

      Splash animado, Lanzador Lista/Galería, selectores nativos, guía visual y menú en partida.

   .. grid-item-card:: HostConfig y CLI (`config.hpp`)
      :link: config
      :link-type: doc

      Configuración persistente, rutas portables / XDG / AppData y parser de flags CLI.

.. toctree::
   :hidden:
   :maxdepth: 1

   libretro_host
   gl_renderer
   input_audio
   psp_iso_reader
   overlay_ui
   config
