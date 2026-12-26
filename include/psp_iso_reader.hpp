#pragma once

#include <SDL2/SDL_opengl.h>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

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

// Reads PSP ISO-9660 metadata (PARAM.SFO, ICON0.PNG, PIC1.PNG) without launching the core.
PspGameMetadata inspect_psp_game(const std::filesystem::path& file_path);

// Uploads icon/background PNG bytes into OpenGL RGBA textures (must run on GL thread).
void upload_game_textures(PspGameMetadata& meta);

// Frees OpenGL textures owned by PspGameMetadata.
void release_game_textures(PspGameMetadata& meta);
void release_library_textures(std::vector<PspGameMetadata>& library);

// PNG helpers backed by libpng16.
bool load_png_file_to_rgba(const std::filesystem::path& path,
                           std::vector<uint8_t>& out_rgba, int& out_w, int& out_h);
GLuint load_png_file_to_gl(const std::filesystem::path& path, int& out_w, int& out_h);
bool save_rgba_to_png_file(const std::filesystem::path& path,
                           const uint8_t* rgba, int width, int height);

// Scans given directories (non-recursive + depth 1) and optional active ISO for .iso/.cso/.pbp files.
std::vector<PspGameMetadata> scan_psp_library(const std::vector<std::filesystem::path>& dirs,
                                              const std::filesystem::path& extra_iso);

std::string format_file_size(uint64_t bytes);
