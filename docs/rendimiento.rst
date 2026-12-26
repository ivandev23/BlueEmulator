Rendimiento y Optimización del Emulador
=========================================

Esta guía detalla los mecanismos que determinan los FPS, el *frame pacing*, la latencia de audio/entrada y el coste GPU/CPU/E/S dentro de **BlueEmulator**.

1. Control temporal (*Frame Pacing*) independiente del monitor
-----------------------------------------------------------------

En pantallas de ``120 Hz`` o ``144 Hz``, depender de VSync (``SDL_GL_SetSwapInterval(1)``) aceleraría la emulación al doble o más de velocidad. Por eso ``src/main.cpp`` desactiva VSync en el contexto OpenGL (``SDL_GL_SetSwapInterval(0)``) y programa cada iteración con ``std::chrono::steady_clock``:

- Con juego activo, la cadencia objetivo se toma de ``host.av_info().timing.fps`` (con límite seguro entre ``30.0`` y ``120.0`` Hz; por defecto ``60.0`` Hz en la biblioteca).
- El paso de tiempo objetivo se acumula como ``next_frame_time += frame_dur`` y el hilo espera con ``std::this_thread::sleep_until(next_frame_time)``.
- **Protección anti-atraso (*catch-up guard*):** si un tirón del sistema supera ``100 ms`` (``after_swap - next_frame_time > 100 ms``), ``next_frame_time`` se resincroniza a ``after_swap`` para evitar que el emulador acelere bruscamente intentando recuperar fotogramas perdidos.

.. tip::
   Cuando un juego de PSP pasa a menú/escena a ``30 FPS`` mientras la señal interna del núcleo sigue reportando ``59.94`` / ``60.0 Hz``, ``LibretroHost::cb_video_refresh`` recibe puntero ``NULL`` en los frames duplicados e incrementa ``dup_frame_count()`` sin re-subir texturas.

2. Pipeline GPU: FBO OpenGL 3.3 Core y Resolución Interna
----------------------------------------------------------

``LibretroHost`` solicita explícitamente ``RETRO_HW_CONTEXT_OPENGL_CORE`` (``RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER``). Durante ``retro_run()``, PPSSPP renderiza directamente en el framebuffer intermedio mantenido por ``GLRenderer``:

.. list-table:: Impacto de la resolución interna de PPSSPP (``ppsspp_internal_resolution``)
   :header-rows: 1
   :widths: 22 18 22 38

   * - Modo / Escala PSP
     - Resolución interna
     - Píxeles por fotograma
     - Uso típico y coste GPU
   * - ``1x`` (nativa PSP)
     - ``480 × 272``
     - ``130,560`` px
     - Mínimo consumo; recomendable en GPUs integradas antiguas o modo batería.
   * - ``2x``
     - ``960 × 544``
     - ``522,240`` px (``4×``)
     - Gran equilibrio entre nitidez y carga GPU (aprox. ``2.27 MiB`` por color buffer RGBA8).
   * - ``3x`` (**por defecto**)
     - ``1440 × 816``
     - ``1,175,040`` px (``9×``)
     - Configurado por defecto en ``HostConfig::internal_resolution``; muy nítido en ``1080p``.
   * - ``4x``
     - ``1920 × 1088``
     - ``2,088,960`` px (``16×``)
     - Igual al tamaño mínimo preasignado del FBO en ``GLRenderer::ensure_fbo_size``.

Detalles clave de ``GLRenderer``:

- **Preasignación del FBO (`ensure_fbo_size`):** reserva como mínimo ``1920 × 1088`` en ``GL_RGBA8`` + ``GL_DEPTH24_STENCIL8`` (aproximadamente ``8.35 MB`` para el color buffer y otros ``8.35 MB`` para profundidad/stencil = ``~16.7 MB`` de VRAM base), evitando reallocaciones cuando se cambia de ``480×272`` a ``1440×810`` / ``1920×1088`` en caliente.
- **Vía hardware vs software:** si ``hw_frame_count()`` crece, no hay copia CPU→GPU por frame (solo un *fullscreen quad* texturizado en ``render_to_screen``). Si el núcleo entregara frames por software (`sw_frame_count()`), ``upload_software_frame`` convierte ``XRGB8888`` / ``RGB565`` / ``0RGB1555`` en CPU y ejecuta ``glTexSubImage2D``.
- **Scanlines CRT:** es un cálculo analítico ligero dentro del *fragment shader* del *quad* final (``sin(v_uv.y * u_frame_size.y * 3.14159)``), sin pases adicionales de *post-processing*.

3. Interfaz de Rendimiento y SIMD (`RETRO_PERF_INTERFACE`)
----------------------------------------------------------

Cuando PPSSPP consulta ``RETRO_ENVIRONMENT_GET_PERF_INTERFACE``, ``LibretroHost`` expone:

- ``get_time_usec`` y ``get_perf_counter`` basados en ``std::chrono::steady_clock`` de resolución microsegundos.
- ``get_cpu_features`` detectando en tiempo de ejecución **SSE, SSE2, AVX y AVX2** en x86/x86\_64 mediante ``__builtin_cpu_supports(...)`` para que el compilador JIT MIPS→x86\_64 y rutinas vectorizadas de PPSSPP aprovechen el hardware disponible.

4. Latencia de Audio y Respuesta en Juegos de Lucha
---------------------------------------------------

En títulos competitivos (*Guilty Gear*, *Tekken*), el desfase entre impacto visual y sonido suele deberse a colas de audio grandes:

- ``InputAudioSystem::push_audio`` mide constantemente ``SDL_GetQueuedAudioSize`` y aplica un **tope estricto de ~95 ms** (``sample_rate * 2 * sizeof(int16_t) * 0.095``). Si la cola supera ese umbral, vacía el búfer con ``SDL_ClearQueuedAudio`` para reenganchar en tiempo real en lugar de acumular segundos de retraso.
- El ajuste de volumen maestro escala muestras ``int16_t`` con multiplicación en punto fijo ``Q12`` (``* scale >> 12``) sin divisiones ni conversiones flotantes por muestra.
- Los sonidos de interfaz usan un dispositivo SDL2 separado con mezclador por *callback* de hasta ``8`` voces simultáneas (`kMaxUiVoices = 8`), evitando interferencias con la cola del juego.

5. Almacenamiento, Formato ISO vs CSO y Savestates `BEZ1`
---------------------------------------------------------

- **Metadatos instantáneos sin boot (`inspect_psp_game`):** al abrir la biblioteca, BlueEmulator lee únicamente el *Primary Volume Descriptor* (sector `16`), ``PSP_GAME/PARAM.SFO``, ``ICON0.PNG`` y ``PIC1.PNG`` sin arrancar el core PPSSPP.
- **Imágenes ``.iso`` vs ``.cso`` / ``.pbp``:** los ``.iso`` sin comprimir permiten lectura secuencial/aleatoria directa con mínima CPU; los ``.cso`` reducen espacio en disco a costa de descompresión por bloque en el core durante cargas intensivas.
- **Savestates comprimidos (`BEZ1`):** PPSSPP genera volcados completos de memoria PSP de ``~40 MiB`` (`41,943,040` bytes). ``LibretroHost::save_state_slot`` los comprime con ``zlib`` (``compress2``, nivel `3`) anteponiendo cabecera `BEZ1` + tamaño original `uint64_t` LE (`12` bytes), y escribe atómicamente vía ``.stateN.tmp`` + ``rename``.
