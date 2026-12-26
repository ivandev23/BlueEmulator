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

Capturas del Emulador
---------------------

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: Modo Galería (`180×260 px`)

      .. figure:: images/gallery_preview.png
         :alt: Modo Galería navegable con mando

         Cuadrícula de carátulas alineada arriba a la izquierda, con foco azul hielo y soporte de D-Pad/Stick.

   .. grid-item-card:: Ficha con Carátula de Fondo

      .. figure:: images/gallery_detail_preview.png
         :alt: Ficha de juego en Galería con carátula de fondo

         Al tocar una carátula se muestra su ``PIC1.PNG`` de fondo junto a las 5 ranuras de guardado ``16:9``.

   .. grid-item-card:: Modo Lista y Biblioteca

      .. figure:: images/launcher_preview.png
         :alt: Lanzador en modo Lista

         Barra lateral escaneando ISOs reales, *Hero Banner* panorámico, ficha técnica y ranuras ``BEZ1``.

   .. grid-item-card:: Juego en Ventana Propia (OpenGL 3.3 Core)

      .. figure:: images/gameplay_preview.png
         :alt: Ejecución del emulador en ventana propia

         Renderizado hardware escalado sobre el FBO ``1920×1088`` manteniendo relación ``16:9``.

   .. grid-item-card:: Juegos Pesados a 5× (`59.9 FPS | 2400×1350`)

      .. figure:: images/granturismo_preview.png
         :alt: Gran Turismo PSP corriendo en BlueEmulator a 59.9 FPS y 2400x1350

         *Gran Turismo* (`UCUS98632`, ``1.02 GB``) funcionando fluido a ``59.9 FPS`` y ``2400×1350``, mostrando buen desempeño en títulos 3D exigentes.

   .. grid-item-card:: Menú Superpuesto en Partida (`F1` / `Tab`)

      .. figure:: images/overlay_preview.png
         :alt: Menú superpuesto Dear ImGui durante la partida

         Control en vivo de ranuras rápidas, guía visual, opciones del núcleo PPSSPP y regreso inmediato a la biblioteca.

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
