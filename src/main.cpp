#include "config.hpp"
#include "gl_renderer.hpp"
#include "input_audio.hpp"
#include "libretro_host.hpp"
#include "overlay_ui.hpp"

#include <SDL2/SDL.h>
#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <mmsystem.h>
#  include <SDL2/SDL_syswm.h>
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
struct Win32FullscreenState {
    bool active = false;
    bool has_saved_placement = false;
    WINDOWPLACEMENT saved_placement{};
    LONG_PTR saved_style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    LONG_PTR saved_ex_style = WS_EX_APPWINDOW;
};

void disable_win32_dwm_transitions(HWND hwnd) {
    static HMODULE dwm_mod = LoadLibraryW(L"dwmapi.dll");
    using PFN_DwmSetWindowAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static PFN_DwmSetWindowAttribute fn_set_attr =
        dwm_mod ? reinterpret_cast<PFN_DwmSetWindowAttribute>(
                      reinterpret_cast<void*>(GetProcAddress(dwm_mod, "DwmSetWindowAttribute")))
                : nullptr;
    if (fn_set_attr) {
        BOOL disable = TRUE;
        // DWMWA_TRANSITIONS_FORCEDISABLED = 3
        fn_set_attr(hwnd, 3, &disable, sizeof(disable));
    }
}

bool apply_win32_borderless_fullscreen(SDL_Window* window, bool enable, HostConfig& cfg,
                                       Win32FullscreenState& state) {
    SDL_SysWMinfo wm{};
    SDL_VERSION(&wm.version);
    if (!window || !SDL_GetWindowWMInfo(window, &wm) || wm.subsystem != SDL_SYSWM_WINDOWS) {
        return state.active;
    }
    HWND hwnd = wm.info.win.window;
    if (!hwnd) return state.active;

    disable_win32_dwm_transitions(hwnd);

    if (enable) {
        if (!state.active) {
            int cur_w = 0, cur_h = 0;
            SDL_GetWindowSize(window, &cur_w, &cur_h);
            if (cur_w >= 480 && cur_h >= 272) {
                cfg.window_width = cur_w;
                cfg.window_height = cur_h;
            }
            state.saved_placement.length = sizeof(WINDOWPLACEMENT);
            state.has_saved_placement = (GetWindowPlacement(hwnd, &state.saved_placement) != FALSE);
            LONG_PTR cur_style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            state.saved_ex_style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            state.saved_style = (cur_style & (WS_CAPTION | WS_THICKFRAME))
                                    ? (cur_style & ~(WS_MAXIMIZE | WS_MINIMIZE))
                                    : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        }

        HMONITOR hmon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(hmon, &mi)) {
            return state.active;
        }
        const int mon_x = static_cast<int>(mi.rcMonitor.left);
        const int mon_y = static_cast<int>(mi.rcMonitor.top);
        const int mon_w = std::max(640, static_cast<int>(mi.rcMonitor.right - mi.rcMonitor.left));
        const int mon_h = std::max(480, static_cast<int>(mi.rcMonitor.bottom - mi.rcMonitor.top));

        // Bypass NVIDIA (WS_POPUP/TOPMOST) and Intel/AMD (exact monitor rect) WGL exclusive
        // fullscreen heuristics using an overlapped borderless window 1px wider than the display.
        LONG_PTR fs_style = WS_OVERLAPPED | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VISIBLE;
        LONG_PTR fs_ex = (state.saved_ex_style & ~(WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE |
                                                   WS_EX_DLGMODALFRAME | WS_EX_TOPMOST)) |
                         WS_EX_APPWINDOW;
        SetWindowLongPtrW(hwnd, GWL_STYLE, fs_style);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, fs_ex);
        SetWindowPos(hwnd, HWND_TOP, mon_x, mon_y, mon_w + 1, mon_h,
                     SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
        SetForegroundWindow(hwnd);
        state.active = true;
    } else {
        SetWindowLongPtrW(hwnd, GWL_STYLE, state.saved_style);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, state.saved_ex_style);
        if (state.has_saved_placement) {
            SetWindowPlacement(hwnd, &state.saved_placement);
            SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        } else {
            SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            SDL_SetWindowSize(window, std::max(480, cfg.window_width), std::max(272, cfg.window_height));
            SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
        state.active = false;
    }
    return state.active;
}
#endif

int sync_swap_interval(SDL_Window* window) {
#ifdef _WIN32
    // Sync to vblank on Windows so DWM/WGL does not flicker or tear in borderless fullscreen.
    SDL_DisplayMode desktop_mode{};
    const int win_display = window ? SDL_GetWindowDisplayIndex(window) : -1;
    const int refresh = (win_display >= 0 && SDL_GetDesktopDisplayMode(win_display, &desktop_mode) == 0)
                            ? desktop_mode.refresh_rate
                            : 0;
    if (refresh > 0 && refresh < 55) {
        SDL_GL_SetSwapInterval(0);
        return 0;
    }
    if (SDL_GL_SetSwapInterval(1) == 0) {
        return refresh > 0 ? refresh : 60;
    }
    SDL_GL_SetSwapInterval(0);
    return 0;
#else
    (void)window;
    SDL_GL_SetSwapInterval(0); // Pacing handled cleanly with steady_clock for 120/144Hz monitors.
    return 0;
#endif
}

void toggle_fullscreen(SDL_Window* window, HostConfig& cfg, int& vsync_refresh
#ifdef _WIN32
                       , Win32FullscreenState& win32_fs
#endif
) {
    if (!window) return;
    static auto last_toggle = std::chrono::steady_clock::time_point::min();
    const auto now = std::chrono::steady_clock::now();
    if (last_toggle != std::chrono::steady_clock::time_point::min() &&
        (now - last_toggle) < std::chrono::milliseconds(250)) {
        return;
    }
    last_toggle = now;

#ifdef _WIN32
    cfg.fullscreen = apply_win32_borderless_fullscreen(window, !win32_fs.active, cfg, win32_fs);
    vsync_refresh = sync_swap_interval(window);
#else
    const Uint32 fs_mask = SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP;
    const bool is_currently_fs = (SDL_GetWindowFlags(window) & fs_mask) != 0;
    const bool target_fs = !is_currently_fs;

    if (target_fs) {
        int cur_w = 0, cur_h = 0;
        SDL_GetWindowSize(window, &cur_w, &cur_h);
        if (cur_w >= 480 && cur_h >= 272) {
            cfg.window_width = cur_w;
            cfg.window_height = cur_h;
        }
        if (SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
            std::fprintf(stderr, "[SDL] SDL_SetWindowFullscreen(enable) failed: %s\n", SDL_GetError());
        }
    } else {
        if (SDL_SetWindowFullscreen(window, 0) != 0) {
            std::fprintf(stderr, "[SDL] SDL_SetWindowFullscreen(disable) failed: %s\n", SDL_GetError());
        }
    }

    cfg.fullscreen = (SDL_GetWindowFlags(window) & fs_mask) != 0;
    vsync_refresh = sync_swap_interval(window);
#endif
}

// Keep X11 _NET_WM_ICON comfortably within Xlib/XWayland property size limits (<= 128x128).
void set_window_icon_safe(SDL_Window* window, const fs::path& icon_path) {
    std::vector<uint8_t> icon_rgba;
    int iw = 0, ih = 0;
    if (!load_png_file_to_rgba(icon_path, icon_rgba, iw, ih) || iw <= 0 || ih <= 0) {
        return;
    }

    int target_w = iw;
    int target_h = ih;
    const std::vector<uint8_t>* pixels = &icon_rgba;
    std::vector<uint8_t> scaled;

    if (iw > 128 || ih > 128) {
        double scale = 128.0 / static_cast<double>(std::max(iw, ih));
        target_w = std::max(1, static_cast<int>(iw * scale + 0.5));
        target_h = std::max(1, static_cast<int>(ih * scale + 0.5));
        scaled.resize(static_cast<size_t>(target_w) * target_h * 4);
        for (int y = 0; y < target_h; ++y) {
            int sy0 = (y * ih) / target_h;
            int sy1 = std::min(ih, ((y + 1) * ih + target_h - 1) / target_h);
            for (int x = 0; x < target_w; ++x) {
                int sx0 = (x * iw) / target_w;
                int sx1 = std::min(iw, ((x + 1) * iw + target_w - 1) / target_w);
                uint32_t acc[4] = {0, 0, 0, 0};
                uint32_t count = 0;
                for (int sy = sy0; sy < sy1; ++sy) {
                    for (int sx = sx0; sx < sx1; ++sx) {
                        const uint8_t* p = &icon_rgba[(static_cast<size_t>(sy) * iw + sx) * 4];
                        for (int c = 0; c < 4; ++c) acc[c] += p[c];
                        ++count;
                    }
                }
                uint8_t* dst = &scaled[(static_cast<size_t>(y) * target_w + x) * 4];
                for (int c = 0; c < 4; ++c) {
                    dst[c] = static_cast<uint8_t>(count > 0 ? (acc[c] / count) : 0);
                }
            }
        }
        pixels = &scaled;
    }

    SDL_Surface* icon_surf = SDL_CreateRGBSurfaceWithFormatFrom(
        const_cast<uint8_t*>(pixels->data()), target_w, target_h, 32, target_w * 4,
        SDL_PIXELFORMAT_RGBA32);
    if (icon_surf) {
        SDL_SetWindowIcon(window, icon_surf);
        SDL_FreeSurface(icon_surf);
    }
}

} // namespace

int main(int argc, char** argv) {
    // Enable UTF-8 CTYPE for window titles while keeping C numeric formatting for shaders/configs.
    std::setlocale(LC_CTYPE, "");
    std::setlocale(LC_NUMERIC, "C");
#ifdef _WIN32
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#else
    setenv("SDL_VIDEO_X11_WMCLASS", "BlueEmulator", 1);
    setenv("SDL_VIDEO_WAYLAND_WMCLASS", "BlueEmulator", 1);
#endif
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    SDL_SetHint(SDL_HINT_APP_NAME, "BlueEmulator");

    fs::path app_root = resolve_app_root(argc > 0 ? argv[0] : nullptr);
    fs::path user_root = resolve_user_data_root(app_root);
    fs::path config_path = resolve_config_path(app_root);

    HostConfig cfg = load_config(config_path);
    cfg.runtime_config_path = config_path;
    cfg.runtime_user_dir = user_root;
    apply_cli_args(argc, argv, cfg);
    ensure_default_library_dirs(cfg, app_root);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "[SDL] Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

#ifdef _WIN32
    const bool win32_timer_ok = (timeBeginPeriod(1) == TIMERR_NOERROR);
#endif

    Uint32 win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
#ifndef _WIN32
    if (cfg.fullscreen) {
        win_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
#endif

    SDL_Window* window = SDL_CreateWindow(
        (cfg.window_title + " — Biblioteca").c_str(),
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        cfg.window_width,
        cfg.window_height,
        win_flags);
    if (!window) {
        std::fprintf(stderr, "[SDL] CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    if (!gl_ctx) {
        std::fprintf(stderr, "[SDL] CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_GL_MakeCurrent(window, gl_ctx);
    int vsync_refresh = sync_swap_interval(window);
#ifdef _WIN32
    Win32FullscreenState win32_fs;
    if (cfg.fullscreen) {
        cfg.fullscreen = apply_win32_borderless_fullscreen(window, true, cfg, win32_fs);
        vsync_refresh = sync_swap_interval(window);
    }
#endif

    GLRenderer renderer;
    if (!renderer.init()) {
        std::fprintf(stderr, "[GL] Renderer initialization failed\n");
        SDL_GL_DeleteContext(gl_ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    fs::path core_path = resolve_path(app_root, cfg.core_path);
    fs::path system_dir = resolve_path(app_root, cfg.system_dir);
    fs::path save_dir = resolve_path(user_root, cfg.save_dir);
    fs::path icon_path = app_root / "assets" / "icon.png";

    InputAudioSystem input_audio;
    input_audio.init_controllers();
    input_audio.init_ui_audio(app_root / "assets" / "sound", system_dir / "PPSSPP");
    set_window_icon_safe(window, icon_path);

    OverlayUI overlay;
    if (!overlay.init(window, gl_ctx, app_root / "assets" / "fonts",
                      system_dir / "PPSSPP", icon_path)) {
        std::fprintf(stderr, "[UI] ImGui initialization failed\n");
        renderer.shutdown();
        SDL_GL_DeleteContext(gl_ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    overlay.sync_controllers(input_audio.controller_handles());
    if (!cfg.no_splash) {
        overlay.init_splash(app_root / "assets");
    }

    LibretroHost host;
    host.set_verbose(cfg.verbose);
    host.set_audio_callback([&input_audio, &cfg](const int16_t* frames, size_t count) {
        input_audio.push_audio(frames, count, cfg.audio_volume);
    });

    if (!host.load_core(core_path, system_dir, save_dir, &renderer, cfg.internal_resolution)) {
        std::fprintf(stderr, "[Host] Failed to load core: %s\n", core_path.string().c_str());
        overlay.shutdown();
        renderer.shutdown();
        SDL_GL_DeleteContext(gl_ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    overlay.refresh_library(app_root, cfg);
    if (cfg.start_gallery || cfg.start_gallery_detail ||
        (input_audio.connected_controllers() > 0 && !cfg.start_guide)) {
        overlay.set_gallery_mode(true, cfg.start_gallery_detail);
    }
    if (cfg.start_guide) {
        overlay.open_guide_tab();
    }
    if (!cfg.iso_path.empty()) {
        overlay.select_game_by_path(resolve_path(app_root, cfg.iso_path));
    }

    auto try_boot_iso = [&](const std::string& iso_raw) {
        if (iso_raw.empty()) return false;
        fs::path resolved = resolve_path(app_root, iso_raw);
        if (host.load_game(resolved)) {
            int sample_rate = static_cast<int>(host.av_info().timing.sample_rate);
            input_audio.init_audio(sample_rate);
            std::string title = cfg.window_title + " — " + resolved.stem().string();
            SDL_SetWindowTitle(window, title.c_str());
            overlay.set_visible(false);
            overlay.show_toast("Pulsa F1, Tab o Guia / L3+R3 para abrir el menu y la guia", 3.5);
            return true;
        }
        overlay.show_toast("No se pudo abrir la ISO: " + resolved.filename().string(), 3.5);
        return false;
    };

    if ((cfg.auto_boot || cfg.cli_iso_override) && !cfg.iso_path.empty()) {
        try_boot_iso(cfg.iso_path);
    }

    auto save_slot_with_thumb = [&](int slot) {
        if (!host.save_state_slot(slot)) return false;
        renderer.save_game_frame_png(host.state_thumb_path_for_slot(slot),
                                     host.bottom_left_origin());
        overlay.invalidate_slot_thumbnails();
        return true;
    };

    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

    bool running = true;
    bool l3_r3_latched = false;
    auto last_fps_tick = std::chrono::steady_clock::now();
    int fps_frames = 0;
    int total_frames = 0;
    double current_fps = 60.0;
    auto next_frame_time = std::chrono::steady_clock::now();

    while (running && !host.should_quit()) {
        SDL_Event ev;
        bool handled_fs_hotkey = false;
        while (SDL_PollEvent(&ev)) {
            const bool is_fs_hotkey_down =
                (ev.type == SDL_KEYDOWN) &&
                (ev.key.keysym.sym == SDLK_F11 ||
                 ((ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER) &&
                  (ev.key.keysym.mod & KMOD_ALT)));
            if (is_fs_hotkey_down) {
                if (!ev.key.repeat && !handled_fs_hotkey) {
#ifdef _WIN32
                    toggle_fullscreen(window, cfg, vsync_refresh, win32_fs);
#else
                    toggle_fullscreen(window, cfg, vsync_refresh);
#endif
                    handled_fs_hotkey = true;
                }
                continue; // Keep Alt+Enter / F11 from also triggering focused ImGui buttons.
            }
            overlay.process_event(ev);
            const int prev_controllers = input_audio.connected_controllers();
            input_audio.handle_controller_event(ev);
            if (ev.type == SDL_CONTROLLERDEVICEADDED || ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                overlay.sync_controllers(input_audio.controller_handles());
                if (ev.type == SDL_CONTROLLERDEVICEADDED &&
                    input_audio.connected_controllers() > prev_controllers) {
                    overlay.set_gallery_mode(true);
                    overlay.show_toast("Mando conectado (" + input_audio.primary_controller_name() +
                                           "): Modo Galeria activado", 3.2);
                }
            }

            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_DROPFILE) {
                if (ev.drop.file) {
                    std::string dropped = ev.drop.file;
                    SDL_free(ev.drop.file);
                    cfg.iso_path = dropped;
                    try_boot_iso(dropped);
                    overlay.refresh_library(app_root, cfg);
                }
            } else if (ev.type == SDL_CONTROLLERBUTTONDOWN && host.is_game_loaded()) {
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) {
                    overlay.toggle();
                    if (overlay.is_visible()) input_audio.clear_audio();
                    input_audio.play_ui_sound(cfg.audio_volume * cfg.ui_sound_volume,
                                              overlay.is_visible() ? UiSfx::Button : UiSfx::Back);
                }
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode sym = ev.key.keysym.sym;
                if (sym == SDLK_F1 || sym == SDLK_TAB) {
                    if (host.is_game_loaded()) {
                        overlay.toggle();
                        if (overlay.is_visible()) input_audio.clear_audio();
                    }
                } else if (sym == SDLK_F5 && host.is_game_loaded()) {
                    if (save_slot_with_thumb(overlay.active_slot())) {
                        input_audio.play_ui_sound(cfg.audio_volume * cfg.ui_sound_volume, UiSfx::Confirm);
                        overlay.show_toast("Estado guardado (Slot " + std::to_string(overlay.active_slot()) + ")");
                    }
                } else if (sym == SDLK_F8 && host.is_game_loaded()) {
                    if (host.load_state_slot(overlay.active_slot())) {
                        input_audio.play_ui_sound(cfg.audio_volume * cfg.ui_sound_volume, UiSfx::Confirm);
                        overlay.show_toast("Estado cargado (Slot " + std::to_string(overlay.active_slot()) + ")");
                    }
                } else if (sym == SDLK_F12) {
                    int sw = 0, sh = 0;
                    SDL_GL_GetDrawableSize(window, &sw, &sh);
                    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count();
                    fs::path shot = user_root / "screenshots" / ("shot_" + std::to_string(ms) + ".ppm");
                    if (renderer.save_screen_ppm(shot, sw, sh)) {
                        overlay.show_toast("Captura guardada en " + shot.parent_path().string());
                    }
                } else if (sym == SDLK_ESCAPE && overlay.is_visible()) {
                    overlay.set_visible(false);
                    input_audio.play_ui_sound(cfg.audio_volume * cfg.ui_sound_volume, UiSfx::Back);
                }
            }
        }

        if (host.is_game_loaded()) {
            bool l3_r3_down = false;
            for (SDL_GameController* gc : input_audio.controller_handles()) {
                if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSTICK) &&
                    SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSTICK)) {
                    l3_r3_down = true;
                    break;
                }
            }
            if (l3_r3_down && !l3_r3_latched) {
                overlay.toggle();
                if (overlay.is_visible()) input_audio.clear_audio();
                input_audio.play_ui_sound(cfg.audio_volume * cfg.ui_sound_volume,
                                          overlay.is_visible() ? UiSfx::Button : UiSfx::Back);
            }
            l3_r3_latched = l3_r3_down;
        } else {
            l3_r3_latched = false;
        }

        if (host.is_game_loaded() && !overlay.is_visible()) {
            uint16_t mask = 0;
            int16_t lx = 0, ly = 0, rx = 0, ry = 0;
            input_audio.poll_input(false, mask, lx, ly, rx, ry);
            host.set_input_state(mask, lx, ly, rx, ry);
            host.run_frame();
        } else {
            host.set_input_state(0, 0, 0, 0, 0);
        }

        int draw_w = 0, draw_h = 0;
        SDL_GL_GetDrawableSize(window, &draw_w, &draw_h);
        if (host.is_game_loaded()) {
            float aspect = host.av_info().geometry.aspect_ratio;
            renderer.render_to_screen(draw_w, draw_h, aspect,
                                      host.bottom_left_origin(),
                                      cfg.stretch_to_window,
                                      cfg.crt_scanlines);
        } else {
            renderer.clear_screen_only(draw_w, draw_h);
        }

        if (cfg.test_save_slot > 0 && cfg.max_frames > 0 &&
            total_frames + 8 == cfg.max_frames && host.is_game_loaded()) {
            overlay.set_active_slot(cfg.test_save_slot);
            save_slot_with_thumb(cfg.test_save_slot);
        }

        if (cfg.open_overlay_on_end && cfg.max_frames > 0 && total_frames + 20 >= cfg.max_frames) {
            overlay.set_visible(true);
        }

        OverlayActions actions = overlay.render(host, renderer, input_audio, cfg, app_root, current_fps);
        if (actions.request_quit) running = false;
        if (actions.request_reset) host.reset_game();
        if (actions.request_toggle_fullscreen) {
#ifdef _WIN32
            toggle_fullscreen(window, cfg, vsync_refresh, win32_fs);
#else
            toggle_fullscreen(window, cfg, vsync_refresh);
#endif
        }
        if (actions.request_save_state) {
            if (save_slot_with_thumb(overlay.active_slot())) {
                overlay.show_toast("Estado guardado (Slot " + std::to_string(overlay.active_slot()) + ")");
            }
        }
        if (actions.request_load_state) {
            if (host.load_state_slot(overlay.active_slot())) {
                overlay.show_toast("Estado cargado (Slot " + std::to_string(overlay.active_slot()) + ")");
            }
        }
        if (actions.request_save_config) {
            if (!cfg.fullscreen) {
                SDL_GetWindowSize(window, &cfg.window_width, &cfg.window_height);
            }
            if (save_config(config_path, cfg)) {
                overlay.show_toast("Configuracion guardada");
            }
        }
        if (actions.request_unload_to_library) {
            host.unload_game();
            input_audio.clear_audio();
            input_audio.shutdown_audio();
            SDL_SetWindowTitle(window, (cfg.window_title + " — Biblioteca").c_str());
            overlay.refresh_library(app_root, cfg);
        }
        if (actions.request_rescan_library) {
            overlay.refresh_library(app_root, cfg);
            overlay.show_toast("Biblioteca actualizada");
        }
        if (!actions.request_load_iso.empty()) {
            cfg.iso_path = actions.request_load_iso;
            if (try_boot_iso(actions.request_load_iso)) {
                overlay.refresh_library(app_root, cfg);
                if (actions.request_load_state_after_boot > 0) {
                    overlay.set_active_slot(actions.request_load_state_after_boot);
                    if (host.load_state_slot(actions.request_load_state_after_boot)) {
                        overlay.show_toast("Cargado Slot " +
                                           std::to_string(actions.request_load_state_after_boot));
                    }
                }
            }
        }

        ++total_frames;
        if (!cfg.screenshot_path.empty() &&
            (cfg.max_frames == 0 || total_frames >= cfg.max_frames)) {
            std::error_code ec;
            fs::path base_dir = fs::current_path(ec);
            if (base_dir.empty()) base_dir = user_root;
            renderer.save_screen_ppm(resolve_path(base_dir, cfg.screenshot_path), draw_w, draw_h);
        }

        SDL_GL_SwapWindow(window);

        if (cfg.max_frames > 0 && total_frames >= cfg.max_frames) {
            std::printf("[SmokeTest] Rendered %d frames cleanly (frame=%ux%u, fbo=%ux%u, hw=%d, origin_bl=%d, options=%zu)\n",
                        total_frames, renderer.frame_width(), renderer.frame_height(),
                        renderer.fbo_width(), renderer.fbo_height(),
                        host.is_hw_render() ? 1 : 0,
                        host.bottom_left_origin() ? 1 : 0,
                        host.options().size());
            running = false;
        }

        ++fps_frames;
        auto now = std::chrono::steady_clock::now();
        double elapsed = std::chrono::duration<double>(now - last_fps_tick).count();
        if (elapsed >= 0.5) {
            current_fps = static_cast<double>(fps_frames) / elapsed;
            fps_frames = 0;
            last_fps_tick = now;
        }

        double target_fps = host.is_game_loaded() ? host.av_info().timing.fps : 60.0;
        if (target_fps < 30.0 || target_fps > 120.0) target_fps = 60.0;
        auto frame_dur = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(1.0 / target_fps));
        const bool vsync_paces_60 =
#ifdef _WIN32
            (vsync_refresh >= 58 && vsync_refresh <= 62 && std::abs(target_fps - 60.0) <= 2.5);
#else
            false;
        (void)vsync_refresh;
#endif
        if (vsync_paces_60) {
            next_frame_time = std::chrono::steady_clock::now();
        } else {
            next_frame_time += frame_dur;
            auto after_swap = std::chrono::steady_clock::now();
            auto max_lag = std::max(frame_dur * 2,
                                    std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                        std::chrono::milliseconds(40)));
            if (next_frame_time > after_swap) {
                std::this_thread::sleep_until(next_frame_time);
            } else if (after_swap - next_frame_time > max_lag) {
                next_frame_time = after_swap;
            }
        }
    }

#ifdef _WIN32
    if (win32_timer_ok) timeEndPeriod(1);
#endif
    host.shutdown();
    overlay.shutdown();
    renderer.shutdown();
    input_audio.shutdown_audio();
    input_audio.shutdown_controllers();
    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
