BlueEmulator — Documentación Técnica y de Rendimiento
======================================================

**BlueEmulator** es un cliente nativo multiplataforma (**Linux x86\_64** y **Windows x64**) en **C++17** que embebe el núcleo **PPSSPP (`ppsspp_libretro`)** dentro de una ventana dedicada **SDL2 + OpenGL 3.3 Core**, con lanzador dual **Lista / Galería**, pantalla de carga animada, savestates comprimidos (`BEZ1`) y guía visual interactiva.

Esta documentación está pensada como **base técnica viva**: además de exponer la API C++ mediante **Doxygen + Breathe**, documenta en detalle cómo funciona el rendimiento del emulador, qué métricas conviene medir y cómo añadir perfiles juego por juego.

.. toctree::
   :maxdepth: 2
   :caption: Guías Técnicas y Rendimiento

   arquitectura
   architecture
   rendimiento
   perfiles_juegos
   compilacion

.. toctree::
   :maxdepth: 2
   :caption: Referencia API C++ (Doxygen + Breathe)

   api
