Rendimiento y Optimización
==========================

Esta guía reúne cómo gestiona **BlueEmulator** los fotogramas por segundo, la carga GPU en OpenGL, las instrucciones SIMD del JIT, la latencia de audio y el coste de almacenamiento.

1. *Frame Pacing* independiente del monitor
-------------------------------------------

En monitores de ``120 Hz`` o ``144 Hz``, depender de VSync (``SDL_GL_SetSwapInterval(1)``) aceleraría el núcleo PPSSPP al doble de velocidad. Por ello ``src/main.cpp`` desactiva VSync (``SDL_GL_SetSwapInterval(0)``) y controla la cadencia mediante ``std::chrono::steady_clock``:

- Con juego activo se usa ``host.av_info().timing.fps`` (acotado entre ``30.0`` y ``120.0`` Hz; ``60.0`` Hz en la interfaz).
- Cada iteración suma ``frame_dur`` a ``next_frame_time`` y espera con ``std::this_thread::sleep_until``.
- Si un retraso puntual supera ``100 ms`` (``after_swap - next_frame_time > 100 ms``), ``next_frame_time`` se resincroniza para evitar un efecto cámara rápida tras un tirón.

.. tip::
   Cuando el juego mantiene cinemáticas o menús a ``30 FPS`` internos, PPSSPP entrega puntero ``NULL`` en los fotogramas repetidos y ``LibretroHost::cb_video_refresh`` incrementa ``dup_frame_count()`` sin re-subir texturas.

2. Pipeline GPU: FBO OpenGL 3.3 Core y Escala Interna
-----------------------------------------------------

``LibretroHost`` solicita ``RETRO_HW_CONTEXT_OPENGL_CORE``. PPSSPP renderiza directamente al FBO intermedio gestionado por ``GLRenderer``:

.. list-table:: Coste por fotograma según ``ppsspp_internal_resolution``
   :header-rows: 1
   :widths: 22 18 22 38

   * - Escala PSP
     - Resolución
     - Píxeles / frame
     - Uso y carga recomendada
   * - ``1x`` (nativa)
     - ``480 × 272``
     - ``130,560`` px
     - Consumo mínimo en GPUs integradas antiguas o modo ahorro.
   * - ``2x``
     - ``960 × 544``
     - ``522,240`` px (``4×``)
     - Buen balance nitidez/carga (``~2.27 MiB`` por color buffer RGBA8).
   * - ``3x`` (**defecto**)
     - ``1440 × 816``
     - ``1,175,040`` px (``9×``)
     - Valor predeterminado en ``HostConfig::internal_resolution``.
   * - ``4x``
     - ``1920 × 1088``
     - ``2,088,960`` px (``16×``)
     - Coincide con la preasignación base del FBO en ``GLRenderer::ensure_fbo_size``.
   * - ``5x`` (juegos pesados)
     - ``2400 × 1350``
     - ``3,240,000`` px (``25×``)
     - Probado con fluidez en *Gran Turismo* (``59.9 FPS`` estables; el FBO crece automáticamente).

- **Preasignación y crecimiento dinámico del FBO:** ``ensure_fbo_size`` asigna desde el inicio al menos ``1920 × 1088`` en ``GL_RGBA8`` + ``GL_DEPTH24_STENCIL8`` (``~16.7 MB`` de VRAM base) y amplía el framebuffer automáticamente cuando seleccionas escalas mayores como ``2400 × 1350`` (`5×`).
- **Vía hardware vs software:** en modo hardware (``hw=1``) no existe copia CPU→GPU por frame; solo se dibuja un *fullscreen quad* texturizado en ``render_to_screen``, permitiendo mantener juegos 3D pesados a ``60 FPS`` incluso en resoluciones altas.
- **Scanlines CRT:** se calculan analíticamente en el *fragment shader* del *quad* final, sin pases extra.

.. grid:: 2
   :gutter: 3

   .. grid-item-card:: Carga 3D pesada (`59.9 FPS | 2400×1350`)

      .. figure:: images/granturismo_preview.png
         :alt: Gran Turismo corriendo a 59.9 FPS y 2400x1350

         *Gran Turismo* demuestra un rendimiento sólido de ``59.9 FPS`` en juegos pesados a escala ``5×`` (`2400×1350`).

   .. grid-item-card:: Renderizado Hardware OpenGL 3.3 Core

      .. figure:: images/gameplay_preview.png
         :alt: Salida hardware OpenGL 3.3 Core escalada en BlueEmulator

         Salida gráfica del núcleo PPSSPP renderizada vía ``RETRO_HW_CONTEXT_OPENGL_CORE`` dentro del FBO de ``GLRenderer``.

3. Capacidades CPU / SIMD (`RETRO_PERF_INTERFACE`)
--------------------------------------------------

Mediante ``RETRO_ENVIRONMENT_GET_PERF_INTERFACE``, ``LibretroHost`` proporciona a PPSSPP:

- Reloj monotónico en microsegundos (``perf_get_time_usec``, ``perf_get_counter``).
- Flags de CPU detectados en caliente en x86/x86\_64 (``SSE``, ``SSE2``, ``AVX``, ``AVX2``) vía ``__builtin_cpu_supports``.

4. Latencia de Audio y Respuesta en Juegos de Lucha
---------------------------------------------------

- ``InputAudioSystem::push_audio`` vigila ``SDL_GetQueuedAudioSize`` y aplica un **tope máximo de ~95 ms** (``sample_rate * 2 * sizeof(int16_t) * 0.095``): si la cola supera ese límite, se vacía con ``SDL_ClearQueuedAudio`` para mantener el audio pegado a la acción visual.
- El control de volumen maestro multiplica muestras ``int16_t`` en aritmética entera ``Q12`` (``* scale >> 12``).
- El sonido UI usa un dispositivo SDL2 separado por *callback* de hasta ``8`` voces simultáneas (``kMaxUiVoices``), sin afectar a la cola del emulador.

5. Lectura ISO-9660 y Savestates `BEZ1`
---------------------------------------

- **Escaneo rápido:** ``inspect_psp_game`` lee solo el sector `16`, ``PARAM.SFO``, ``ICON0.PNG`` y ``PIC1.PNG`` sin cargar el core PPSSPP.
- **`.iso` frente a `.cso`:** las ISOs sin comprimir reducen trabajo de descompresión CPU durante cargas frente a `.cso`.
- **Savestates ``BEZ1``:** los volcados crudos de ``~40 MiB`` se comprimen con ``zlib`` (nivel ``3``) más cabecera de ``12`` bytes y guardado atómico vía archivo ``.tmp`` + ``rename``.
