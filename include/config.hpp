#pragma once

#include <filesystem>
#include <string>
#include <vector>

struct HostConfig {
#ifdef _WIN32
    std::string core_path = "cores/ppsspp_libretro.dll";
#else
    std::string core_path = "cores/ppsspp_libretro.so";
#endif
    std::string system_dir = "system";
    std::string save_dir = "saves";
    std::string iso_path;
    std::vector<std::string> library_dirs;
    std::string window_title = "BlueEmulator";
    int window_width = 1280;
    int window_height = 720;
    bool fullscreen = false;
    bool auto_boot = false;
    bool crt_scanlines = false;
    bool stretch_to_window = false;
    bool show_fps = false;
    bool use_system_file_dialog = false;
    float audio_volume = 0.70f;
    float ui_sound_volume = 0.70f;
    std::string internal_resolution = "1440x816";

    // Runtime/CLI flags (not persisted to host.cfg)
    bool cli_iso_override = false;
    int max_frames = 0; // 0 = unlimited; >0 exits cleanly after N frames
    std::string screenshot_path;
    bool open_overlay_on_end = false;
    bool verbose = false;
    bool start_gallery = false;
    bool start_gallery_detail = false;
    bool start_guide = false;
    bool no_splash = false;
    int test_save_slot = 0;
    std::filesystem::path runtime_config_path;
    std::filesystem::path runtime_user_dir;
};

// Resolves the read-only application root containing cores/, system/, and assets/.
std::filesystem::path resolve_app_root(const char* argv0);

// Resolves the writable directory for user saves and screenshots.
std::filesystem::path resolve_user_data_root(const std::filesystem::path& app_root);

// Resolves the writable host.cfg path (local config/host.cfg in portable mode, or XDG config when installed).
std::filesystem::path resolve_config_path(const std::filesystem::path& app_root);

// Resolves relative paths against base_root while leaving absolute paths intact.
std::filesystem::path resolve_path(const std::filesystem::path& app_root, const std::string& p);

// Ensures default library directories exist when none were configured.
void ensure_default_library_dirs(HostConfig& cfg, const std::filesystem::path& app_root);

HostConfig load_config(const std::filesystem::path& path);
bool save_config(const std::filesystem::path& path, const HostConfig& cfg);
void apply_cli_args(int argc, char** argv, HostConfig& cfg);
