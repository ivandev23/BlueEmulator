#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <io.h>
#else
#  include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

bool parse_bool(const std::string& val, bool fallback) {
    std::string lower = val;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") return true;
    if (lower == "0" || lower == "false" || lower == "no" || lower == "off") return false;
    return fallback;
}

std::vector<std::string> split_semicolon_list(const std::string& raw) {
    std::vector<std::string> out;
    std::stringstream ss(raw);
    std::string item;
    while (std::getline(ss, item, ';')) {
        std::string t = trim(item);
        if (!t.empty()) out.push_back(std::move(t));
    }
    return out;
}

fs::path path_from_utf8(const std::string& utf8) {
#ifdef _WIN32
    return fs::u8path(utf8);
#else
    return fs::path(utf8);
#endif
}

std::string utf8_from_env(const char* name) {
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, name, -1, nullptr, 0);
    if (wlen <= 1) return {};
    std::wstring wname(static_cast<size_t>(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wname.data(), wlen);
    const wchar_t* wval = _wgetenv(wname.c_str());
    if (!wval || wval[0] == L'\0') return {};
    int ulen = WideCharToMultiByte(CP_UTF8, 0, wval, -1, nullptr, 0, nullptr, nullptr);
    if (ulen <= 1) return {};
    std::string out(static_cast<size_t>(ulen - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wval, -1, out.data(), ulen, nullptr, nullptr);
    return out;
#else
    const char* val = std::getenv(name);
    return (val && val[0] != '\0') ? std::string(val) : std::string{};
#endif
}

} // namespace

fs::path resolve_app_root(const char* argv0) {
    std::error_code ec;
#ifdef _WIN32
    wchar_t exe_buf[32768];
    DWORD len = GetModuleFileNameW(nullptr, exe_buf, static_cast<DWORD>(std::size(exe_buf)));
    if (len > 0 && len < std::size(exe_buf)) {
        fs::path dir = fs::path(exe_buf).parent_path();
        if (fs::exists(dir / "cores", ec) || fs::exists(dir / "assets", ec)) return dir;
        if (fs::exists(dir.parent_path() / "cores", ec)) return dir.parent_path();
    }
#else
    fs::path self_exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !self_exe.empty()) {
        fs::path dir = self_exe.parent_path();
        if (fs::exists(dir / "cores", ec)) return dir;
        if (fs::exists(dir.parent_path() / "cores", ec)) return dir.parent_path();
        // AppImage layout: exe in <AppDir>/usr/bin, resources in <AppDir>
        if (fs::exists(dir.parent_path().parent_path() / "cores", ec)) return dir.parent_path().parent_path();
    }
#endif
    fs::path cwd = fs::current_path(ec);
    if (!ec && fs::exists(cwd / "cores", ec)) {
        return cwd;
    }
    if (argv0 && argv0[0] != '\0') {
        fs::path exe = fs::weakly_canonical(path_from_utf8(argv0), ec);
        if (!ec) {
            fs::path dir = exe.parent_path();
            if (fs::exists(dir / "cores", ec)) return dir;
            if (fs::exists(dir.parent_path() / "cores", ec)) return dir.parent_path();
        }
    }
#ifndef _WIN32
    if (fs::exists("/opt/blueemulator/cores", ec)) {
        return "/opt/blueemulator";
    }
#endif
    return cwd;
}

static bool is_system_install_dir(const fs::path& app_root) {
#ifdef _WIN32
    std::string s = app_root.u8string();
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (s.find("program files") != std::string::npos ||
        s.find("\\windows\\") != std::string::npos) {
        return true;
    }
    return _waccess(app_root.c_str(), 2) != 0;
#else
    std::string s = app_root.string();
    if (s.rfind("/opt/", 0) == 0 || s == "/opt" || s.rfind("/usr/", 0) == 0 || s == "/usr") {
        return true;
    }
    return access(app_root.c_str(), W_OK) != 0;
#endif
}

static fs::path resolve_xdg_subdir(const char* env_var, const char* home_fallback_rel) {
#ifdef _WIN32
    std::string base = utf8_from_env(env_var);
    if (!base.empty()) {
        return path_from_utf8(base) / "BlueEmulator";
    }
    std::string up = utf8_from_env("USERPROFILE");
    if (!up.empty()) {
        return path_from_utf8(up) / "AppData" / "Local" / "BlueEmulator";
    }
    return fs::current_path();
#else
    const char* xdg = std::getenv(env_var);
    if (xdg && xdg[0] != '\0') {
        return fs::path(xdg) / "BlueEmulator";
    }
    const char* home = std::getenv("HOME");
    if (home && home[0] != '\0') {
        return fs::path(home) / home_fallback_rel / "BlueEmulator";
    }
    return fs::current_path();
#endif
}

fs::path resolve_user_data_root(const fs::path& app_root) {
    if (!is_system_install_dir(app_root)) {
        return app_root;
    }
#ifdef _WIN32
    return resolve_xdg_subdir("LOCALAPPDATA", "AppData/Local");
#else
    return resolve_xdg_subdir("XDG_DATA_HOME", ".local/share");
#endif
}

fs::path resolve_config_path(const fs::path& app_root) {
    if (!is_system_install_dir(app_root)) {
        return app_root / "config" / "host.cfg";
    }
#ifdef _WIN32
    return resolve_xdg_subdir("APPDATA", "AppData/Roaming") / "host.cfg";
#else
    return resolve_xdg_subdir("XDG_CONFIG_HOME", ".config") / "host.cfg";
#endif
}

fs::path resolve_path(const std::filesystem::path& app_root, const std::string& p) {
    if (p.empty()) return {};
    fs::path candidate = path_from_utf8(p);
    if (candidate.is_absolute()) return candidate;
    return app_root / candidate;
}

void ensure_default_library_dirs(HostConfig& cfg, const fs::path& app_root) {
    if (!cfg.library_dirs.empty()) return;

    std::error_code ec;
    fs::path local_games = app_root / "games";
    if (fs::exists(local_games, ec)) {
        cfg.library_dirs.push_back("games");
    }

#ifdef _WIN32
    std::string home_utf8 = utf8_from_env("USERPROFILE");
#else
    std::string home_utf8 = utf8_from_env("HOME");
#endif
    if (!home_utf8.empty()) {
        fs::path home = path_from_utf8(home_utf8);
        for (const char* sub : {"Descargas", "Downloads", "Games", "Juegos", "ROMs"}) {
            fs::path candidate = home / sub;
            if (fs::exists(candidate, ec) && fs::is_directory(candidate, ec)) {
                cfg.library_dirs.push_back(candidate.u8string());
            }
        }
    }
}

HostConfig load_config(const fs::path& path) {
    HostConfig cfg;
    std::ifstream in(path);
    if (!in.is_open()) {
        return cfg;
    }

    std::string line;
    while (std::getline(in, line)) {
        std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') {
            continue;
        }
        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(trimmed.substr(0, eq));
        std::string val = trim(trimmed.substr(eq + 1));

        try {
            if (key == "core_path") cfg.core_path = val;
            else if (key == "system_dir") cfg.system_dir = val;
            else if (key == "save_dir") cfg.save_dir = val;
            else if (key == "iso_path") cfg.iso_path = val;
            else if (key == "library_dirs") cfg.library_dirs = split_semicolon_list(val);
            else if (key == "window_title") cfg.window_title = val;
            else if (key == "window_width") cfg.window_width = std::max(480, std::stoi(val));
            else if (key == "window_height") cfg.window_height = std::max(272, std::stoi(val));
            else if (key == "fullscreen") cfg.fullscreen = parse_bool(val, cfg.fullscreen);
            else if (key == "auto_boot") cfg.auto_boot = parse_bool(val, cfg.auto_boot);
            else if (key == "crt_scanlines") cfg.crt_scanlines = parse_bool(val, cfg.crt_scanlines);
            else if (key == "stretch_to_window") cfg.stretch_to_window = parse_bool(val, cfg.stretch_to_window);
            else if (key == "show_fps") cfg.show_fps = parse_bool(val, cfg.show_fps);
            else if (key == "use_system_file_dialog") cfg.use_system_file_dialog = parse_bool(val, cfg.use_system_file_dialog);
            else if (key == "snowflake_cursor") cfg.snowflake_cursor = parse_bool(val, cfg.snowflake_cursor);
            else if (key == "background_mode") {
                if (val == "vivid" || val == "subtle" || val == "minimal") {
                    cfg.background_mode = val;
                }
            }
            else if (key == "audio_volume") cfg.audio_volume = std::clamp(std::stof(val), 0.0f, 1.0f);
            else if (key == "ui_sound_volume") cfg.ui_sound_volume = std::clamp(std::stof(val), 0.0f, 1.0f);
            else if (key == "internal_resolution") cfg.internal_resolution = val;
        } catch (...) {
            // Keep default value on malformed line.
        }
    }
    return cfg;
}

bool save_config(const fs::path& path, const HostConfig& cfg) {
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) return false;

    std::string dirs_joined;
    for (size_t i = 0; i < cfg.library_dirs.size(); ++i) {
        if (i > 0) dirs_joined += ";";
        dirs_joined += cfg.library_dirs[i];
    }

    out << "# BlueEmulator configuration\n"
        << "core_path = " << cfg.core_path << "\n"
        << "system_dir = " << cfg.system_dir << "\n"
        << "save_dir = " << cfg.save_dir << "\n"
        << "iso_path = " << cfg.iso_path << "\n"
        << "library_dirs = " << dirs_joined << "\n"
        << "window_title = " << cfg.window_title << "\n"
        << "window_width = " << cfg.window_width << "\n"
        << "window_height = " << cfg.window_height << "\n"
        << "fullscreen = " << (cfg.fullscreen ? "true" : "false") << "\n"
        << "auto_boot = " << (cfg.auto_boot ? "true" : "false") << "\n"
        << "crt_scanlines = " << (cfg.crt_scanlines ? "true" : "false") << "\n"
        << "stretch_to_window = " << (cfg.stretch_to_window ? "true" : "false") << "\n"
        << "show_fps = " << (cfg.show_fps ? "true" : "false") << "\n"
        << "use_system_file_dialog = " << (cfg.use_system_file_dialog ? "true" : "false") << "\n"
        << "snowflake_cursor = " << (cfg.snowflake_cursor ? "true" : "false") << "\n"
        << "background_mode = " << cfg.background_mode << "\n"
        << "audio_volume = " << cfg.audio_volume << "\n"
        << "ui_sound_volume = " << cfg.ui_sound_volume << "\n"
        << "internal_resolution = " << cfg.internal_resolution << "\n";
    return out.good();
}

void apply_cli_args(int argc, char** argv, HostConfig& cfg) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--iso" && i + 1 < argc) {
            cfg.iso_path = argv[++i];
            cfg.cli_iso_override = true;
        } else if (arg == "--core" && i + 1 < argc) {
            cfg.core_path = argv[++i];
        } else if (arg == "--fullscreen") {
            cfg.fullscreen = true;
        } else if (arg == "--windowed") {
            cfg.fullscreen = false;
        } else if (arg == "--autoboot") {
            cfg.auto_boot = true;
        } else if (arg == "--scanlines") {
            cfg.crt_scanlines = true;
        } else if (arg == "--res" && i + 1 < argc) {
            cfg.internal_resolution = argv[++i];
        } else if (arg == "--max-frames" && i + 1 < argc) {
            try {
                cfg.max_frames = std::max(0, std::stoi(argv[++i]));
            } catch (...) {}
        } else if (arg == "--screenshot" && i + 1 < argc) {
            cfg.screenshot_path = argv[++i];
        } else if (arg == "--open-overlay") {
            cfg.open_overlay_on_end = true;
        } else if (arg == "--verbose" || arg == "-v") {
            cfg.verbose = true;
        } else if (arg == "--gallery") {
            cfg.start_gallery = true;
        } else if (arg == "--gallery-detail") {
            cfg.start_gallery = true;
            cfg.start_gallery_detail = true;
        } else if (arg == "--guide") {
            cfg.start_guide = true;
        } else if (arg == "--no-splash") {
            cfg.no_splash = true;
        } else if (arg == "--test-save-slot" && i + 1 < argc) {
            try {
                cfg.test_save_slot = std::clamp(std::stoi(argv[++i]), 0, 5);
            } catch (...) {}
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "BlueEmulator - Dedicated PPSSPP Libretro Frontend\n"
                      << "Usage: " << (argc > 0 ? argv[0] : "blue_emulator") << " [options] [game.iso]\n"
                      << "  --iso <path>       Boot directly into a PSP .iso/.cso image\n"
                      << "  --autoboot         Boot configured iso_path without stopping at launcher\n"
                      << "  --core <path>      Path to ppsspp_libretro.so\n"
                      << "  --fullscreen       Start in fullscreen mode\n"
                      << "  --windowed         Start in windowed mode\n"
                      << "  --scanlines        Enable subtle CRT scanline shader\n"
                      << "  --res <WxH>        Preferred internal resolution (e.g. 1440x816)\n";
        } else if (!arg.empty() && arg[0] != '-') {
            cfg.iso_path = arg;
            cfg.cli_iso_override = true;
        }
    }
}
