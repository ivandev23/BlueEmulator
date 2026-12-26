Perfiles de Juegos y Hoja de Ruta de Métricas
=============================================

Esta sección centraliza observaciones reales de rendimiento por título y define las métricas que iremos incorporando progresivamente en **BlueEmulator**.

Juegos probados actualmente
---------------------------

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: Guilty Gear XX Accent Core Plus (ULUS10409)

      - **Imagen probada:** ``Guilty Gear XX Accent Core Plus (USA).iso`` (``860.6 MB``).
      - **Resolución recomendada:** ``1440×816`` (3x); sprites 2D y fondos 3D nítidos dentro del FBO base ``1920×1088``.
      - **Latencia:** tope de cola SDL2 en ``~95 ms`` para mantener respuesta inmediata en *Roman Cancel* y defensas.
      - **Soporte UI:** guía visual interactiva en ``OverlayUI::render_movelist_tab()``.

   .. grid-item-card:: Tekken 6 (ULUS10466)

      - **Imagen probada:** ``Tekken 6 (USA) (En,Fr,De,Es,It,Ru) (2014-05-20) (PSP) (PSN).iso`` (``816.0 MB``).
      - **Telemetría CLI (`--autoboot --max-frames 160`):** ``frame=1440x810``, ``fbo=1920x1088``, ``hw=1``, ``origin_bl=1``, ``options=73``.
      - **Savestate ``BEZ1`` Slot 1:** ``11.6 MB`` + miniatura PNG ``77 KB`` (frente a ``40 MB`` sin comprimir, ``~71%`` menos).
      - **Savestate ``BEZ1`` Slot 2:** ``4.2 MB`` + miniatura PNG ``22 KB`` (``~90%`` de ahorro).

Rendimiento en juegos pesados: *Gran Turismo* (`UCUS98632`)
------------------------------------------------------------

**BlueEmulator** maneja con fluidez títulos 3D pesados de PSP gracias a la aceleración hardware **OpenGL 3.3 Core**, al reescalado automático del FBO (`GLRenderer::ensure_fbo_size`) y al control de cadencia con `steady_clock`:

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: Métricas observadas en *Gran Turismo* (`UCUS98632`)

      - **Imagen probada:** ``Gran Turismo (USA) (En,Fr,Es) (v1.00).iso`` (``1.02 GB`` / ``1,047.0 MB``, FW PSP ``5.55``).
      - **Rendimiento observado en partida:** **`59.9 FPS`** estables a resolución interna **`2400×1350` (`5×`)** en renderizado hardware OpenGL.
      - **Savestate ``BEZ1`` Slot 1:** ``8.9 MB`` (`9,381,543` bytes) + miniatura PNG ``29 KB`` (reducción de ``~78%`` frente a los ``40 MB`` sin comprimir).
      - **Comportamiento:** pista, carrocería, reflejos y HUD telemétrico del juego sostenidos a velocidad completa sin caídas visibles ni desfase de audio.

   .. grid-item-card:: Captura real en ejecución (`59.9 FPS | 2400×1350`)

      .. figure:: images/granturismo_preview.png
         :alt: Gran Turismo PSP ejecutándose en BlueEmulator a 59.9 FPS y 2400x1350

         *Gran Turismo* (`UCUS98632`) corriendo a ``59.9 FPS`` y resolución ``2400×1350`` (visible en el HUD superior izquierdo).

Capturas de perfilado y funciones por juego
-------------------------------------------

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: Guía visual *Guilty Gear* (`ULUS10409`)

      .. figure:: images/guide_preview.png
         :alt: Guía de comandos de Guilty Gear en BlueEmulator

         Movimientos especiales con notación direccional dibujada por código y distintivos ``[P] [K] [S] [HS] [D]``.

   .. grid-item-card:: *Tekken 6* (`ULUS10466`) y compresión ``BEZ1``

      .. figure:: images/gallery_detail_preview.png
         :alt: Ranuras comprimidas BEZ1 de Tekken 6

         Comparativa visual de ranuras comprimidas (``11.6 MB`` y ``4.2 MB``) con capturas ``16:9`` generadas al guardar.

Plantilla para añadir nuevos juegos
-----------------------------------

Copia esta ficha al probar nuevos títulos para ir construyendo la matriz de rendimiento:

.. code-block:: rst

   .. grid-item-card:: Nombre del Juego (DISC_ID)

      - **Imagen:** ``archivo.iso / .cso`` (tamaño en disco)
      - **Resolución estable:** ``960x544`` / ``1440x816`` / ``1920x1088``
      - **Render y FPS:** ``hw=1`` | ``dup_frame_count`` | FPS mínimos
      - **Opciones clave PPSSPP:** filtrado, *frameskip*, caché de texturas
      - **Savestate ``BEZ1``:** tamaño en MB
      - **Notas:** compilación inicial de shaders, cargas o audio

Hoja de ruta de métricas de rendimiento
---------------------------------------

Los siguientes pasos permiten expandir la telemetría del emulador reutilizando la arquitectura actual:

.. list-table:: Próximas mejoras de telemetría por juego
   :header-rows: 1
   :widths: 28 72

   * - Característica
     - Cómo integrarla en BlueEmulator
   * - **Histograma de *Frametimes***
     - Registrar duración real de ``host.run_frame()`` y delta entre ``SDL_GL_SwapWindow`` en un búfer circular de ``240`` muestras y graficar con ``ImGui::PlotLines`` junto a percentiles ``1% / 0.1% Low``.
   * - **HUD diagnóstico compacto**
     - Ampliar ``cfg.show_fps`` para mostrar en una esquina ``FPS | ms/frame | Cola Audio (ms) | HW/DUP | FBO``.
   * - **Contadores ``retro_perf_callback``**
     - Implementar almacén real en ``perf_register`` / ``perf_start`` / ``perf_stop`` dentro de ``LibretroHost`` para desglosar CPU JIT vs GPU en *Consola / Info*.
   * - **Exportación ``--benchmark-csv``**
     - Volcar ``frame,emu_us,total_us,audio_queue_ms,hw_frames,dup_frames`` en pruebas CLI para comparar versiones o escalas internas.
   * - **Perfiles automáticos por ``DISC_ID``**
     - Cargar ``config/profiles/<DISC_ID>.cfg`` al abrir una ISO para fijar resolución u opciones óptimas por juego.
