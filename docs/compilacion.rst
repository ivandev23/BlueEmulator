Compilación, Pruebas y Empaquetado
====================================

Dependencias y compilación
--------------------------

Linux (`.deb` y binario nativo)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   ./scripts/setup_deps.sh
   make -j$(nproc)
   make deb        # genera dist/blue-emulator_1.0.0_amd64.deb

Al instalarse desde ``.deb`` en ``/opt/blueemulator/``, la configuración se guarda en ``~/.config/BlueEmulator/host.cfg`` y los guardados/capturas en ``~/.local/share/BlueEmulator/``.

Windows x64 (`.exe` + ZIP portable)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

En entorno MSYS2 ``MINGW64`` (o mediante el workflow ``.github/workflows/windows-build.yml``):

.. code-block:: bash

   make win64
   # Genera:
   #   dist/BlueEmulator-1.0.0-win64-setup.exe
   #   dist/BlueEmulator-1.0.0-win64-portable.zip

Compilar esta documentación (Sphinx + Doxygen + Breathe)
--------------------------------------------------------

.. code-block:: bash

   make docs
   # Equivale a: ./scripts/build_docs.sh
   # Salida HTML: docs/_build/html/index.html

Opciones de línea de comandos útiles para pruebas y benchmark
-------------------------------------------------------------

.. list-table:: Argumentos CLI reconocidos por ``apply_cli_args``
   :header-rows: 1
   :widths: 28 72

   * - Opción
     - Efecto
   * - ``--iso <ruta>``
     - Carga directamente una imagen ``.iso`` / ``.cso`` / ``.pbp``.
   * - ``--autoboot``
     - Inicia directamente ``iso_path`` sin detenerse en la biblioteca.
   * - ``--gallery`` / ``--gallery-detail``
     - Inicia en **Modo Galería** (o directamente en la ficha con carátula de fondo).
   * - ``--guide``
     - Abre el lanzador directamente en la pestaña de guía de *Guilty Gear*.
   * - ``--no-splash``
     - Omite la pantalla de carga animada de 3 segundos (útil para pruebas rápidas).
   * - ``--res <WxH>``
     - Fija ``ppsspp_internal_resolution`` al arrancar (p. ej. ``960x544``, ``1440x816``, ``1920x1088``).
   * - ``--max-frames <N>``
     - Renderiza ``N`` fotogramas, imprime resumen ``[SmokeTest]`` y cierra limpiamente.
   * - ``--screenshot <ruta.ppm>``
     - Exporta el último fotograma a ``.ppm`` P6 al alcanzar ``--max-frames``.
   * - ``--test-save-slot <1..5>``
     - Guarda automáticamente estado y miniatura cerca del final en pruebas automatizadas.
   * - ``--verbose`` / ``-v``
     - Muestra por consola todos los mensajes de registro del core PPSSPP.
