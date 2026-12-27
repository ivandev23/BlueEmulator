#pragma once

#include <filesystem>
#include <string>
#include <vector>

/**
 * @brief Configuración persistente y parámetros de línea de comandos de BlueEmulator.
 */
struct HostConfig {
#ifdef _WIN32
    /** @brief Ruta por defecto al núcleo Libretro en Windows. */
    std::string core_path = "cores/ppsspp_libretro.dll";
#else
    /** @brief Ruta por defecto al núcleo Libretro en Linux. */
    std::string core_path = "cores/ppsspp_libretro.so";
#endif
    /** @brief Directorio de sistema de PPSSPP (`flash0`, `lang`, fuentes). */
    std::string system_dir = "system";
    /** @brief Carpeta base donde se guardan savestates (`BEZ1`), capturas y `PSP/`. */
    std::string save_dir = "saves";
    /** @brief Última ISO seleccionada o configurada para arranque automático. */
    std::string iso_path;
    /** @brief Lista de directorios escaneados al construir la biblioteca PSP. */
    std::vector<std::string> library_dirs;
    /** @brief Título base de la ventana SDL2 (se completa con la vista o juego). */
    std::string window_title = "BlueEmulator";
    /** @brief Ancho inicial de ventana en píxeles (modo ventana). */
    int window_width = 1280;
    /** @brief Alto inicial de ventana en píxeles (modo ventana). */
    int window_height = 720;
    /** @brief Inicia directamente en pantalla completa de escritorio (`F11`). */
    bool fullscreen = false;
    /** @brief Si es `true` y `iso_path` existe, salta la biblioteca y arranca el juego. */
    bool auto_boot = false;
    /** @brief Habilita líneas CRT sutiles en el quad OpenGL final. */
    bool crt_scanlines = false;
    /** @brief Ajusta la imagen al viewport completo en vez de conservar relación `16:9`. */
    bool stretch_to_window = false;
    /** @brief Muestra el contador flotante de FPS dentro de la partida. */
    bool show_fps = false;
    /** @brief Prefiere el selector nativo del sistema (`zenity`/`kdialog` o Win32) sobre el modal ImGui. */
    bool use_system_file_dialog = false;
    /** @brief Usa el cursor vectorial en forma de copo de nieve cuando el ratón está en la ventana. */
    bool snowflake_cursor = true;
    /** @brief Estilo del fondo de la interfaz (`"vivid"`, `"subtle"` o `"minimal"`). */
    std::string background_mode = "vivid";
    /** @brief Volumen maestro de audio del emulador en rango `[0.0, 1.0]`. */
    float audio_volume = 0.70f;
    /** @brief Multiplicador de volumen para el sonido UI de botones en rango `[0.0, 1.0]`. */
    float ui_sound_volume = 0.70f;
    /** @brief Resolución interna solicitada a PPSSPP (`ppsspp_internal_resolution`, p. ej. `1440x816`). */
    std::string internal_resolution = "1440x816";

    // Runtime/CLI flags (not persisted to host.cfg)
    bool cli_iso_override = false;       ///< Indica si `--iso` o argumento posicional forzó la ISO.
    int max_frames = 0;                  ///< Límite de fotogramas para pruebas (`0` = ilimitado).
    std::string screenshot_path;         ///< Ruta de salida `.ppm` para `--screenshot`.
    bool open_overlay_on_end = false;    ///< Abre el menú superpuesto cerca del final en modo prueba.
    bool verbose = false;                ///< Activa registro completo de PPSSPP por consola.
    bool start_gallery = false;          ///< Inicia en modo Galería (`--gallery`).
    bool start_gallery_detail = false;   ///< Inicia con la ficha del juego abierta en Galería.
    bool start_guide = false;            ///< Inicia abriendo la pestaña de guía de movimientos.
    bool no_splash = false;              ///< Omite la pantalla de carga animada de 3 segundos.
    int test_save_slot = 0;              ///< Ranura de guardado automático usada en pruebas CLI (`1..5`).
    std::filesystem::path runtime_config_path; ///< Ruta efectiva de `host.cfg` en ejecución.
    std::filesystem::path runtime_user_dir;    ///< Raíz grabable para guardados y capturas de usuario.
};

/** @brief Resuelve la raíz de solo lectura con `cores/`, `system/` y `assets/`. */
std::filesystem::path resolve_app_root(const char* argv0);

/** @brief Resuelve la raíz grabable de datos de usuario (local en modo portable o XDG/AppData si está instalado). */
std::filesystem::path resolve_user_data_root(const std::filesystem::path& app_root);

/** @brief Resuelve la ruta efectiva del archivo `host.cfg` grabable. */
std::filesystem::path resolve_config_path(const std::filesystem::path& app_root);

/** @brief Resuelve una ruta relativa respecto a `base_root` manteniendo intactas las absolutas. */
std::filesystem::path resolve_path(const std::filesystem::path& app_root, const std::string& p);

/** @brief Rellena carpetas predeterminadas (`games/`, `Descargas`, `Downloads`, etc.) cuando `library_dirs` está vacío. */
void ensure_default_library_dirs(HostConfig& cfg, const std::filesystem::path& app_root);

/** @brief Carga `host.cfg` desde disco, conservando valores predeterminados ante claves ausentes o inválidas. */
HostConfig load_config(const std::filesystem::path& path);

/** @brief Persiste la configuración del host en formato `clave = valor`. */
bool save_config(const std::filesystem::path& path, const HostConfig& cfg);

/** @brief Aplica argumentos de línea de comandos (`--iso`, `--autoboot`, `--res`, `--gallery`, etc.) sobre `cfg`. */
void apply_cli_args(int argc, char** argv, HostConfig& cfg);
