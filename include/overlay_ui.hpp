#pragma once

#include "config.hpp"
#include "psp_iso_reader.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct ImFont;
struct ImVec4;

namespace HostPalette {
// Primary palette: Negro azulado (#111318) & Azul hielo (#BFEAFF)
inline constexpr float kBgDark[4] = {0.067f, 0.075f, 0.094f, 1.00f};
inline constexpr float kIceBlue[4] = {0.749f, 0.918f, 1.000f, 1.00f};
inline constexpr float kBrandBlue[4] = {0.749f, 0.918f, 1.000f, 1.00f};
inline constexpr float kAccentCyan[4] = {0.749f, 0.918f, 1.000f, 1.00f};
inline constexpr float kHighlightText[4] = {0.900f, 0.965f, 1.000f, 1.00f};
inline constexpr float kActionAlt[4] = {0.749f, 0.918f, 1.000f, 0.95f};
} // namespace HostPalette

class GLRenderer;
class InputAudioSystem;
class LibretroHost;
enum class UiSfx;

/** @brief Acciones diferidas emitidas por la interfaz ImGui hacia el bucle principal (`main.cpp`). */
struct OverlayActions {
    bool request_quit = false;
    bool request_reset = false;
    bool request_toggle_fullscreen = false;
    bool request_save_state = false;
    bool request_load_state = false;
    bool request_save_config = false;
    bool request_unload_to_library = false;
    bool request_rescan_library = false;
    int request_load_state_after_boot = 0;
    std::string request_load_iso;
};

/**
 * @brief Interfaz gráfica Dear ImGui de BlueEmulator: splash, lanzador Lista/Galería, guía y overlay.
 *
 * Coordina el modo Lista y el modo Galería (cuadrícula `180x260 px` con navegación completa por
 * mando/teclado y vista de detalles con carátula de fondo), la pantalla de carga animada, el
 * selector de archivos integrado/nativo y el menú superpuesto en partida.
 */
class OverlayUI {
public:
    OverlayUI() = default;
    ~OverlayUI();

    OverlayUI(const OverlayUI&) = delete;
    OverlayUI& operator=(const OverlayUI&) = delete;

    /** @brief Inicializa Dear ImGui, el tema `#111318`/`#BFEAFF` y las fuentes (Pixelify Sans, Roboto, Inconsolata). */
    bool init(SDL_Window* window, SDL_GLContext gl_ctx,
              const std::filesystem::path& app_font_dir = {},
              const std::filesystem::path& fallback_font_dir = {},
              const std::filesystem::path& icon_path = {});
    /** @brief Libera texturas de biblioteca, ranuras, splash y el contexto Dear ImGui/OpenGL3. */
    void shutdown();

    /** @brief Activa o desactiva el modo Galería y, opcionalmente, abre la ficha del juego seleccionado. */
    void set_gallery_mode(bool g, bool open_detail = false) {
        gallery_mode_ = g;
        if (g) {
            gallery_detail_open_ = open_detail;
            gallery_focus_covers_ = !open_detail;
            gallery_focus_detail_ = open_detail;
        } else {
            gallery_detail_open_ = false;
            gallery_focus_covers_ = false;
            gallery_focus_detail_ = false;
        }
    }
    /** @brief Cambia al lanzador en modo Lista abriendo directamente la guía visual de Guilty Gear. */
    void open_guide_tab() {
        gallery_mode_ = false;
        launcher_tab_req_ = 3;
    }
    /** @brief Carga el fondo de la app (`app_bg.png`) y las capas del splash animado de 3 segundos. */
    void init_splash(const std::filesystem::path& asset_dir);
    /** @brief Sincroniza los mandos SDL2 activos con el backend de navegación de Dear ImGui. */
    void sync_controllers(const std::vector<SDL_GameController*>& controllers);

    /** @brief Reenvía un evento `SDL_Event` a `ImGui_ImplSDL2_ProcessEvent`. */
    void process_event(const SDL_Event& ev);
    /** @brief Muestra una notificación flotante temporal durante `seconds` segundos. */
    void show_toast(const std::string& msg, double seconds = 2.6);

    /** @brief Reescanea carpetas configuradas, carga carátulas OpenGL y restaura la selección. */
    void refresh_library(const std::filesystem::path& app_root, const HostConfig& cfg);
    /** @brief Selecciona en biblioteca el juego cuya ruta coincida con `iso_path`. */
    void select_game_by_path(const std::filesystem::path& iso_path);
    /** @brief Fuerza recarga de miniaturas PNG de las ranuras al guardar o eliminar un estado. */
    void invalidate_slot_thumbnails();

    void toggle() { visible_ = !visible_; }
    void set_visible(bool v) { visible_ = v; }
    bool is_visible() const { return visible_; }
    int active_slot() const { return state_slot_; }
    void set_active_slot(int slot) { state_slot_ = slot; }

    /** @brief Dibuja un fotograma de UI (lanzador u overlay en partida) y devuelve acciones solicitadas. */
    OverlayActions render(LibretroHost& host,
                          const GLRenderer& renderer,
                          InputAudioSystem& input_audio,
                          HostConfig& cfg,
                          const std::filesystem::path& app_root,
                          double current_fps);

private:
    enum class BrowserMode {
        None,
        PickIso,
        PickFolder,
    };

    struct BrowserEntry {
        std::filesystem::path path;
        std::string name;
        bool is_dir = false;
        uint64_t size_bytes = 0;
    };

    void apply_theme();
    void render_launcher_hub(LibretroHost& host,
                             const GLRenderer& renderer,
                             InputAudioSystem& input_audio,
                             HostConfig& cfg,
                             const std::filesystem::path& app_root,
                             double current_fps,
                             OverlayActions& actions);
    void render_game_detail_panel(LibretroHost& host,
                                  const GLRenderer& renderer,
                                  InputAudioSystem& input_audio,
                                  HostConfig& cfg,
                                  const std::filesystem::path& app_root,
                                  double current_fps,
                                  OverlayActions& actions,
                                  bool compact_header);
    void open_file_browser(BrowserMode mode, const std::filesystem::path& start_dir);
    void request_file_dialog(BrowserMode mode, const std::filesystem::path& start_dir,
                             const HostConfig& cfg, bool force_native = false);
    void open_native_file_dialog(BrowserMode mode, const std::filesystem::path& start_dir);
    void poll_native_file_dialog(HostConfig& cfg, const std::filesystem::path& app_root);
    void stop_native_file_dialog();
    void add_paths_to_library(const std::filesystem::path* paths, size_t count,
                              BrowserMode mode, HostConfig& cfg,
                              const std::filesystem::path& app_root);
    void scan_browser_dir(const std::filesystem::path& dir);
    void render_file_browser_modal(InputAudioSystem& input_audio,
                                   HostConfig& cfg,
                                   const std::filesystem::path& app_root,
                                   OverlayActions& actions);

    void render_main_overlay(LibretroHost& host,
                             const GLRenderer& renderer,
                             InputAudioSystem& input_audio,
                             HostConfig& cfg,
                             double current_fps,
                             OverlayActions& actions);
    void render_movelist_tab();
    void render_controls_tab(const InputAudioSystem& input_audio);
    void render_appearance_options(InputAudioSystem& input_audio, HostConfig& cfg,
                                   OverlayActions& actions);
    void render_common_settings(InputAudioSystem& input_audio, HostConfig& cfg,
                                OverlayActions& actions, bool show_stretch);
    void render_options_modal(InputAudioSystem& input_audio, HostConfig& cfg,
                              OverlayActions& actions);
    void render_video_core_tab(LibretroHost& host, InputAudioSystem& input_audio,
                               HostConfig& cfg, OverlayActions& actions,
                               bool embed_in_scroll = false);
    void render_console_tab(const LibretroHost& host,
                            const GLRenderer& renderer,
                            const InputAudioSystem& input_audio,
                            double current_fps);
    void render_toast();

    struct SlotThumbnail {
        GLuint tex = 0;
        int w = 0;
        int h = 0;
        std::filesystem::file_time_type mtime{};
        bool exists = false;
    };

    const SlotThumbnail* get_slot_thumbnail(const std::filesystem::path& png_path);
    void release_slot_thumbnails();

    void push_bold(float size = 0.0f) const;
    void push_title(float size = 0.0f) const;
    void push_small(float size = 0.0f) const;
    void push_mono(float size = 0.0f) const;
    void pop_font() const;
    void draw_rounded_image(GLuint tex, float w, float h, float rounding,
                            unsigned int border_col = 0) const;
    void update_animations(float dt, bool game_loaded);
    void render_splash_screen(InputAudioSystem& input_audio, const HostConfig& cfg);
    void release_splash_textures();
    void render_snowflake_cursor(bool ui_interactive, const HostConfig& cfg);
    void trigger_ui_sound(InputAudioSystem& input_audio, const HostConfig& cfg,
                          float gain = 1.0f, UiSfx kind = static_cast<UiSfx>(0));
    void suppress_last_item_auto_sfx();
    bool checkbox_with_sfx(const char* label, bool* value,
                           InputAudioSystem& input_audio, const HostConfig& cfg);
    bool button_with_sfx(const char* label, float w, float h, UiSfx kind,
                         InputAudioSystem& input_audio, const HostConfig& cfg);
    bool combo_with_sfx(const char* label, int* current_idx, const char* const items[],
                        int count, float width, InputAudioSystem& input_audio,
                        const HostConfig& cfg, UiSfx change_sfx,
                        const UiSfx* item_sfx = nullptr);
    void update_ui_sound(InputAudioSystem& input_audio, const HostConfig& cfg,
                         bool ui_interactive);

    ImFont* font_regular_ = nullptr;
    ImFont* font_bold_ = nullptr;
    ImFont* font_title_ = nullptr;
    ImFont* font_small_ = nullptr;
    ImFont* font_mono_ = nullptr;
    SDL_Window* window_ = nullptr;
    GLuint app_icon_tex_ = 0;
    GLuint app_bg_tex_ = 0;
    int app_bg_w_ = 0;
    int app_bg_h_ = 0;
    std::unordered_map<std::string, SlotThumbnail> slot_thumbs_;

    // Lightweight UI animation state
    float anim_time_ = 0.0f;
    float overlay_alpha_ = 0.0f;
    float toast_alpha_ = 0.0f;
    float hero_fade_ = 1.0f;
    float hero_slide_ = 0.0f;
    float cursor_hover_t_ = 0.0f;
    float cursor_click_t_ = 0.0f;
    int last_hero_game_ = -1;
    std::vector<float> card_hover_anim_;

    // Startup splash screen state (3s hold + smooth fade-out)
    GLuint splash_bg_tex_ = 0;
    GLuint splash_logo_tex_ = 0;
    GLuint splash_text_tex_ = 0;
    int splash_bg_w_ = 0, splash_bg_h_ = 0;
    int splash_logo_w_ = 0, splash_logo_h_ = 0;
    int splash_text_w_ = 0, splash_text_h_ = 0;
    bool splash_active_ = false;
    bool splash_clock_started_ = false;
    bool splash_boot_sfx_played_ = false;
    std::chrono::steady_clock::time_point splash_start_tp_{};

    // Console / Gamepad navigation & UI SFX tracking
    double last_sfx_time_ = -1.0;
    bool explicit_sfx_played_ = false;
    std::unordered_set<unsigned int> suppressed_sfx_ids_;
    bool had_modal_or_active_prev_ = false;
    int launcher_tab_idx_ = 0;
    int launcher_tab_req_ = -1;
    int overlay_tab_idx_ = 0;
    int overlay_tab_req_ = -1;

    bool initialized_ = false;
    bool visible_ = false;
    bool gallery_mode_ = false;
    bool gallery_detail_open_ = false;
    bool gallery_focus_covers_ = false;
    bool gallery_focus_detail_ = false;
    int state_slot_ = 1;
    int selected_char_ = 0;
    int selected_game_ = 0;

    char library_filter_buf_[128] = {};
    char core_filter_buf_[128] = {};
    std::vector<PspGameMetadata> library_;

    BrowserMode browser_mode_ = BrowserMode::None;
    std::filesystem::path browser_dir_;
    std::vector<BrowserEntry> browser_entries_;
    int browser_selected_ = -1;
    bool browser_show_all_files_ = false;
    bool browser_open_popup_ = false;
    bool options_modal_open_ = false;
    bool options_open_popup_ = false;

    std::atomic<bool> native_dialog_running_{false};
    std::atomic<int> native_dialog_pid_{-1};
    std::thread native_dialog_thread_;
    std::mutex native_dialog_mutex_;
    bool native_dialog_ready_ = false;
    bool native_dialog_failed_ = false;
    BrowserMode native_dialog_mode_ = BrowserMode::None;
    std::vector<std::filesystem::path> native_dialog_paths_;

    std::string toast_text_;
    std::chrono::steady_clock::time_point toast_until_{};
};
