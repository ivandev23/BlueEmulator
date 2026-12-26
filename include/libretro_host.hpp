#pragma once

#include "libretro.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

class GLRenderer;

/** @brief Par valor/etiqueta para una opción expuesta por el núcleo Libretro. */
struct CoreOptionValue {
    std::string value;
    std::string label;
};

/** @brief Opción configurable de PPSSPP registrada mediante `SET_CORE_OPTIONS_V2`. */
struct CoreOption {
    std::string key;
    std::string desc;
    std::string info;
    std::string category_key;
    std::string category_desc;
    std::string default_value;
    std::string current_value;
    std::vector<CoreOptionValue> values;
    bool visible = true;
};

/** @brief Entrada de registro capturada desde `cb_log_printf` del núcleo. */
struct LogMessage {
    retro_log_level level;
    std::string text;
};

/**
 * @brief Puente C++17 entre BlueEmulator y el núcleo dinámico `ppsspp_libretro` (`.so`/`.dll`).
 *
 * Carga el núcleo mediante `dlopen`/`LoadLibraryW`, negocia contexto OpenGL 3.3 Core,
 * expone las interfaces de tiempo/SIMD (`RETRO_ENVIRONMENT_GET_PERF_INTERFACE`) y gestiona
 * estados rápidos comprimidos con cabecera `BEZ1` (`zlib`) manteniendo compatibilidad con volcados crudos.
 */
class LibretroHost {
public:
    using AudioCallback = std::function<void(const int16_t* frames, size_t frame_count)>;

    LibretroHost() = default;
    ~LibretroHost();

    LibretroHost(const LibretroHost&) = delete;
    LibretroHost& operator=(const LibretroHost&) = delete;

    /** @brief Carga el binario del núcleo y resuelve todos los símbolos de la ABI Libretro. */
    bool load_core(const std::filesystem::path& core_path,
                   const std::filesystem::path& system_dir,
                   const std::filesystem::path& save_dir,
                   GLRenderer* renderer,
                   const std::string& preferred_resolution);

    /** @brief Arranca una imagen PSP (`.iso`/`.cso`/`.pbp`) e inicializa el contexto HW si procede. */
    bool load_game(const std::filesystem::path& iso_path);
    /** @brief Destruye el contexto HW actual y descarga la sesión del juego activo. */
    void unload_game();
    /** @brief Descarga el juego activo, llama a `retro_deinit` y cierra la biblioteca compartida. */
    void shutdown();

    /** @brief Avanza exactamente un fotograma de emulación (`retro_run`). */
    void run_frame();
    /** @brief Envía un reinicio suave (`retro_reset`) al juego cargado. */
    void reset_game();

    /** @brief Serializa y guarda la ranura `1..5` comprimida con `zlib` (`BEZ1`) de forma atómica. */
    bool save_state_slot(int slot);
    /** @brief Carga una ranura `1..5`, descomprimiendo formato `BEZ1` o aceptando guardados crudos legados. */
    bool load_state_slot(int slot);
    /** @brief Comprueba si existe archivo `.stateN` para la ISO activa. */
    bool has_state_slot(int slot) const;
    /** @brief Devuelve la ruta del archivo `.stateN` asociado a `iso_path_`. */
    std::filesystem::path state_path_for_slot(int slot) const;
    /** @brief Devuelve la ruta de la miniatura `.stateN.png` asociada a una ranura. */
    std::filesystem::path state_thumb_path_for_slot(int slot) const;

    /** @brief Registra el callback que recibe lotes PCM estéreo desde `cb_audio_sample_batch`. */
    void set_audio_callback(AudioCallback cb) { audio_cb_ = std::move(cb); }
    /** @brief Activa o silencia logs informativos detallados del núcleo por consola. */
    void set_verbose(bool v) { verbose_ = v; }
    /** @brief Actualiza la máscara RetroPad y ejes analógicos antes de `run_frame()`. */
    void set_input_state(uint16_t joypad_mask, int16_t lx, int16_t ly, int16_t rx, int16_t ry);

    /** @brief Cambia el valor de una opción interna de PPSSPP y marca `options_dirty_`. */
    void set_option_value(const std::string& key, const std::string& value);
    std::vector<CoreOption>& options() { return options_; }
    const std::vector<CoreOption>& options() const { return options_; }

    const retro_system_info& system_info() const { return sys_info_; }
    const retro_system_av_info& av_info() const { return av_info_; }
    bool is_core_loaded() const { return core_loaded_; }
    bool is_game_loaded() const { return game_loaded_; }
    bool is_hw_render() const { return hw_render_enabled_; }
    bool bottom_left_origin() const { return hw_cb_.bottom_left_origin; }
    bool should_quit() const { return core_requested_shutdown_; }
    const std::filesystem::path& loaded_iso_path() const { return iso_path_; }
    const std::vector<LogMessage>& logs() const { return logs_; }
    void append_log(retro_log_level level, const std::string& msg);
    uint64_t fbo_query_count() const { return fbo_query_count_; } ///< Veces que el core consultó el FBO.
    uint64_t hw_frame_count() const { return hw_frame_count_; }   ///< Fotogramas entregados vía GPU OpenGL.
    uint64_t sw_frame_count() const { return sw_frame_count_; }   ///< Fotogramas subidos por vía software.
    uint64_t dup_frame_count() const { return dup_frame_count_; } ///< Fotogramas duplicados/omitidos por el core.

private:
    bool handle_environment(unsigned cmd, void* data);
    void register_options_v2(const retro_core_options_v2* opts, const retro_core_options_v2* local);
    void register_options_v1(const retro_core_option_definition* defs);
    void register_variables(const retro_variable* vars);
    void apply_preferred_defaults();

    static bool RETRO_CALLCONV cb_environment(unsigned cmd, void* data);
    static void RETRO_CALLCONV cb_video_refresh(const void* data, unsigned width, unsigned height, size_t pitch);
    static void RETRO_CALLCONV cb_audio_sample(int16_t left, int16_t right);
    static size_t RETRO_CALLCONV cb_audio_sample_batch(const int16_t* data, size_t frames);
    static void RETRO_CALLCONV cb_input_poll(void);
    static int16_t RETRO_CALLCONV cb_input_state(unsigned port, unsigned device, unsigned index, unsigned id);
    static uintptr_t RETRO_CALLCONV cb_get_current_framebuffer(void);
    static retro_proc_address_t RETRO_CALLCONV cb_get_proc_address(const char* sym);
    static void RETRO_CALLCONV cb_log_printf(enum retro_log_level level, const char* fmt, ...);

    void* dl_handle_ = nullptr;
    GLRenderer* renderer_ = nullptr;

    std::string system_dir_str_;
    std::string save_dir_str_;
    std::string assets_dir_str_;
    std::filesystem::path iso_path_;
    std::filesystem::path save_dir_;
    std::string preferred_resolution_;

    bool core_loaded_ = false;
    bool game_loaded_ = false;
    bool hw_render_enabled_ = false;
    bool options_dirty_ = false;
    bool core_requested_shutdown_ = false;
    bool verbose_ = false;
    uint64_t fbo_query_count_ = 0;
    uint64_t hw_frame_count_ = 0;
    uint64_t sw_frame_count_ = 0;
    uint64_t dup_frame_count_ = 0;
    retro_pixel_format pixel_format_ = RETRO_PIXEL_FORMAT_XRGB8888;

    retro_system_info sys_info_{};
    retro_system_av_info av_info_{};
    retro_hw_render_callback hw_cb_{};

    uint16_t joypad_mask_ = 0;
    int16_t analog_lx_ = 0;
    int16_t analog_ly_ = 0;
    int16_t analog_rx_ = 0;
    int16_t analog_ry_ = 0;

    AudioCallback audio_cb_;
    std::vector<CoreOption> options_;
    std::unordered_map<std::string, size_t> option_index_;
    std::vector<LogMessage> logs_;

    // Core symbols
    void (*fn_retro_init)(void) = nullptr;
    void (*fn_retro_deinit)(void) = nullptr;
    unsigned (*fn_retro_api_version)(void) = nullptr;
    void (*fn_retro_get_system_info)(struct retro_system_info*) = nullptr;
    void (*fn_retro_get_system_av_info)(struct retro_system_av_info*) = nullptr;
    void (*fn_retro_set_controller_port_device)(unsigned, unsigned) = nullptr;
    void (*fn_retro_reset)(void) = nullptr;
    void (*fn_retro_run)(void) = nullptr;
    size_t (*fn_retro_serialize_size)(void) = nullptr;
    bool (*fn_retro_serialize)(void*, size_t) = nullptr;
    bool (*fn_retro_unserialize)(const void*, size_t) = nullptr;
    bool (*fn_retro_load_game)(const struct retro_game_info*) = nullptr;
    void (*fn_retro_unload_game)(void) = nullptr;
    void (*fn_retro_set_environment)(retro_environment_t) = nullptr;
    void (*fn_retro_set_video_refresh)(retro_video_refresh_t) = nullptr;
    void (*fn_retro_set_audio_sample)(retro_audio_sample_t) = nullptr;
    void (*fn_retro_set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
    void (*fn_retro_set_input_poll)(retro_input_poll_t) = nullptr;
    void (*fn_retro_set_input_state)(retro_input_state_t) = nullptr;
};
