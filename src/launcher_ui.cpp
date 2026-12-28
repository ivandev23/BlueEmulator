#include "overlay_ui.hpp"
#include "gl_renderer.hpp"
#include "input_audio.hpp"
#include "libretro_host.hpp"

#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <commdlg.h>
#  include <objbase.h>
#  include <shlobj.h>
#else
#  include <fcntl.h>
#  include <signal.h>
#  include <sys/types.h>
#  include <sys/wait.h>
#  include <unistd.h>
#endif
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace {

inline ImVec4 rgba(const float c[4]) {
    return ImVec4(c[0], c[1], c[2], c[3]);
}

std::string to_lower_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool matches_filter(const PspGameMetadata& g, const char* query) {
    if (!query || query[0] == '\0') return true;
    std::string q = to_lower_copy(query);
    return to_lower_copy(g.title).find(q) != std::string::npos ||
           to_lower_copy(g.disc_id).find(q) != std::string::npos ||
           to_lower_copy(g.filename).find(q) != std::string::npos;
}

std::string trim_right_spaces(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

void pop_last_utf8_char(std::string& s) {
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) {
        s.pop_back();
    }
    if (!s.empty()) s.pop_back();
}

std::string ellipsize_line(ImFont* font, float size, const std::string& text, float max_w) {
    if (!font || text.empty()) return text;
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x <= max_w) {
        return text;
    }
    const char* kDots = "...";
    const float dots_w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, kDots).x;
    if (max_w <= dots_w) return kDots;
    std::string cur = text;
    while (!cur.empty()) {
        pop_last_utf8_char(cur);
        std::string trimmed = trim_right_spaces(cur);
        if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, (trimmed + kDots).c_str()).x <= max_w) {
            return trimmed + kDots;
        }
    }
    return kDots;
}

std::string fit_card_title(ImFont* font, float size, const std::string& text, float max_w) {
    if (!font || text.empty()) return text;
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x <= max_w) {
        return text;
    }
    size_t last_space = std::string::npos;
    size_t last_fit = 0;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t next = pos + 1;
        while (next < text.size() && (static_cast<unsigned char>(text[next]) & 0xC0) == 0x80) {
            ++next;
        }
        if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.substr(0, next).c_str()).x > max_w) {
            break;
        }
        if (text[pos] == ' ') last_space = pos;
        last_fit = next;
        pos = next;
    }
    if (last_fit == 0) return ellipsize_line(font, size, text, max_w);
    const size_t split = (last_space != std::string::npos && last_space > 0) ? last_space : last_fit;
    std::string line1 = trim_right_spaces(text.substr(0, split));
    size_t rest_start = split;
    while (rest_start < text.size() && text[rest_start] == ' ') ++rest_start;
    std::string line2 = ellipsize_line(font, size, text.substr(rest_start), max_w);
    return line2.empty() ? line1 : (line1 + "\n" + line2);
}

std::string format_mtime(const fs::path& p) {
    std::error_code ec;
    auto ftime = fs::last_write_time(p, ec);
    if (ec) return "-";
    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
    std::tm tm_val{};
#ifdef _WIN32
    localtime_s(&tm_val, &tt);
#else
    localtime_r(&tt, &tm_val);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm_val);
    return buf;
}

bool is_psp_ext(const fs::path& p) {
    std::string ext = to_lower_copy(p.extension().string());
    return ext == ".iso" || ext == ".cso" || ext == ".pbp";
}

void compute_cover_uv(float box_w, float box_h, int img_w, int img_h,
                      ImVec2& uv0, ImVec2& uv1, float focus_x = 0.5f) {
    uv0 = ImVec2(0.0f, 0.0f);
    uv1 = ImVec2(1.0f, 1.0f);
    if (img_w <= 0 || img_h <= 0 || box_w <= 0.0f || box_h <= 0.0f) return;

    float box_aspect = box_w / box_h;
    float img_aspect = static_cast<float>(img_w) / static_cast<float>(img_h);
    if (box_aspect > img_aspect) {
        float visible_h = img_aspect / box_aspect;
        float pad_v = (1.0f - visible_h) * 0.5f;
        uv0.y = std::max(0.0f, pad_v * 0.65f);
        uv1.y = std::min(1.0f, uv0.y + visible_h);
    } else {
        float visible_w = box_aspect / img_aspect;
        float fx = std::clamp(focus_x, 0.0f, 1.0f);
        float start_x = std::clamp(fx - visible_w * 0.5f, 0.0f, 1.0f - visible_w);
        uv0.x = start_x;
        uv1.x = start_x + visible_w;
    }
}

void apply_uv_zoom(ImVec2& uv0, ImVec2& uv1, float zoom) {
    if (zoom <= 1.0001f) return;
    ImVec2 center((uv0.x + uv1.x) * 0.5f, (uv0.y + uv1.y) * 0.5f);
    ImVec2 half((uv1.x - uv0.x) * 0.5f / zoom, (uv1.y - uv0.y) * 0.5f / zoom);
    uv0 = ImVec2(center.x - half.x, center.y - half.y);
    uv1 = ImVec2(center.x + half.x, center.y + half.y);
}

void draw_ambient_particles(ImDrawList* dl, ImVec2 origin, ImVec2 size, float t, bool subtle) {
    if (!dl || size.x <= 10.0f || size.y <= 10.0f) return;
    const int count = subtle ? 16 : 26;
    for (int i = 0; i < count; ++i) {
        const float seed = static_cast<float>(i) * 1.37f;
        const float step_x = subtle ? 0.061f : 0.039f;
        float x_norm = std::fmod((subtle ? 0.07f : 0.05f) + i * step_x +
                                     0.025f * std::sin(t * (subtle ? 0.35f : 0.38f) + seed),
                                 1.0f);
        if (x_norm < 0.0f) x_norm += 1.0f;
        const float speed = (subtle ? 0.018f : 0.017f) + (i % 4) * 0.0055f;
        const float y_norm = 1.0f - std::fmod(t * speed + i * (subtle ? 0.19f : 0.17f), 1.0f);
        const float radius = subtle
                                 ? (1.6f + static_cast<float>(i % 3) * 1.1f)
                                 : (1.8f + static_cast<float>(i % 4) * 0.85f);
        const float pulse = subtle ? (0.55f + 0.45f * std::sin(t * 1.4f + seed))
                                   : (0.50f + 0.50f * std::sin(t * 1.65f + seed));
        const ImVec2 pos(origin.x + x_norm * size.x, origin.y + y_norm * size.y);

        if (subtle) {
            const int alpha = static_cast<int>((18.0f + (i % 3) * 8.0f) * pulse);
            dl->AddCircleFilled(pos, radius, IM_COL32(191, 234, 255, alpha));
        } else {
            const int core_alpha = static_cast<int>((72.0f + (i % 3) * 28.0f) * pulse);
            const int halo_alpha = static_cast<int>(core_alpha * 0.28f);
            dl->AddCircleFilled(pos, radius * 2.5f, IM_COL32(191, 234, 255, halo_alpha), 14);
            dl->AddCircleFilled(pos, radius, IM_COL32(204, 240, 255, core_alpha), 12);
            if ((i % 4) == 0) {
                const float glint = radius * (1.85f + 0.35f * pulse);
                const ImU32 glint_col = IM_COL32(236, 250, 255, static_cast<int>(core_alpha * 0.85f));
                dl->AddLine(ImVec2(pos.x - glint, pos.y), ImVec2(pos.x + glint, pos.y), glint_col, 1.1f);
                dl->AddLine(ImVec2(pos.x, pos.y - glint), ImVec2(pos.x, pos.y + glint), glint_col, 1.1f);
            }
        }
    }
}

void draw_button_pulse_halo(ImDrawList* dl, ImVec2 b_min, ImVec2 b_max, float t) {
    float pulse = 0.5f + 0.5f * std::sin(t * 2.6f);
    int alpha = static_cast<int>(50.0f + 95.0f * pulse);
    float pad = 1.5f + 1.5f * pulse;
    dl->AddRect(ImVec2(b_min.x - pad, b_min.y - pad),
                ImVec2(b_max.x + pad, b_max.y + pad),
                IM_COL32(191, 234, 255, alpha), 0.0f, 0, 1.8f);
}

fs::path get_user_home_dir() {
#ifdef _WIN32
    if (const wchar_t* up = _wgetenv(L"USERPROFILE"); up && up[0] != L'\0') {
        return fs::path(up);
    }
    const wchar_t* hd = _wgetenv(L"HOMEDRIVE");
    const wchar_t* hp = _wgetenv(L"HOMEPATH");
    if (hd && hp) return fs::path(std::wstring(hd) + hp);
#else
    if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
        return fs::path(home);
    }
#endif
    std::error_code ec;
    return fs::current_path(ec);
}

fs::path resolve_browser_start(const HostConfig& cfg, const fs::path& app_root,
                               bool prefer_library_dir) {
    if (prefer_library_dir && !cfg.library_dirs.empty()) {
        return resolve_path(app_root, cfg.library_dirs[0]);
    }
    fs::path home = get_user_home_dir();
    if (!home.empty()) return home;
    return app_root;
}

bool save_host_config(const HostConfig& cfg, const fs::path& app_root) {
    fs::path p = cfg.runtime_config_path.empty() ? (app_root / "config" / "host.cfg")
                                                 : cfg.runtime_config_path;
    return save_config(p, cfg);
}

fs::path resolve_save_dir(const HostConfig& cfg, const fs::path& app_root) {
    fs::path base = cfg.runtime_user_dir.empty() ? app_root : cfg.runtime_user_dir;
    return resolve_path(base, cfg.save_dir);
}

} // namespace

void OverlayUI::open_file_browser(BrowserMode mode, const fs::path& start_dir) {
    browser_mode_ = mode;
    browser_open_popup_ = true;
    std::error_code ec;
    fs::path dir = start_dir;
    if (dir.empty() || !fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        dir = get_user_home_dir();
    }
    scan_browser_dir(dir);
}

void OverlayUI::request_file_dialog(BrowserMode mode, const fs::path& start_dir,
                                    const HostConfig& cfg, bool force_native) {
    if (force_native || cfg.use_system_file_dialog) {
        open_native_file_dialog(mode, start_dir);
    } else {
        open_file_browser(mode, start_dir);
    }
}

void OverlayUI::open_native_file_dialog(BrowserMode mode, const fs::path& start_dir) {
    if (native_dialog_running_.load()) return;
    if (native_dialog_thread_.joinable()) {
        native_dialog_thread_.join();
    }

    std::error_code ec;
    fs::path dir = start_dir;
    if (dir.empty() || !fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        dir = get_user_home_dir();
    }

#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lk(native_dialog_mutex_);
        native_dialog_ready_ = false;
        native_dialog_failed_ = false;
        native_dialog_paths_.clear();
        native_dialog_mode_ = mode;
    }

    native_dialog_running_.store(true);
    native_dialog_thread_ = std::thread([this, mode, dir]() {
        std::vector<fs::path> chosen;
        bool dialog_failed = false;

        if (mode == BrowserMode::PickFolder) {
            HRESULT hr_com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            IFileOpenDialog* dlg = nullptr;
            HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                          IID_IFileOpenDialog, reinterpret_cast<void**>(&dlg));
            if (SUCCEEDED(hr) && dlg) {
                DWORD opts = 0;
                if (SUCCEEDED(dlg->GetOptions(&opts))) {
                    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
                }
                dlg->SetTitle(L"Seleccionar carpeta de juegos PSP");
                IShellItem* init_item = nullptr;
                if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr,
                                                          IID_IShellItem, reinterpret_cast<void**>(&init_item))) &&
                    init_item) {
                    dlg->SetFolder(init_item);
                    init_item->Release();
                }
                if (SUCCEEDED(dlg->Show(nullptr))) {
                    IShellItem* res = nullptr;
                    if (SUCCEEDED(dlg->GetResult(&res)) && res) {
                        PWSTR wpath = nullptr;
                        if (SUCCEEDED(res->GetDisplayName(SIGDN_FILESYSPATH, &wpath)) && wpath) {
                            chosen.emplace_back(wpath);
                            CoTaskMemFree(wpath);
                        }
                        res->Release();
                    }
                }
                dlg->Release();
            } else {
                dialog_failed = true;
            }
            if (SUCCEEDED(hr_com)) {
                CoUninitialize();
            }
        } else {
            std::vector<wchar_t> file_buf(32768, L'\0');
            OPENFILENAMEW ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.lpstrFile = file_buf.data();
            ofn.nMaxFile = static_cast<DWORD>(file_buf.size());
            ofn.lpstrFilter = L"Juegos PSP (*.iso;*.cso;*.pbp)\0*.iso;*.cso;*.pbp\0Todos los archivos (*.*)\0*.*\0";
            ofn.nFilterIndex = 1;
            std::wstring init_dir = dir.wstring();
            ofn.lpstrInitialDir = init_dir.empty() ? nullptr : init_dir.c_str();
            ofn.lpstrTitle = L"Agregar juegos PSP (.iso / .cso / .pbp)";
            ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_EXPLORER |
                        OFN_ALLOWMULTISELECT | OFN_NOCHANGEDIR;

            if (GetOpenFileNameW(&ofn)) {
                const wchar_t* p = file_buf.data();
                std::wstring first = p;
                p += first.size() + 1;
                if (*p == L'\0') {
                    chosen.emplace_back(first);
                } else {
                    fs::path base(first);
                    while (*p != L'\0') {
                        std::wstring fname = p;
                        chosen.push_back(base / fname);
                        p += fname.size() + 1;
                    }
                }
            }
        }

        std::lock_guard<std::mutex> lk(native_dialog_mutex_);
        native_dialog_paths_ = std::move(chosen);
        native_dialog_failed_ = dialog_failed;
        native_dialog_ready_ = true;
        native_dialog_running_.store(false);
    });
#else
    std::string start_arg = dir.string();
    if (!start_arg.empty() && start_arg.back() != '/') {
        start_arg.push_back('/');
    }

    {
        std::lock_guard<std::mutex> lk(native_dialog_mutex_);
        native_dialog_ready_ = false;
        native_dialog_failed_ = false;
        native_dialog_paths_.clear();
        native_dialog_mode_ = mode;
    }

    native_dialog_running_.store(true);
    native_dialog_thread_ = std::thread([this, mode, start_arg]() {
        int pipefd[2] = {-1, -1};
        if (pipe(pipefd) != 0) {
            std::lock_guard<std::mutex> lk(native_dialog_mutex_);
            native_dialog_failed_ = true;
            native_dialog_ready_ = true;
            native_dialog_running_.store(false);
            return;
        }

        pid_t pid = fork();
        if (pid == 0) {
            close(pipefd[0]);
            dup2(pipefd[1], STDOUT_FILENO);
            close(pipefd[1]);
            int devnull = open("/dev/null", O_WRONLY);
            if (devnull >= 0) {
                dup2(devnull, STDERR_FILENO);
                close(devnull);
            }

            if (mode == BrowserMode::PickFolder) {
                std::string arg_fn = "--filename=" + start_arg;
                char* zargs[] = {
                    const_cast<char*>("zenity"),
                    const_cast<char*>("--file-selection"),
                    const_cast<char*>("--directory"),
                    const_cast<char*>("--title=Seleccionar carpeta de juegos PSP"),
                    const_cast<char*>(arg_fn.c_str()),
                    nullptr
                };
                execvp("zenity", zargs);

                char* kargs[] = {
                    const_cast<char*>("kdialog"),
                    const_cast<char*>("--getexistingdirectory"),
                    const_cast<char*>(start_arg.c_str()),
                    nullptr
                };
                execvp("kdialog", kargs);
            } else {
                std::string arg_fn = "--filename=" + start_arg;
                char* zargs[] = {
                    const_cast<char*>("zenity"),
                    const_cast<char*>("--file-selection"),
                    const_cast<char*>("--multiple"),
                    const_cast<char*>("--separator=\n"),
                    const_cast<char*>("--title=Agregar juegos PSP (.iso / .cso / .pbp)"),
                    const_cast<char*>(arg_fn.c_str()),
                    const_cast<char*>("--file-filter=Juegos PSP (.iso, .cso, .pbp) | *.iso *.cso *.pbp *.ISO *.CSO *.PBP"),
                    const_cast<char*>("--file-filter=Todos los archivos | *"),
                    nullptr
                };
                execvp("zenity", zargs);

                char* kargs[] = {
                    const_cast<char*>("kdialog"),
                    const_cast<char*>("--getopenfilename"),
                    const_cast<char*>(start_arg.c_str()),
                    const_cast<char*>("*.iso *.cso *.pbp | Juegos PSP"),
                    nullptr
                };
                execvp("kdialog", kargs);
            }
            _exit(127);
        }

        if (pid < 0) {
            close(pipefd[0]);
            close(pipefd[1]);
            std::lock_guard<std::mutex> lk(native_dialog_mutex_);
            native_dialog_failed_ = true;
            native_dialog_ready_ = true;
            native_dialog_running_.store(false);
            return;
        }

        native_dialog_pid_.store(static_cast<int>(pid));
        close(pipefd[1]);
        std::string stdout_buf;
        char chunk[1024];
        for (;;) {
            ssize_t n = read(pipefd[0], chunk, sizeof(chunk));
            if (n > 0) {
                stdout_buf.append(chunk, static_cast<size_t>(n));
            } else if (n == 0) {
                break;
            } else if (errno != EINTR) {
                break;
            }
        }
        close(pipefd[0]);

        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        native_dialog_pid_.store(-1);

        std::vector<fs::path> chosen;
        bool missing_tool = false;
        if (WIFEXITED(status)) {
            int code = WEXITSTATUS(status);
            if (code == 127) {
                missing_tool = true;
            } else if (code == 0 && !stdout_buf.empty()) {
                std::istringstream iss(stdout_buf);
                std::string line;
                while (std::getline(iss, line)) {
                    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
                        line.pop_back();
                    }
                    if (!line.empty()) {
                        chosen.emplace_back(line);
                    }
                }
            }
        }

        std::lock_guard<std::mutex> lk(native_dialog_mutex_);
        native_dialog_paths_ = std::move(chosen);
        native_dialog_failed_ = missing_tool;
        native_dialog_ready_ = true;
        native_dialog_running_.store(false);
    });
#endif
}

void OverlayUI::stop_native_file_dialog() {
#ifndef _WIN32
    int pid = native_dialog_pid_.load();
    if (pid > 0) {
        kill(static_cast<pid_t>(pid), SIGTERM);
    }
#endif
    if (native_dialog_thread_.joinable()) {
        native_dialog_thread_.join();
    }
    native_dialog_running_.store(false);
}

void OverlayUI::add_paths_to_library(const fs::path* paths, size_t count,
                                     BrowserMode mode, HostConfig& cfg,
                                     const fs::path& app_root) {
    if (!paths || count == 0) return;
    std::error_code ec;
    fs::path first_iso;
    int added_count = 0;

    for (size_t idx = 0; idx < count; ++idx) {
        const auto& p = paths[idx];
        if (mode == BrowserMode::PickFolder) {
            if (!fs::exists(p, ec) || !fs::is_directory(p, ec)) continue;
            std::string dir_str = p.u8string();
            if (std::find(cfg.library_dirs.begin(), cfg.library_dirs.end(), dir_str) ==
                cfg.library_dirs.end()) {
                cfg.library_dirs.push_back(dir_str);
            }
            ++added_count;
        } else {
            if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) continue;
            if (first_iso.empty()) first_iso = p;
            std::string dir_str = p.parent_path().u8string();
            if (!dir_str.empty() &&
                std::find(cfg.library_dirs.begin(), cfg.library_dirs.end(), dir_str) ==
                    cfg.library_dirs.end()) {
                cfg.library_dirs.push_back(dir_str);
            }
            ++added_count;
        }
    }

    if (added_count == 0) return;
    if (!first_iso.empty()) {
        cfg.iso_path = first_iso.u8string();
    }
    save_host_config(cfg, app_root);
    refresh_library(app_root, cfg);
    if (!first_iso.empty()) {
        select_game_by_path(first_iso);
        if (added_count == 1) {
            show_toast("Agregado a la biblioteca: " + first_iso.filename().string());
        } else {
            show_toast("Agregados " + std::to_string(added_count) + " juegos a la biblioteca");
        }
    } else {
        show_toast("Carpeta agregada a la biblioteca");
    }
}

void OverlayUI::poll_native_file_dialog(HostConfig& cfg, const fs::path& app_root) {
    bool ready = false;
    bool failed = false;
    BrowserMode mode = BrowserMode::None;
    std::vector<fs::path> paths;

    {
        std::lock_guard<std::mutex> lk(native_dialog_mutex_);
        if (native_dialog_ready_) {
            ready = true;
            failed = native_dialog_failed_;
            mode = native_dialog_mode_;
            paths = std::move(native_dialog_paths_);
            native_dialog_ready_ = false;
        }
    }

    if (!ready) return;
    if (native_dialog_thread_.joinable() && !native_dialog_running_.load()) {
        native_dialog_thread_.join();
    }
    if (failed) {
#ifdef _WIN32
        show_toast("No se pudo abrir el explorador de Windows; usando explorador integrado.", 3.5);
#else
        show_toast("No se encontro zenity/kdialog; usando explorador integrado.", 3.5);
#endif
        open_file_browser(mode, app_root);
        return;
    }
    if (!paths.empty()) {
        add_paths_to_library(paths.data(), paths.size(), mode, cfg, app_root);
    }
}

void OverlayUI::scan_browser_dir(const fs::path& dir) {
    std::error_code ec;
    fs::path resolved = fs::weakly_canonical(dir, ec);
    browser_dir_ = (ec || resolved.empty()) ? dir : resolved;
    browser_entries_.clear();
    browser_selected_ = -1;

    for (const auto& entry :
         fs::directory_iterator(browser_dir_, fs::directory_options::skip_permission_denied, ec)) {
        std::string name = entry.path().filename().u8string();
        if (name.empty() || name[0] == '.') continue;

        bool is_dir = entry.is_directory(ec);
        if (browser_mode_ == BrowserMode::PickFolder && !is_dir) continue;
        if (browser_mode_ == BrowserMode::PickIso && !is_dir) {
            if (!browser_show_all_files_ && !is_psp_ext(entry.path())) continue;
        }

        uint64_t sz = is_dir ? 0 : entry.file_size(ec);
        if (ec) sz = 0;
        browser_entries_.push_back({entry.path(), std::move(name), is_dir, sz});
    }

    std::sort(browser_entries_.begin(), browser_entries_.end(),
              [](const BrowserEntry& a, const BrowserEntry& b) {
                  if (a.is_dir != b.is_dir) return a.is_dir > b.is_dir;
                  return to_lower_copy(a.name) < to_lower_copy(b.name);
              });
}

void OverlayUI::render_file_browser_modal(InputAudioSystem& input_audio,
                                          HostConfig& cfg,
                                          const fs::path& app_root,
                                          OverlayActions& actions) {
    const char* modal_title = (browser_mode_ == BrowserMode::PickFolder)
                                  ? "Seleccionar Carpeta de Juegos##FileBrowser"
                                  : "Explorar Archivo de Juego PSP (.iso / .cso / .pbp)##FileBrowser";

    if (browser_open_popup_) {
        ImGui::OpenPopup(modal_title);
        browser_open_popup_ = false;
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(760.0f, 490.0f), ImGuiCond_Appearing);

    bool modal_open = (browser_mode_ != BrowserMode::None);
    if (ImGui::BeginPopupModal(modal_title, &modal_open, ImGuiWindowFlags_NoCollapse)) {
        fs::path home_path = get_user_home_dir();
        if (home_path.empty()) home_path = app_root;

        if (ImGui::Button("Inicio")) scan_browser_dir(home_path);
        ImGui::SameLine();
        std::error_code ec;
        if (fs::exists(home_path / "Descargas", ec)) {
            if (ImGui::Button("Descargas")) scan_browser_dir(home_path / "Descargas");
            ImGui::SameLine();
        } else if (fs::exists(home_path / "Downloads", ec)) {
            if (ImGui::Button("Downloads")) scan_browser_dir(home_path / "Downloads");
            ImGui::SameLine();
        }
        if (fs::exists(home_path / "Escritorio", ec)) {
            if (ImGui::Button("Escritorio")) scan_browser_dir(home_path / "Escritorio");
            ImGui::SameLine();
        } else if (fs::exists(home_path / "Desktop", ec)) {
            if (ImGui::Button("Desktop")) scan_browser_dir(home_path / "Desktop");
            ImGui::SameLine();
        }
#ifdef _WIN32
        if (ImGui::Button("Disco C:")) scan_browser_dir("C:\\");
        if (fs::exists("D:\\", ec)) {
            ImGui::SameLine();
            if (ImGui::Button("Disco D:")) scan_browser_dir("D:\\");
        }
#else
        if (ImGui::Button("Raiz /")) scan_browser_dir("/");
#endif
        ImGui::SameLine();
        if (ImGui::Button("Subir")) {
            if (browser_dir_.has_parent_path()) scan_browser_dir(browser_dir_.parent_path());
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.749f, 0.918f, 1.000f, 0.28f));
        if (ImGui::Button("Explorador del Sistema")) {
            BrowserMode req_mode = browser_mode_;
            fs::path req_dir = browser_dir_;
            browser_mode_ = BrowserMode::None;
            ImGui::CloseCurrentPopup();
            open_native_file_dialog(req_mode, req_dir);
        }
        ImGui::PopStyleColor();

        if (checkbox_with_sfx("Usar siempre explorador del sistema", &cfg.use_system_file_dialog,
                              input_audio, cfg)) {
            save_host_config(cfg, app_root);
        }
        if (browser_mode_ == BrowserMode::PickIso) {
            ImGui::SameLine();
            if (checkbox_with_sfx("Ver todos", &browser_show_all_files_, input_audio, cfg)) {
                scan_browser_dir(browser_dir_);
            }
        }

        ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Carpeta actual:");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", browser_dir_.string().c_str());

        ImGui::BeginChild("BrowserList", ImVec2(0.0f, -44.0f), true);
        if (ImGui::BeginTable("browser_tbl", 3,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                  ImGuiTableFlags_ScrollY)) {
            ImGui::TableSetupColumn("Nombre", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Tipo", ImGuiTableColumnFlags_WidthFixed, 95.0f);
            ImGui::TableSetupColumn("Tamano", ImGuiTableColumnFlags_WidthFixed, 95.0f);
            ImGui::TableHeadersRow();

            for (int i = 0; i < static_cast<int>(browser_entries_.size()); ++i) {
                const auto& e = browser_entries_[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();

                std::string label = (e.is_dir ? "[DIR] " : "") + e.name;
                bool selected = (browser_selected_ == i);
                const bool row_clicked = ImGui::Selectable(
                    label.c_str(), selected,
                    ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick);
                if (ImGui::IsItemFocused() && browser_selected_ != i) {
                    browser_selected_ = i;
                    ImGui::SetScrollHereY(0.5f);
                }
                const bool nav_activate = row_clicked && !ImGui::IsMouseDown(ImGuiMouseButton_Left);
                if (row_clicked) {
                    browser_selected_ = i;
                    if (ImGui::IsMouseDoubleClicked(0) || nav_activate) {
                        if (e.is_dir) {
                            scan_browser_dir(e.path);
                            break;
                        } else if (browser_mode_ == BrowserMode::PickIso) {
                            cfg.iso_path = e.path.string();
                            std::string dir_str = e.path.parent_path().string();
                            if (std::find(cfg.library_dirs.begin(), cfg.library_dirs.end(), dir_str) ==
                                cfg.library_dirs.end()) {
                                cfg.library_dirs.push_back(dir_str);
                            }
                            save_host_config(cfg, app_root);
                            actions.request_load_iso = e.path.string();
                            trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Confirm);
                            browser_mode_ = BrowserMode::None;
                            ImGui::CloseCurrentPopup();
                            break;
                        }
                    }
                }

                ImGui::TableNextColumn();
                if (e.is_dir) {
                    ImGui::TextDisabled("Carpeta");
                } else {
                    ImGui::TextColored(rgba(HostPalette::kAccentCyan), "%s",
                                       to_lower_copy(e.path.extension().string()).c_str());
                }

                ImGui::TableNextColumn();
                if (e.is_dir) {
                    ImGui::TextDisabled("-");
                } else {
                    ImGui::TextUnformatted(format_file_size(e.size_bytes).c_str());
                }
            }
            ImGui::EndTable();
        }
        ImGui::EndChild();

        if (browser_mode_ == BrowserMode::PickFolder) {
            fs::path target_dir = browser_dir_;
            if (browser_selected_ >= 0 &&
                browser_selected_ < static_cast<int>(browser_entries_.size()) &&
                browser_entries_[browser_selected_].is_dir) {
                target_dir = browser_entries_[browser_selected_].path;
            }
            if (ImGui::Button("Anadir Carpeta a Biblioteca", ImVec2(240.0f, 32.0f))) {
                std::string s = target_dir.string();
                if (std::find(cfg.library_dirs.begin(), cfg.library_dirs.end(), s) ==
                    cfg.library_dirs.end()) {
                    cfg.library_dirs.push_back(s);
                    save_host_config(cfg, app_root);
                }
                actions.request_rescan_library = true;
                browser_mode_ = BrowserMode::None;
                ImGui::CloseCurrentPopup();
            }
        } else {
            bool can_open = browser_selected_ >= 0 &&
                            browser_selected_ < static_cast<int>(browser_entries_.size());
            if (!can_open) ImGui::BeginDisabled();
            const bool sel_is_dir =
                can_open && browser_entries_[browser_selected_].is_dir;
            if (button_with_sfx(sel_is_dir ? "Entrar en Carpeta" : "Abrir y Jugar", 175.0f, 32.0f,
                                sel_is_dir ? UiSfx::Button : UiSfx::Confirm, input_audio, cfg)) {
                const auto chosen = browser_entries_[browser_selected_];
                if (chosen.is_dir) {
                    scan_browser_dir(chosen.path);
                } else {
                    add_paths_to_library(&chosen.path, 1, BrowserMode::PickIso, cfg, app_root);
                    actions.request_load_iso = chosen.path.string();
                    browser_mode_ = BrowserMode::None;
                    ImGui::CloseCurrentPopup();
                }
            }
            if (!sel_is_dir) {
                ImGui::SameLine();
                if (ImGui::Button("Agregar a Biblioteca", ImVec2(195.0f, 32.0f))) {
                    const auto chosen = browser_entries_[browser_selected_];
                    add_paths_to_library(&chosen.path, 1, BrowserMode::PickIso, cfg, app_root);
                    browser_mode_ = BrowserMode::None;
                    ImGui::CloseCurrentPopup();
                }
            }
            if (!can_open) ImGui::EndDisabled();
        }

        ImGui::SameLine();
        if (button_with_sfx("Cancelar", 110.0f, 32.0f, UiSfx::Back, input_audio, cfg) ||
            (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))) {
            if (!explicit_sfx_played_) {
                trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Back);
            }
            browser_mode_ = BrowserMode::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open) {
        browser_mode_ = BrowserMode::None;
    }
}

void OverlayUI::render_launcher_hub(LibretroHost& host,
                                    const GLRenderer& renderer,
                                    InputAudioSystem& input_audio,
                                    HostConfig& cfg,
                                    const fs::path& app_root,
                                    double current_fps,
                                    OverlayActions& actions) {
    poll_native_file_dialog(cfg, app_root);

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(vp->Size, ImGuiCond_Always);

    ImGuiWindowFlags root_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                  ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                  ImGuiWindowFlags_NoBringToFrontOnFocus |
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if (splash_active_) {
        root_flags |= ImGuiWindowFlags_NoInputs;
    }

    if (ImGui::Begin("##LauncherHub", nullptr, root_flags)) {
        if (library_.empty()) {
            gallery_detail_open_ = false;
        }
        const bool has_valid_sel =
            selected_game_ >= 0 && selected_game_ < static_cast<int>(library_.size());
        const bool show_cover_bg = gallery_mode_ && gallery_detail_open_ && has_valid_sel;

        ImVec2 win_pos = ImGui::GetWindowPos();
        ImVec2 win_sz = ImGui::GetWindowSize();
        ImVec2 win_max(win_pos.x + win_sz.x, win_pos.y + win_sz.y);
        ImDrawList* root_dl = ImGui::GetWindowDrawList();

        if (show_cover_bg) {
            const auto& bg_game = library_[selected_game_];
            GLuint bg_tex = bg_game.pic1_tex != 0 ? bg_game.pic1_tex
                                                  : (bg_game.icon_tex != 0 ? bg_game.icon_tex : app_bg_tex_);
            int bg_w = bg_game.pic1_tex != 0 ? bg_game.pic1_w
                                             : (bg_game.icon_tex != 0 ? bg_game.icon_w : app_bg_w_);
            int bg_h = bg_game.pic1_tex != 0 ? bg_game.pic1_h
                                             : (bg_game.icon_tex != 0 ? bg_game.icon_h : app_bg_h_);
            if (bg_tex != 0 && bg_w > 0 && bg_h > 0) {
                ImVec2 uv0(0.0f, 0.0f), uv1(1.0f, 1.0f);
                compute_cover_uv(win_sz.x, win_sz.y, bg_w, bg_h, uv0, uv1);
                apply_uv_zoom(uv0, uv1, 1.0f + 0.035f * (1.0f - hero_fade_));
                int bg_alpha = static_cast<int>(225.0f * std::clamp(hero_fade_, 0.20f, 1.0f));
                root_dl->AddImage(static_cast<ImTextureID>(bg_tex), win_pos, win_max, uv0, uv1,
                                  IM_COL32(238, 246, 255, bg_alpha));
                root_dl->AddRectFilledMultiColor(
                    win_pos, win_max,
                    IM_COL32(17, 19, 24, 105), IM_COL32(17, 19, 24, 105),
                    IM_COL32(17, 19, 24, 210), IM_COL32(17, 19, 24, 210));
            }
        } else if (cfg.background_mode != "minimal" && app_bg_tex_ != 0) {
            ImVec2 uv0(0.0f, 0.0f), uv1(1.0f, 1.0f);
            compute_cover_uv(win_sz.x, win_sz.y, app_bg_w_, app_bg_h_, uv0, uv1);
            root_dl->AddImage(static_cast<ImTextureID>(app_bg_tex_), win_pos, win_max,
                              uv0, uv1, IM_COL32(210, 228, 245, 145));
        }
        if (cfg.background_mode != "minimal") {
            draw_ambient_particles(root_dl, win_pos, win_sz, anim_time_,
                                   cfg.background_mode == "subtle");
        }
        ImGui::PushStyleColor(ImGuiCol_ChildBg,
                              ImVec4(0.067f, 0.075f, 0.094f, show_cover_bg ? 0.54f : 0.64f));

        if (!splash_active_ && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
            !ImGui::GetIO().WantTextInput) {
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false)) {
                set_gallery_mode(!gallery_mode_);
                trigger_ui_sound(input_audio, cfg);
            }
            if (gallery_mode_ && gallery_detail_open_ && !had_modal_or_active_prev_ &&
                (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
                 ImGui::IsKeyPressed(ImGuiKey_Escape, false))) {
                gallery_detail_open_ = false;
                gallery_focus_covers_ = true;
                hero_fade_ = 0.20f;
                trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Back);
            }
            if (!library_.empty()) {
                int tab_delta = (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) ? 1 : 0) -
                                (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) ? 1 : 0);
                if (tab_delta != 0) {
                    if (gallery_mode_ && !gallery_detail_open_) {
                        const int n_games = static_cast<int>(library_.size());
                        selected_game_ = (selected_game_ + tab_delta + n_games) % n_games;
                        gallery_focus_covers_ = true;
                    } else {
                        launcher_tab_req_ = (launcher_tab_idx_ + tab_delta + 5) % 5;
                    }
                    trigger_ui_sound(input_audio, cfg);
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) && has_valid_sel) {
                const auto& g_start = library_[selected_game_];
                cfg.iso_path = g_start.path.string();
                save_host_config(cfg, app_root);
                actions.request_load_iso = g_start.path.string();
                trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Confirm);
            }
        }

        // Header bar
        ImGui::BeginChild("HeaderBar", ImVec2(0.0f, 54.0f), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (app_icon_tex_ != 0) {
            draw_rounded_image(app_icon_tex_, 30.0f, 30.0f, 7.0f,
                               IM_COL32(191, 234, 255, 150));
            ImGui::SameLine(0.0f, 10.0f);
        }
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.0f);
        push_bold(20.0f);
        ImGui::TextColored(rgba(HostPalette::kBrandBlue), "BlueEmulator");
        pop_font();
        ImGui::SameLine();
        push_small();
        ImGui::TextDisabled("|  Cliente PSP (PPSSPP %s)",
                            host.system_info().library_version ? host.system_info().library_version : "");
        pop_font();

        float right_x = ImGui::GetWindowWidth() - 690.0f;
        if (right_x > 400.0f) {
            ImGui::SameLine(right_x);
        } else {
            ImGui::SameLine();
        }
        const bool was_gallery = gallery_mode_;
        if (was_gallery) {
            ImGui::PushStyleColor(ImGuiCol_Button, rgba(HostPalette::kIceBlue));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.84f, 0.95f, 1.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, rgba(HostPalette::kBgDark));
        }
        if (ImGui::Button("Galeria", ImVec2(78.0f, 28.0f))) {
            set_gallery_mode(true);
        }
        if (was_gallery) ImGui::PopStyleColor(3);
        ImGui::SameLine(0.0f, 4.0f);
        if (!was_gallery) {
            ImGui::PushStyleColor(ImGuiCol_Button, rgba(HostPalette::kIceBlue));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.84f, 0.95f, 1.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, rgba(HostPalette::kBgDark));
        }
        if (ImGui::Button("Lista", ImVec2(68.0f, 28.0f))) {
            set_gallery_mode(false);
        }
        if (!was_gallery) ImGui::PopStyleColor(3);
        ImGui::SameLine(0.0f, 12.0f);
        push_small();
        std::string ctrl_lbl = input_audio.primary_controller_name();
        if (ctrl_lbl.size() > 14) {
            ctrl_lbl = ctrl_lbl.substr(0, 12) + "..";
        }
        ImGui::TextDisabled("Mando: %s", ctrl_lbl.c_str());
        pop_font();
        ImGui::SameLine(0.0f, 10.0f);
        if (ImGui::Button("Opciones", ImVec2(84.0f, 28.0f))) {
            options_modal_open_ = true;
            options_open_popup_ = true;
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button(cfg.fullscreen ? "Ventana (F11)##fs_btn" : "Pantalla Completa##fs_btn", ImVec2(158.0f, 28.0f))) {
            actions.request_toggle_fullscreen = true;
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button("Salir", ImVec2(74.0f, 28.0f))) {
            actions.request_quit = true;
        }
        suppress_last_item_auto_sfx();
        ImGui::EndChild();

        ImGui::Spacing();

        if (gallery_mode_) {
            if (!gallery_detail_open_) {
                // Toolbar (Cover Showcase Mode)
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 8.0f));
                ImGui::BeginChild("GalleryToolbar", ImVec2(0.0f, 44.0f), true,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                push_bold();
                ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Galeria (%zu)", library_.size());
                pop_font();
                ImGui::SameLine(0.0f, 14.0f);
                if (ImGui::Button("Explorar ISO...", ImVec2(126.0f, 28.0f))) {
                    request_file_dialog(BrowserMode::PickIso,
                                        resolve_browser_start(cfg, app_root, true), cfg);
                }
                ImGui::SameLine(0.0f, 6.0f);
                if (ImGui::Button("+ Carpeta", ImVec2(92.0f, 28.0f))) {
                    request_file_dialog(BrowserMode::PickFolder,
                                        resolve_browser_start(cfg, app_root, false), cfg);
                }
                ImGui::SameLine(0.0f, 6.0f);
                if (ImGui::Button("Recargar", ImVec2(86.0f, 28.0f))) {
                    actions.request_rescan_library = true;
                }
                ImGui::SameLine(0.0f, 14.0f);
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputTextWithHint("##gal_search", "Buscar titulo o ID (ej: ULUS10409)...",
                                         library_filter_buf_, sizeof(library_filter_buf_));
                ImGui::EndChild();
                ImGui::PopStyleVar();

                // Restore focus onto covers if nav cursor wasn't on any item yet and a direction key is pressed
                if (!splash_active_ && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
                    !ImGui::GetIO().WantTextInput && GImGui && GImGui->NavId == 0) {
                    if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) {
                        gallery_focus_covers_ = true;
                    }
                }

                // Top-left aligned fixed 180x260 grid with 16px margin and 16px spacing
                constexpr float kMargin = 16.0f;
                constexpr float kCardW = 180.0f;
                constexpr float kCardH = 260.0f;
                constexpr float kGap = 16.0f;

                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kMargin, kMargin));
                ImGui::BeginChild("GalleryGrid", ImVec2(0.0f, -24.0f), true);
                std::vector<int> filtered;
                for (int i = 0; i < static_cast<int>(library_.size()); ++i) {
                    if (matches_filter(library_[i], library_filter_buf_)) filtered.push_back(i);
                }

                if (filtered.empty()) {
                    ImGui::Spacing();
                    ImGui::TextColored(rgba(HostPalette::kAccentCyan),
                                       "No se encontraron juegos PSP.");
                    ImGui::Spacing();
                    if (ImGui::Button("Explorar Archivo de Juego...", ImVec2(230.0f, 36.0f))) {
                        request_file_dialog(BrowserMode::PickIso,
                                            resolve_browser_start(cfg, app_root, true), cfg);
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Anadir Carpeta a Biblioteca", ImVec2(230.0f, 36.0f))) {
                        request_file_dialog(BrowserMode::PickFolder,
                                            resolve_browser_start(cfg, app_root, false), cfg);
                    }
                } else {
                    const bool sel_in_filtered =
                        std::find(filtered.begin(), filtered.end(), selected_game_) != filtered.end();
                    if (!sel_in_filtered) {
                        selected_game_ = filtered[0];
                    }

                    const float avail_w = std::max(kCardW, ImGui::GetContentRegionAvail().x);
                    const int cols = std::max(
                        1, static_cast<int>(std::floor((avail_w + kGap + 0.5f) / (kCardW + kGap))));
                    const int total_cards = static_cast<int>(filtered.size());
                    const int rows = (total_cards + cols - 1) / cols;

                    const float base_x = ImGui::GetCursorPosX();
                    const float base_y = ImGui::GetCursorPosY();
                    const float total_grid_h = rows * kCardH + std::max(0, rows - 1) * kGap;

                    ImFont* tf = font_title_ ? font_title_ : ImGui::GetFont();
                    ImFont* mf = font_mono_ ? font_mono_ : ImGui::GetFont();
                    ImFont* bf = font_bold_ ? font_bold_ : ImGui::GetFont();
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    static int s_last_scroll_game = -1;

                    for (size_t idx = 0; idx < filtered.size(); ++idx) {
                        const int i = filtered[idx];
                        const auto& g = library_[i];
                        const int r = static_cast<int>(idx) / cols;
                        const int c = static_cast<int>(idx) % cols;
                        const float card_rel_x = base_x + c * (kCardW + kGap);
                        const float card_rel_y = base_y + r * (kCardH + kGap);

                        ImGui::SetCursorPos(ImVec2(card_rel_x, card_rel_y));
                        ImGui::PushID(i);
                        const bool card_pressed = ImGui::InvisibleButton(
                            "##gal_hit", ImVec2(kCardW, kCardH), ImGuiButtonFlags_EnableNav);
                        const bool hovered = ImGui::IsItemHovered();
                        const bool focused = ImGui::IsItemFocused();
                        bool just_focused = false;

                        if (gallery_focus_covers_ && !splash_active_ && i == selected_game_) {
                            ImGuiWindow* grid_win = ImGui::GetCurrentWindow();
                            if (grid_win && GImGui &&
                                !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
                                ImGui::FocusWindow(grid_win);
                                ImGui::SetFocusID(ImGui::GetItemID(), grid_win);
                                GImGui->NavCursorVisible = true;
                                GImGui->NavHighlightItemUnderNav = true;
                                just_focused = true;
                            }
                            gallery_focus_covers_ = false;
                        }

                        if (focused) {
                            if (selected_game_ != i) {
                                selected_game_ = i;
                                just_focused = true;
                            } else if (s_last_scroll_game != i) {
                                just_focused = true;
                            }
                        }

                        if (just_focused) {
                            s_last_scroll_game = i;
                            const float vis_top = ImGui::GetScrollY();
                            const float vis_h = ImGui::GetWindowHeight();
                            const float item_top = card_rel_y - kMargin;
                            const float item_bot = card_rel_y + kCardH + kMargin;
                            if (item_top < vis_top) {
                                ImGui::SetScrollY(std::max(0.0f, item_top));
                            } else if (item_bot > vis_top + vis_h) {
                                ImGui::SetScrollY(item_bot - vis_h);
                            }
                        }

                        const bool is_sel = (i == selected_game_);
                        float& anim_t = card_hover_anim_[i];
                        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.08f);
                        const float target_t = (focused || is_sel) ? 1.0f : (hovered ? 0.85f : 0.0f);
                        anim_t += (target_t - anim_t) * (1.0f - std::exp(-13.0f * dt));

                        const ImVec2 cpos = ImGui::GetItemRectMin();
                        const ImVec2 cmax = ImGui::GetItemRectMax();

                        // Artwork background
                        const GLuint bg_tex = g.pic1_tex != 0 ? g.pic1_tex : g.icon_tex;
                        const int bg_w = g.pic1_tex != 0 ? g.pic1_w : g.icon_w;
                        const int bg_h = g.pic1_tex != 0 ? g.pic1_h : g.icon_h;
                        if (bg_tex != 0 && bg_w > 0 && bg_h > 0) {
                            ImVec2 uv0, uv1;
                            compute_cover_uv(kCardW, kCardH, bg_w, bg_h, uv0, uv1, 0.58f);
                            apply_uv_zoom(uv0, uv1, 1.0f + 0.055f * anim_t);
                            const int bright = static_cast<int>(212.0f + 43.0f * anim_t);
                            dl->AddImageRounded(static_cast<ImTextureID>(bg_tex), cpos, cmax,
                                                uv0, uv1, IM_COL32(bright, bright, 255, 255), 8.0f);
                            dl->AddRectFilledMultiColor(
                                cpos, ImVec2(cmax.x, cpos.y + kCardH * 0.42f),
                                IM_COL32(17, 19, 24, 100), IM_COL32(17, 19, 24, 100),
                                IM_COL32(17, 19, 24, 15), IM_COL32(17, 19, 24, 15));
                            dl->AddRectFilledMultiColor(
                                ImVec2(cpos.x, cpos.y + kCardH * 0.42f), cmax,
                                IM_COL32(17, 19, 24, 22), IM_COL32(17, 19, 24, 22),
                                IM_COL32(17, 19, 24, 248), IM_COL32(17, 19, 24, 250));
                        } else {
                            dl->AddRectFilled(cpos, cmax, IM_COL32(22, 26, 34, 240), 8.0f);
                        }

                        // Highlight / focus border
                        const int b_r = static_cast<int>(90.0f + 101.0f * anim_t);
                        const int b_g = static_cast<int>(125.0f + 109.0f * anim_t);
                        const int b_b = static_cast<int>(155.0f + 100.0f * anim_t);
                        const int b_a = static_cast<int>(95.0f + 160.0f * anim_t);
                        if (focused) {
                            dl->AddRect(ImVec2(cpos.x - 2.0f, cpos.y - 2.0f),
                                        ImVec2(cmax.x + 2.0f, cmax.y + 2.0f),
                                        IM_COL32(191, 234, 255, 115), 9.0f, 0, 2.0f);
                        }
                        dl->AddRect(cpos, cmax, IM_COL32(b_r, b_g, b_b, b_a), 8.0f, 0,
                                    (focused ? 2.4f : 1.2f) + 1.0f * anim_t);

                        // Top-left ICON0 logo scaled for 180x260
                        if (g.icon_tex != 0) {
                            const ImVec2 icon_min(cpos.x + 10.0f, cpos.y + 10.0f - 1.5f * anim_t);
                            const ImVec2 icon_max(icon_min.x + 72.0f, icon_min.y + 40.0f);
                            dl->AddImageRounded(static_cast<ImTextureID>(g.icon_tex),
                                                icon_min, icon_max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                                                IM_COL32_WHITE, 5.0f);
                            dl->AddRect(icon_min, icon_max,
                                        IM_COL32(191, 234, 255, static_cast<int>(125.0f + 125.0f * anim_t)),
                                        5.0f, 0, 1.2f);
                        }

                        // Top-right format badge
                        std::string fmt_tag = g.extension;
                        if (!fmt_tag.empty() && fmt_tag[0] == '.') fmt_tag.erase(0, 1);
                        for (char& ch : fmt_tag) {
                            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                        }
                        if (!fmt_tag.empty()) {
                            const ImVec2 fsz = mf->CalcTextSizeA(11.0f, FLT_MAX, 0.0f, fmt_tag.c_str());
                            const ImVec2 pmin(cmax.x - fsz.x - 20.0f, cpos.y + 10.0f);
                            const ImVec2 pmax(cmax.x - 10.0f, pmin.y + 18.0f);
                            dl->AddRectFilled(pmin, pmax, IM_COL32(17, 19, 24, 210), 2.0f);
                            dl->AddRect(pmin, pmax, IM_COL32(191, 234, 255, 130), 2.0f);
                            dl->AddText(mf, 11.0f, ImVec2(pmin.x + 5.0f, pmin.y + 3.0f),
                                        IM_COL32(191, 234, 255, 245), fmt_tag.c_str());
                        }

                        // Compact bottom button ("Info")
                        const ImVec2 cta_min(cpos.x + 10.0f, cmax.y - 34.0f);
                        const ImVec2 cta_max(cmax.x - 10.0f, cmax.y - 10.0f);
                        const bool lit = focused || hovered || is_sel;
                        if (lit) {
                            dl->AddRectFilled(cta_min, cta_max, IM_COL32(191, 234, 255, 238), 0.0f);
                        } else {
                            dl->AddRectFilled(cta_min, cta_max, IM_COL32(22, 27, 36, 205), 0.0f);
                            dl->AddRect(cta_min, cta_max, IM_COL32(191, 234, 255, 95), 0.0f);
                        }
                        const char* cta_txt = "Info";
                        const ImVec2 ctsz = bf->CalcTextSizeA(13.5f, FLT_MAX, 0.0f, cta_txt);
                        dl->AddText(bf, 13.5f,
                                    ImVec2(cta_min.x + (cta_max.x - cta_min.x - ctsz.x) * 0.5f,
                                           cta_min.y + (cta_max.y - cta_min.y - ctsz.y) * 0.5f),
                                    lit ? IM_COL32(17, 19, 24, 255) : IM_COL32(191, 234, 255, 230),
                                    cta_txt);

                        // Compact metadata & ellipsized title scaled to 180x260
                        const float inner_w = kCardW - 20.0f;
                        const float meta_y = cta_min.y - 17.0f;
                        const std::string meta_raw =
                            (g.disc_id.empty() ? fmt_tag : g.disc_id) + " | " +
                            format_file_size(g.file_size_bytes);
                        const std::string meta_line = ellipsize_line(mf, 11.5f, meta_raw, inner_w);
                        dl->AddText(mf, 11.5f, ImVec2(cpos.x + 10.0f, meta_y),
                                    IM_COL32(138, 212, 248, 245), meta_line.c_str());

                        const std::string title_fit = fit_card_title(tf, 14.5f, g.title, inner_w);
                        const ImVec2 tsz = tf->CalcTextSizeA(14.5f, FLT_MAX, 0.0f, title_fit.c_str());
                        const float title_y = std::max(cpos.y + 56.0f, meta_y - 4.0f - tsz.y);
                        const ImVec4 title_clip(cpos.x + 8.0f, cpos.y + 54.0f,
                                                cmax.x - 8.0f, meta_y - 2.0f);
                        dl->AddText(tf, 14.5f, ImVec2(cpos.x + 10.0f, title_y),
                                    lit ? IM_COL32(246, 252, 255, 255) : IM_COL32(226, 236, 246, 242),
                                    title_fit.c_str(), nullptr, 0.0f, &title_clip);

                        if (card_pressed) {
                            selected_game_ = i;
                            gallery_detail_open_ = true;
                            gallery_focus_detail_ = true;
                            hero_fade_ = 0.12f;
                            hero_slide_ = 12.0f;
                        }

                        ImGui::PopID();
                    }

                    ImGui::SetCursorPos(ImVec2(base_x, base_y + total_grid_h));
                    ImGui::Dummy(ImVec2(1.0f, 0.0f));
                }
                ImGui::EndChild(); // GalleryGrid
                ImGui::PopStyleVar();

                push_small(13.5f);
                ImGui::TextDisabled(
                    "Galeria: D-Pad / Stick / Flechas navegan caratulas  |  A / Clic: abrir Info  |  L1/R1: cambiar juego  |  Start: jugar directo  |  Y: modo Lista");
                pop_font();
            } else {
                // Opened Game Detail View with Selected Cover Wallpaper Behind Everything
                const auto& g_det = library_[selected_game_];
                ImGui::BeginChild("GalleryDetailBar", ImVec2(0.0f, 44.0f), true,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                if (button_with_sfx("< Volver a Caratulas", 190.0f, 28.0f, UiSfx::Back,
                                    input_audio, cfg)) {
                    gallery_detail_open_ = false;
                    gallery_focus_covers_ = true;
                    hero_fade_ = 0.20f;
                }
                ImGui::SameLine(0.0f, 14.0f);
                push_title(18.0f);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.0f);
                ImGui::TextColored(rgba(HostPalette::kHighlightText), "%s", g_det.title.c_str());
                pop_font();
                ImGui::SameLine(0.0f, 12.0f);
                push_small(13.5f);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4.0f);
                ImGui::TextDisabled("B / Esc: Volver  |  L1 / R1: Pestanas  |  Start: Jugar directo");
                pop_font();
                ImGui::EndChild();

                ImGui::Spacing();
                render_game_detail_panel(host, renderer, input_audio, cfg, app_root,
                                         current_fps, actions, true);
            }
        } else {
        // Left sidebar: Library list & folder actions
        ImGui::BeginChild("LibrarySidebar", ImVec2(364.0f, 0.0f), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        push_bold();
        ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Biblioteca de Juegos (%zu)",
                           library_.size());
        pop_font();
        ImGui::Separator();

        if (ImGui::Button("Explorar ISO...", ImVec2(130.0f, 30.0f))) {
            request_file_dialog(BrowserMode::PickIso,
                                resolve_browser_start(cfg, app_root, true), cfg);
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Carpeta", ImVec2(96.0f, 30.0f))) {
            request_file_dialog(BrowserMode::PickFolder,
                                resolve_browser_start(cfg, app_root, false), cfg);
        }
        ImGui::SameLine();
        if (ImGui::Button("Recargar", ImVec2(-1.0f, 30.0f))) {
            actions.request_rescan_library = true;
        }

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##lib_search", "Buscar titulo o ID (ej: ULUS10409)...",
                                 library_filter_buf_, sizeof(library_filter_buf_));

        ImGui::BeginChild("GameCards", ImVec2(0.0f, -110.0f), false);
        {
            ImFont* tf = font_title_ ? font_title_ : ImGui::GetFont();
            ImFont* mf = font_mono_ ? font_mono_ : ImGui::GetFont();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float row_w = std::max(200.0f, ImGui::GetContentRegionAvail().x);
            for (int i = 0; i < static_cast<int>(library_.size()); ++i) {
                const auto& g = library_[i];
                if (!matches_filter(g, library_filter_buf_)) continue;

                ImGui::PushID(i);
                const bool is_sel = (i == selected_game_);
                const float anim_t =
                    (i < static_cast<int>(card_hover_anim_.size())) ? card_hover_anim_[i] : 0.0f;
                const ImVec2 rpos = ImGui::GetCursorScreenPos();
                const bool card_pressed = ImGui::InvisibleButton(
                    "##card_hit", ImVec2(row_w, 64.0f), ImGuiButtonFlags_EnableNav);
                const bool card_hov = ImGui::IsItemHovered();
                const bool card_focused = ImGui::IsItemFocused();
                if (card_focused && selected_game_ != i) {
                    selected_game_ = i;
                    ImGui::SetScrollHereY(0.5f);
                }
                if (i < static_cast<int>(card_hover_anim_.size())) {
                    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.08f);
                    const float target_t =
                        (is_sel || card_focused) ? 1.0f : (card_hov ? 0.70f : 0.0f);
                    card_hover_anim_[i] += (target_t - card_hover_anim_[i]) * (1.0f - std::exp(-14.0f * dt));
                }

                const ImVec2 rmax(rpos.x + row_w, rpos.y + 64.0f);
                dl->AddRectFilled(
                    rpos, rmax,
                    ImGui::ColorConvertFloat4ToU32(ImVec4(0.086f + 0.080f * anim_t,
                                                          0.098f + 0.125f * anim_t,
                                                          0.125f + 0.165f * anim_t, 0.96f)),
                    4.0f);
                dl->AddRect(
                    rpos, rmax,
                    ImGui::ColorConvertFloat4ToU32(ImVec4(0.749f, 0.918f, 1.000f,
                                                          card_focused ? 0.95f : (0.25f + 0.70f * anim_t))),
                    4.0f, 0, card_focused ? 2.0f : 1.0f);

                const ImVec2 icon_min(rpos.x + 10.0f, rpos.y + 10.0f);
                const ImVec2 icon_max(icon_min.x + 78.0f, icon_min.y + 44.0f);
                if (g.icon_tex != 0) {
                    dl->AddImageRounded(static_cast<ImTextureID>(g.icon_tex), icon_min, icon_max,
                                        ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32_WHITE, 6.0f);
                    dl->AddRect(icon_min, icon_max,
                                IM_COL32(191, 234, 255, static_cast<int>(85.0f + 140.0f * anim_t)),
                                6.0f, 0, 1.2f);
                } else {
                    dl->AddRectFilled(icon_min, icon_max, IM_COL32(28, 36, 48, 220), 6.0f);
                    dl->AddText(mf, 14.0f, ImVec2(icon_min.x + 24.0f, icon_min.y + 14.0f),
                                IM_COL32(191, 234, 255, 220), "PSP");
                }

                const ImVec4 txt_clip(rpos.x + 94.0f, rpos.y + 4.0f, rmax.x - 8.0f, rmax.y - 4.0f);
                dl->AddText(tf, 16.5f, ImVec2(rpos.x + 96.0f, rpos.y + 12.0f),
                            is_sel ? IM_COL32(246, 252, 255, 255) : IM_COL32(237, 245, 252, 255),
                            g.title.c_str(), nullptr, 0.0f, &txt_clip);
                const std::string sub = (g.disc_id.empty() ? g.extension : g.disc_id) + "  |  " +
                                        format_file_size(g.file_size_bytes);
                dl->AddText(mf, 13.5f, ImVec2(rpos.x + 96.0f, rpos.y + 35.0f),
                            IM_COL32(143, 163, 184, 255), sub.c_str(), nullptr, 0.0f, &txt_clip);

                if (card_hov && ImGui::IsMouseClicked(0)) {
                    selected_game_ = i;
                }
                const bool nav_boot = card_pressed && !ImGui::IsMouseReleased(ImGuiMouseButton_Left);
                if ((card_hov && ImGui::IsMouseDoubleClicked(0)) || nav_boot) {
                    selected_game_ = i;
                    cfg.iso_path = g.path.string();
                    save_host_config(cfg, app_root);
                    actions.request_load_iso = g.path.string();
                    trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Confirm);
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        push_small(14.0f);
        ImGui::TextDisabled("Carpetas escaneadas:");
        ImGui::BeginChild("ScanDirs", ImVec2(0.0f, 0.0f), false);
        int remove_idx = -1;
        for (int i = 0; i < static_cast<int>(cfg.library_dirs.size()); ++i) {
            ImGui::PushID(i);
            if (ImGui::SmallButton("x")) {
                remove_idx = i;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", cfg.library_dirs[i].c_str());
            ImGui::PopID();
        }
        if (remove_idx >= 0) {
            cfg.library_dirs.erase(cfg.library_dirs.begin() + remove_idx);
            save_host_config(cfg, app_root);
            actions.request_rescan_library = true;
        }
        ImGui::EndChild();
        pop_font();
        ImGui::EndChild(); // LibrarySidebar

        ImGui::SameLine();

        // Right panel: Detailed game view & tabs
        render_game_detail_panel(host, renderer, input_audio, cfg, app_root,
                                 current_fps, actions, false);
        }
        ImGui::PopStyleColor();
    }
    ImGui::End();

    if (browser_mode_ != BrowserMode::None) {
        render_file_browser_modal(input_audio, cfg, app_root, actions);
    }
    if (options_modal_open_) {
        render_options_modal(input_audio, cfg, actions);
    }
}

void OverlayUI::render_options_modal(InputAudioSystem& input_audio, HostConfig& cfg,
                                     OverlayActions& actions) {
    const char* modal_title = "Opciones de Apariencia y Rendimiento##OptionsModal";
    if (options_open_popup_) {
        ImGui::OpenPopup(modal_title);
        options_open_popup_ = false;
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(610.0f, 375.0f), ImGuiCond_Appearing);

    bool modal_open = options_modal_open_;
    if (ImGui::BeginPopupModal(modal_title, &modal_open, ImGuiWindowFlags_NoCollapse)) {
        render_common_settings(input_audio, cfg, actions, false);

        ImGui::Spacing();
        if (button_with_sfx("Guardar ajustes", 150.0f, 32.0f, UiSfx::Confirm, input_audio, cfg)) {
            actions.request_save_config = true;
        }
        ImGui::SameLine();
        if (button_with_sfx("Cerrar", 110.0f, 32.0f, UiSfx::Back, input_audio, cfg) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
            (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))) {
            if (!explicit_sfx_played_) {
                trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Back);
            }
            options_modal_open_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open) {
        options_modal_open_ = false;
    }
}

void OverlayUI::render_game_detail_panel(LibretroHost& host,
                                         const GLRenderer& renderer,
                                         InputAudioSystem& input_audio,
                                         HostConfig& cfg,
                                         const fs::path& app_root,
                                         double current_fps,
                                         OverlayActions& actions,
                                         bool compact_header) {
        ImGui::BeginChild("DetailPanel", ImVec2(0.0f, 0.0f), true);
        if (library_.empty() || selected_game_ < 0 ||
            selected_game_ >= static_cast<int>(library_.size())) {
            ImGui::Spacing();
            ImGui::TextColored(rgba(HostPalette::kAccentCyan),
                               "No se encontraron juegos PSP en las carpetas actuales");
            ImGui::TextWrapped(
                "Usa el explorador visual para elegir una imagen .iso / .cso / .pbp o anade la "
                "carpeta donde guardas tus juegos.");
            ImGui::Spacing();
            if (ImGui::Button("Explorar Archivo de Juego...", ImVec2(230.0f, 36.0f))) {
                request_file_dialog(BrowserMode::PickIso,
                                    resolve_browser_start(cfg, app_root, true), cfg);
            }
            ImGui::SameLine();
            if (ImGui::Button("Anadir Carpeta a Biblioteca", ImVec2(230.0f, 36.0f))) {
                request_file_dialog(BrowserMode::PickFolder,
                                    resolve_browser_start(cfg, app_root, false), cfg);
            }
        } else {
            const auto& game = library_[selected_game_];

            if (!compact_header) {
                // Hero Banner with PIC1.PNG artwork + gradient + ICON0.PNG
                ImGui::BeginChild("HeroBanner", ImVec2(0.0f, 144.0f), true,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImVec2 b_pos = ImGui::GetWindowPos();
                ImVec2 b_size = ImGui::GetWindowSize();
                ImDrawList* dl = ImGui::GetWindowDrawList();

                if (game.pic1_tex != 0 && game.pic1_w > 0 && game.pic1_h > 0) {
                    ImVec2 uv0, uv1;
                    compute_cover_uv(b_size.x, b_size.y, game.pic1_w, game.pic1_h, uv0, uv1);
                    apply_uv_zoom(uv0, uv1, 1.0f + 0.04f * (1.0f - hero_fade_));
                    int fade_a = static_cast<int>(255.0f * std::clamp(hero_fade_, 0.0f, 1.0f));
                    dl->AddImageRounded(static_cast<ImTextureID>(game.pic1_tex), b_pos,
                                        ImVec2(b_pos.x + b_size.x, b_pos.y + b_size.y), uv0, uv1,
                                        IM_COL32(255, 255, 255, fade_a), 10.0f);
                    dl->AddRectFilledMultiColor(
                        b_pos, ImVec2(b_pos.x + b_size.x, b_pos.y + b_size.y),
                        IM_COL32(17, 19, 24, 85), IM_COL32(17, 19, 24, 85),
                        IM_COL32(17, 19, 24, 240), IM_COL32(17, 19, 24, 245));
                } else {
                    dl->AddRectFilledMultiColor(
                        b_pos, ImVec2(b_pos.x + b_size.x, b_pos.y + b_size.y),
                        IM_COL32(28, 36, 48, 220), IM_COL32(20, 24, 32, 220),
                        IM_COL32(17, 19, 24, 245), IM_COL32(17, 19, 24, 245));
                }

                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(hero_fade_, 0.1f, 1.0f));
                ImGui::SetCursorPos(ImVec2(16.0f + hero_slide_, 46.0f));
                if (game.icon_tex != 0) {
                    draw_rounded_image(game.icon_tex, 144.0f, 80.0f, 8.0f,
                                       IM_COL32(191, 234, 255, 175));
                    ImGui::SameLine(0.0f, 16.0f);
                }
                ImGui::BeginGroup();
                push_title(26.0f);
                ImGui::TextColored(ImVec4(0.95f, 0.98f, 1.00f, 1.0f), "%s", game.title.c_str());
                pop_font();
                ImGui::Spacing();
                push_mono(14.0f);
                ImGui::TextColored(rgba(HostPalette::kAccentCyan),
                                   "ID: %s   |   Version: %s   |   FW PSP: %s   |   Tamano: %s",
                                   game.disc_id.empty() ? "N/D" : game.disc_id.c_str(),
                                   game.disc_version.empty() ? "N/D" : game.disc_version.c_str(),
                                   game.psp_system_ver.empty() ? "N/D" : game.psp_system_ver.c_str(),
                                   format_file_size(game.file_size_bytes).c_str());
                ImGui::TextDisabled("Archivo: %s", game.filename.c_str());
                pop_font();
                ImGui::EndGroup();
                ImGui::PopStyleVar();
                ImGui::EndChild(); // HeroBanner
                ImGui::Spacing();
            } else {
                // Sleek translucent glass header floating over full-screen Cover Wallpaper
                ImGui::BeginChild("GalleryInfoHeader", ImVec2(0.0f, 88.0f), true,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(hero_fade_, 0.1f, 1.0f));
                if (game.icon_tex != 0) {
                    draw_rounded_image(game.icon_tex, 118.0f, 66.0f, 7.0f,
                                       IM_COL32(191, 234, 255, 195));
                    ImGui::SameLine(0.0f, 14.0f);
                }
                ImGui::BeginGroup();
                push_title(24.0f);
                ImGui::TextColored(ImVec4(0.95f, 0.98f, 1.00f, 1.0f), "%s", game.title.c_str());
                pop_font();
                ImGui::Spacing();
                push_mono(14.0f);
                ImGui::TextColored(rgba(HostPalette::kAccentCyan),
                                   "ID: %s   |   Version: %s   |   FW PSP: %s   |   Tamano: %s",
                                   game.disc_id.empty() ? "N/D" : game.disc_id.c_str(),
                                   game.disc_version.empty() ? "N/D" : game.disc_version.c_str(),
                                   game.psp_system_ver.empty() ? "N/D" : game.psp_system_ver.c_str(),
                                   format_file_size(game.file_size_bytes).c_str());
                ImGui::TextDisabled("Archivo: %s", game.filename.c_str());
                pop_font();
                ImGui::EndGroup();
                ImGui::PopStyleVar();
                ImGui::EndChild();
                ImGui::Spacing();
            }

            // Check existing savestates for this ISO
            fs::path save_dir = resolve_save_dir(cfg, app_root);
            std::string stem = game.path.stem().string();
            int latest_slot = 0;
            int total_states = 0;
            for (int s = 1; s <= 5; ++s) {
                std::error_code ec;
                if (fs::exists(save_dir / (stem + ".state" + std::to_string(s)), ec)) {
                    ++total_states;
                    if (latest_slot == 0) latest_slot = s;
                }
            }

            // Launch Bar
            const float launch_h = 40.0f;
            push_bold(18.5f);
            ImGui::PushStyleColor(ImGuiCol_Button, rgba(HostPalette::kIceBlue));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.84f, 0.95f, 1.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, rgba(HostPalette::kBgDark));
            if (button_with_sfx("  JUGAR AHORA  ", 210.0f, launch_h, UiSfx::Confirm,
                                input_audio, cfg)) {
                cfg.iso_path = game.path.string();
                save_host_config(cfg, app_root);
                actions.request_load_iso = game.path.string();
            }
            if (compact_header && gallery_focus_detail_ && !splash_active_) {
                ImGuiWindow* d_win = ImGui::GetCurrentWindow();
                if (d_win && GImGui && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
                    ImGui::FocusWindow(d_win);
                    ImGui::SetFocusID(ImGui::GetItemID(), d_win);
                    GImGui->NavCursorVisible = true;
                    GImGui->NavHighlightItemUnderNav = true;
                }
                gallery_focus_detail_ = false;
            }
            ImGui::PopStyleColor(3);
            draw_button_pulse_halo(ImGui::GetWindowDrawList(),
                                   ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), anim_time_);
            pop_font();
            if (latest_slot > 0) {
                ImGui::SameLine();
                std::string cont_lbl = "Continuar (Slot " + std::to_string(latest_slot) + ")";
                if (button_with_sfx(cont_lbl.c_str(), 190.0f, launch_h, UiSfx::Confirm,
                                    input_audio, cfg)) {
                    cfg.iso_path = game.path.string();
                    save_host_config(cfg, app_root);
                    actions.request_load_iso = game.path.string();
                    actions.request_load_state_after_boot = latest_slot;
                }
            }
            ImGui::SameLine();
            if (checkbox_with_sfx("Arrancar este juego automaticamente al abrir", &cfg.auto_boot,
                                  input_audio, cfg)) {
                cfg.iso_path = game.path.string();
                save_host_config(cfg, app_root);
                show_toast(cfg.auto_boot ? "Inicio automatico activado" : "Inicio automatico desactivado");
            }

            ImGui::Spacing();

            // Detailed Tabs
            if (ImGui::BeginTabBar("DetailTabs")) {
                auto tab_flags = [&](int idx) -> ImGuiTabItemFlags {
                    return (launcher_tab_req_ == idx) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
                };
                if (ImGui::BeginTabItem("Resumen y Guardados", nullptr, tab_flags(0))) {
                    launcher_tab_idx_ = 0;
                    ImGui::Spacing();
                    push_bold();
                    ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Ficha Tecnica del Disco");
                    pop_font();
                    if (ImGui::BeginTable("meta_tbl", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
                        ImGui::TableSetupColumn("Prop1", ImGuiTableColumnFlags_WidthFixed, 130.0f);
                        ImGui::TableSetupColumn("Val1", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Prop2", ImGuiTableColumnFlags_WidthFixed, 130.0f);
                        ImGui::TableSetupColumn("Val2", ImGuiTableColumnFlags_WidthStretch);
                        auto pair_row = [this](const char* k1, const std::string& v1, bool m1,
                                               const char* k2, const std::string& v2, bool m2) {
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            push_small();
                            ImGui::TextDisabled("%s", k1);
                            pop_font();
                            ImGui::TableNextColumn();
                            if (m1) push_mono(14.0f); else push_small();
                            ImGui::TextUnformatted(v1.c_str());
                            pop_font();
                            ImGui::TableNextColumn();
                            push_small();
                            ImGui::TextDisabled("%s", k2);
                            pop_font();
                            ImGui::TableNextColumn();
                            if (m2) push_mono(14.0f); else push_small();
                            ImGui::TextUnformatted(v2.c_str());
                            pop_font();
                        };
                        pair_row("Codigo de Disco", game.disc_id.empty() ? "N/D" : game.disc_id, true,
                                 "Categoria", (game.category.empty() ? "PSP" : game.category) + " (" + game.extension + ")", true);
                        pair_row("Tamano", format_file_size(game.file_size_bytes), true,
                                 "Savestates", std::to_string(total_states) + " / 5 ranuras usadas", false);
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        push_small();
                        ImGui::TextDisabled("Ubicacion");
                        pop_font();
                        ImGui::TableNextColumn();
                        push_mono(13.5f);
                        ImGui::TextWrapped("%s", game.path.parent_path().string().c_str());
                        pop_font();
                        ImGui::TableNextColumn();
                        push_small();
                        ImGui::TextDisabled("Version / FW");
                        pop_font();
                        ImGui::TableNextColumn();
                        push_mono(13.5f);
                        ImGui::Text("%s / %s",
                                    game.disc_version.empty() ? "-" : game.disc_version.c_str(),
                                    game.psp_system_ver.empty() ? "-" : game.psp_system_ver.c_str());
                        pop_font();
                        ImGui::EndTable();
                    }

                    ImGui::Spacing();
                    push_bold();
                    ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Ranuras de Estado (Savestates)");
                    pop_font();

                    const float avail_w = ImGui::GetContentRegionAvail().x;
                    const float card_spacing = 8.0f;
                    const float card_w = std::max(145.0f, (avail_w - card_spacing * 4.0f) / 5.0f);
                    const float thumb_w = card_w - 16.0f;
                    const float thumb_h = compact_header
                                              ? 82.0f
                                              : std::min(66.0f, std::max(50.0f, thumb_w * 9.0f / 16.0f));

                    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 7.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 4.0f));
                    for (int s = 1; s <= 5; ++s) {
                        fs::path sp = save_dir / (stem + ".state" + std::to_string(s));
                        fs::path tp = fs::path(sp.string() + ".png");
                        std::error_code ec;
                        bool exists = fs::exists(sp, ec);
                        const SlotThumbnail* thumb = exists ? get_slot_thumbnail(tp) : nullptr;

                        ImGui::PushID(s);
                        if (exists) {
                            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.749f, 0.918f, 1.000f, 0.72f));
                        }
                        ImGui::BeginChild("SlotCard", ImVec2(card_w, thumb_h + 94.0f), true,
                                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

                        if (thumb && thumb->tex != 0) {
                            const float aspect = (thumb->w > 0 && thumb->h > 0)
                                                     ? static_cast<float>(thumb->w) / static_cast<float>(thumb->h)
                                                     : (16.0f / 9.0f);
                            float draw_w = thumb_w;
                            float draw_h = draw_w / aspect;
                            if (draw_h > thumb_h) {
                                draw_h = thumb_h;
                                draw_w = draw_h * aspect;
                            }
                            ImGui::Dummy(ImVec2(thumb_w, thumb_h));
                            const ImVec2 bmin = ImGui::GetItemRectMin();
                            const ImVec2 bmax = ImGui::GetItemRectMax();
                            ImDrawList* slot_dl = ImGui::GetWindowDrawList();
                            slot_dl->AddRectFilled(bmin, bmax, IM_COL32(14, 17, 23, 215), 6.0f);
                            slot_dl->AddRect(bmin, bmax, IM_COL32(191, 234, 255, 65), 6.0f);
                            const ImVec2 imin(bmin.x + (thumb_w - draw_w) * 0.5f,
                                              bmin.y + (thumb_h - draw_h) * 0.5f);
                            const ImVec2 imax(imin.x + draw_w, imin.y + draw_h);
                            slot_dl->AddImageRounded(static_cast<ImTextureID>(thumb->tex), imin, imax,
                                                     ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                                                     IM_COL32_WHITE, 5.0f);
                            slot_dl->AddRect(imin, imax, IM_COL32(191, 234, 255, 145), 5.0f);
                        } else {
                            ImGui::BeginDisabled();
                            ImGui::Button(exists ? "Sin captura##thumb" : "Vacio##thumb",
                                          ImVec2(thumb_w, thumb_h));
                            ImGui::EndDisabled();
                        }

                        push_bold(15.0f);
                        if (exists) {
                            ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Slot %d", s);
                        } else {
                            ImGui::TextDisabled("Slot %d", s);
                        }
                        pop_font();

                        push_mono(12.5f);
                        if (exists) {
                            uint64_t sbytes = fs::file_size(sp, ec);
                            ImGui::TextDisabled("%s | %s", format_mtime(sp).substr(5).c_str(),
                                                format_file_size(sbytes).c_str());
                        } else {
                            ImGui::TextDisabled("Disponible (F5)");
                        }
                        pop_font();

                        if (exists) {
                            if (button_with_sfx("Jugar##play", thumb_w - 32.0f, 24.0f, UiSfx::Confirm,
                                                input_audio, cfg)) {
                                cfg.iso_path = game.path.string();
                                actions.request_load_iso = game.path.string();
                                actions.request_load_state_after_boot = s;
                            }
                            ImGui::SameLine(0.0f, 4.0f);
                            if (ImGui::Button("x##del", ImVec2(28.0f, 24.0f))) {
                                fs::remove(sp, ec);
                                fs::remove(tp, ec);
                                invalidate_slot_thumbnails();
                                show_toast("Slot " + std::to_string(s) + " eliminado");
                            }
                        }

                        ImGui::EndChild();
                        if (exists) {
                            ImGui::PopStyleColor();
                        }
                        ImGui::PopID();
                        if (s < 5) ImGui::SameLine(0.0f, card_spacing);
                    }
                    ImGui::PopStyleVar(3);
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Video y Audio", nullptr, tab_flags(1))) {
                    launcher_tab_idx_ = 1;
                    render_video_core_tab(host, input_audio, cfg, actions, true);
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Controles", nullptr, tab_flags(2))) {
                    launcher_tab_idx_ = 2;
                    render_controls_tab(input_audio);
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Guia Guilty Gear", nullptr, tab_flags(3))) {
                    launcher_tab_idx_ = 3;
                    render_movelist_tab();
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Consola / Info", nullptr, tab_flags(4))) {
                    launcher_tab_idx_ = 4;
                    render_console_tab(host, renderer, input_audio, current_fps);
                    ImGui::EndTabItem();
                }

                ImGui::EndTabBar();
                launcher_tab_req_ = -1;
            }
        }
        ImGui::EndChild(); // DetailPanel
}
