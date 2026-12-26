Referencia API C++ (Breathe + Doxygen)
========================================

Esta sección se genera directamente a partir de los archivos de cabecera en ``include/`` mediante **Doxygen XML** y la extensión **Breathe** de Sphinx.

Configuración y rutas (`config.hpp`)
------------------------------------

.. doxygenstruct:: HostConfig
   :project: BlueEmulator
   :members:

.. doxygenfunction:: resolve_app_root
   :project: BlueEmulator

.. doxygenfunction:: resolve_user_data_root
   :project: BlueEmulator

.. doxygenfunction:: resolve_config_path
   :project: BlueEmulator

.. doxygenfunction:: ensure_default_library_dirs
   :project: BlueEmulator

.. doxygenfunction:: load_config
   :project: BlueEmulator

.. doxygenfunction:: save_config
   :project: BlueEmulator

.. doxygenfunction:: apply_cli_args
   :project: BlueEmulator

Puente Libretro y savestates (`libretro_host.hpp`)
--------------------------------------------------

.. doxygenclass:: LibretroHost
   :project: BlueEmulator
   :members:

.. doxygenstruct:: CoreOption
   :project: BlueEmulator
   :members:

.. doxygenstruct:: CoreOptionValue
   :project: BlueEmulator
   :members:

.. doxygenstruct:: LogMessage
   :project: BlueEmulator
   :members:

Renderizado OpenGL 3.3 Core (`gl_renderer.hpp`)
-----------------------------------------------

.. doxygenclass:: GLRenderer
   :project: BlueEmulator
   :members:

Audio, SFX UI y Mandos (`input_audio.hpp`)
------------------------------------------

.. doxygenclass:: InputAudioSystem
   :project: BlueEmulator
   :members:

Lector ISO-9660 PSP y PNG (`psp_iso_reader.hpp`)
------------------------------------------------

.. doxygenstruct:: PspGameMetadata
   :project: BlueEmulator
   :members:

.. doxygenfunction:: inspect_psp_game
   :project: BlueEmulator

.. doxygenfunction:: scan_psp_library
   :project: BlueEmulator

.. doxygenfunction:: upload_game_textures
   :project: BlueEmulator

.. doxygenfunction:: save_rgba_to_png_file
   :project: BlueEmulator

Interfaz Gráfica Dear ImGui (`overlay_ui.hpp`)
----------------------------------------------

.. doxygenclass:: OverlayUI
   :project: BlueEmulator
   :members:

.. doxygenstruct:: OverlayActions
   :project: BlueEmulator
   :members:
