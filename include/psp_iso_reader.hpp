#pragma once

#include <SDL2/SDL_opengl.h>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

/**
 * @brief Metadatos y carátulas extraídas de una imagen PSP (`ISO-9660`, `PARAM.SFO`, `ICON0`, `PIC1`).
 */
struct PspGameMetadata {
    std::filesystem::path path;
    std::string filename;
    std::string extension;
    uint64_t file_size_bytes = 0;

    std::string title;
    std::string disc_id;
    std::string disc_version;
    std::string psp_system_ver;
    std::string category;
    bool sfo_parsed = false;

    std::vector<uint8_t> icon_png_bytes;
    std::vector<uint8_t> pic1_png_bytes;

    GLuint icon_tex = 0;
    int icon_w = 0;
    int icon_h = 0;

    GLuint pic1_tex = 0;
    int pic1_w = 0;
    int pic1_h = 0;
};

/** @brief Lee `PARAM.SFO`, `ICON0.PNG` y `PIC1.PNG` directamente desde una `.iso` PSP sin arrancar el emulador. */
PspGameMetadata inspect_psp_game(const std::filesystem::path& file_path);

/** @brief Decodifica las carátulas en memoria mediante `libpng16` y las sube como texturas `GL_RGBA8`. */
void upload_game_textures(PspGameMetadata& meta);

/** @brief Libera las texturas OpenGL asociadas a un único `PspGameMetadata`. */
void release_game_textures(PspGameMetadata& meta);
/** @brief Libera todas las texturas de biblioteca al refrescar carpetas o cerrar el lanzador. */
void release_library_textures(std::vector<PspGameMetadata>& library);

/** @brief Lee un PNG en disco y devuelve los píxeles crudos RGBA junto a sus dimensiones. */
bool load_png_file_to_rgba(const std::filesystem::path& path,
                           std::vector<uint8_t>& out_rgba, int& out_w, int& out_h);
/** @brief Carga un PNG desde disco directamente a una textura OpenGL `GL_RGBA8`. */
GLuint load_png_file_to_gl(const std::filesystem::path& path, int& out_w, int& out_h);
/** @brief Escribe un búfer RGBA en disco como archivo PNG mediante `libpng16`. */
bool save_rgba_to_png_file(const std::filesystem::path& path,
                           const uint8_t* rgba, int width, int height);

/** @brief Escanea directorios (profundidad máxima `1`) buscando archivos `.iso`, `.cso` y `.pbp`. */
std::vector<PspGameMetadata> scan_psp_library(const std::vector<std::filesystem::path>& dirs,
                                              const std::filesystem::path& extra_iso);

/** @brief Formatea un tamaño en bytes (`B`, `KB`, `MB`, `GB`). */
std::string format_file_size(uint64_t bytes);
