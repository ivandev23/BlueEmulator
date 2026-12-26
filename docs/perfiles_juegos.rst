Perfiles de Juegos y Hoja de Ruta de Métricas
=============================================

Esta página centraliza observaciones reales de títulos ejecutados en **BlueEmulator** y deja preparada la estructura para añadir nuevos juegos y futuras métricas de telemetría.

Perfiles observados hasta ahora
-------------------------------

Guilty Gear XX Accent Core Plus (`ULUS10409`)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

- **Formato probado:** ``Guilty Gear XX Accent Core Plus (USA).iso`` (``860.6 MB``).
- **Resolución interna recomendada:** ``1440×816`` (3x); los sprites 2D combinados con fondos 3D mantienen bordes nítidos sin saturar el FBO base ``1920×1088``.
- **Latencia y controles:** el cap de audio de ``~95 ms`` en ``InputAudioSystem`` evita desfase perceptible en *Roman Cancel*, *Faultless Defense* y cadenas rápidas.
- **Extras integrados:** guía visual de comandos en ``OverlayUI::render_movelist_tab()`` con direcciones dibujadas por código e iconos `[P] [K] [S] [HS] [D]`.

Tekken 6 (`ULUS10466`)
~~~~~~~~~~~~~~~~~~~~~~

- **Formato probado:** ``Tekken 6 (USA) (En,Fr,De,Es,It,Ru) (2014-05-20) (PSP) (PSN).iso`` (``816.0 MB``).
- **Telemetría observada en prueba CLI (`--autoboot --max-frames 160`):**
  - ``frame=1440x810``, ``fbo=1920x1088``, ``hw=1``, ``origin_bl=1``, ``options=73`` registradas desde `ppsspp_libretro`.
- **Compresión de savestates (`BEZ1`):**
  - Slot `1` (pantalla `VS.`): ``11.6 MB`` (`12,179,379` bytes + miniatura PNG de `77 KB`), frente a ``40 MB`` sin comprimir (`~71%` de ahorro).
  - Slot `2` (aviso inicial): ``4.2 MB`` (`4,366,960` bytes + miniatura PNG de `22 KB`), equivalente a casi ``90%`` de reducción.

---

Plantilla para agregar nuevos juegos
------------------------------------

Cuando pruebes otro título en BlueEmulator, copia este bloque aquí debajo y registra sus valores reales:

.. code-block:: rst

   Nombre del Juego (`DISC_ID`)
   ~~~~~~~~~~~~~~~~~~~~~~~~~~~~

   - **Imagen:** ``archivo.iso / .cso`` (tamaño en disco)
   - **Resolución estable:** ``960x544`` / ``1440x816`` / ``1920x1088``
   - **Modo de render:** ``hw=1`` (OpenGL Core) | ``sw_frame_count`` / ``dup_frame_count``
   - **Opciones clave de PPSSPP:** filtrado de textura, *frameskip*, caché de texturas, etc.
   - **Savestate `BEZ1`:** tamaño observado (MB)
   - **Notas de rendimiento:** caídas puntuales en menús, compilación inicial de shaders, audio, etc.

---

Hoja de ruta: métricas avanzadas que iremos añadiendo
-----------------------------------------------------

La base actual ya expone contadores útiles (`current_fps`, `queued_audio_ms()`, `hw_frame_count()`, `sw_frame_count()`, `dup_frame_count()`, `fbo_query_count()`). Las siguientes mejoras de telemetría encajan de forma limpia sin acoplar el core:

1. **Histograma de *Frametimes* (`ms/frame`) y percentiles `1% / 0.1% Low`:**
   - Registrar en ``main.cpp`` el delta real de cada ``host.run_frame()`` y el delta total entre ``SDL_GL_SwapWindow`` en un búfer circular de 240 muestras y dibujarlo en ``OverlayUI`` con ``ImGui::PlotLines``.
2. **HUD compacto opcional en partida:**
   - Ampliar ``cfg.show_fps`` (o añadir un modo diagnóstico) para mostrar ``FPS | ms/frame | Cola Audio (ms) | HW/DUP | FBO``.
3. **Contadores internos de PPSSPP vía `perf_register` / `perf_start` / `perf_stop`:**
   - Implementar un almacén en ``LibretroHost`` para las etiquetas registradas por ``RETRO_ENVIRONMENT_GET_PERF_INTERFACE`` y mostrar el desglose CPU JIT vs GPU dentro de la pestaña *Consola / Info*.
4. **Exportación automática de benchmarks desde CLI (`--benchmark-csv <ruta>`):**
   - Guardar por fotograma ``frame,emu_us,total_us,audio_queue_ms,hw_frames,dup_frames`` para comparar regresiones entre versiones o cambios de resolución.
5. **Perfiles por `DISC_ID` (`config/profiles/<DISC_ID>.cfg`):**
   - Sobreescribir automáticamente `internal_resolution`, `crt_scanlines` u opciones de PPSSPP según el ``game.disc_id`` cargado (p. ej. ``4x`` en juegos ligeros y ``2x`` en títulos 3D exigentes).
