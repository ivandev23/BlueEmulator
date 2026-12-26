#include "libretro_host.hpp"
#include "gl_renderer.hpp"

#include <SDL2/SDL.h>
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif
#include <fstream>
#include <sstream>
#include <zlib.h>

namespace fs = std::filesystem;

namespace {

constexpr char kSavestateMagic[4] = {'B', 'E', 'Z', '1'};
constexpr size_t kSavestateHeaderBytes = 12;
constexpr uint64_t kMaxSavestateRawBytes = 512ull * 1024ull * 1024ull;

void write_u64_le(uint8_t* dst, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        dst[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFu);
    }
}

uint64_t read_u64_le(const uint8_t* src) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= (static_cast<uint64_t>(src[i]) << (i * 8));
    }
    return v;
}

LibretroHost* g_host = nullptr;

retro_time_t RETRO_CALLCONV perf_get_time_usec(void) {
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(now).count();
}

uint64_t RETRO_CALLCONV perf_get_cpu_features(void) {
    uint64_t feat = 0;
#if defined(__x86_64__) || defined(__i386__)
    if (__builtin_cpu_supports("sse")) feat |= RETRO_SIMD_SSE;
    if (__builtin_cpu_supports("sse2")) feat |= RETRO_SIMD_SSE2;
    if (__builtin_cpu_supports("avx")) feat |= RETRO_SIMD_AVX;
    if (__builtin_cpu_supports("avx2")) feat |= RETRO_SIMD_AVX2;
#endif
    return feat;
}

retro_perf_tick_t RETRO_CALLCONV perf_get_counter(void) {
    return static_cast<retro_perf_tick_t>(perf_get_time_usec());
}

void RETRO_CALLCONV perf_register(struct retro_perf_counter*) {}
void RETRO_CALLCONV perf_start(struct retro_perf_counter*) {}
void RETRO_CALLCONV perf_stop(struct retro_perf_counter*) {}
void RETRO_CALLCONV perf_log(void) {}

template <typename Fn>
bool load_sym(void* handle, Fn& out, const char* name) {
#ifdef _WIN32
    FARPROC sym = GetProcAddress(static_cast<HMODULE>(handle), name);
    out = reinterpret_cast<Fn>(reinterpret_cast<void*>(sym));
    if (!out) {
        std::fprintf(stderr, "[Libretro] Missing symbol %s (err=%lu)\n",
                     name, static_cast<unsigned long>(GetLastError()));
        return false;
    }
    return true;
#else
    out = reinterpret_cast<Fn>(dlsym(handle, name));
    if (!out) {
        std::fprintf(stderr, "[Libretro] Missing symbol %s: %s\n", name, dlerror());
        return false;
    }
    return true;
#endif
}

} // namespace

LibretroHost::~LibretroHost() {
    shutdown();
}

void LibretroHost::append_log(retro_log_level level, const std::string& msg) {
    if (logs_.size() >= 500) {
        logs_.erase(logs_.begin(), logs_.begin() + 100);
    }
    logs_.push_back({level, msg});
    if (verbose_ || level >= RETRO_LOG_WARN) {
        std::fprintf(stderr, "[Core] %s\n", msg.c_str());
    }
}

void RETRO_CALLCONV LibretroHost::cb_log_printf(enum retro_log_level level, const char* fmt, ...) {
    if (!g_host || !fmt) return;
    char buf[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    size_t len = std::strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
        buf[--len] = '\0';
    }
    if (len > 0) {
        g_host->append_log(level, buf);
    }
}

bool LibretroHost::load_core(const fs::path& core_path,
                             const fs::path& system_dir,
                             const fs::path& save_dir,
                             GLRenderer* renderer,
                             const std::string& preferred_resolution) {
    shutdown();
    g_host = this;
    renderer_ = renderer;
    preferred_resolution_ = preferred_resolution;

    std::error_code ec;
    fs::create_directories(system_dir, ec);
    fs::create_directories(save_dir, ec);

    system_dir_str_ = fs::weakly_canonical(system_dir, ec).u8string();
    if (system_dir_str_.empty()) system_dir_str_ = system_dir.u8string();
    save_dir_ = fs::weakly_canonical(save_dir, ec);
    if (save_dir_.empty()) save_dir_ = save_dir;
    save_dir_str_ = save_dir_.u8string();
    assets_dir_str_ = system_dir_str_;

#ifdef _WIN32
    dl_handle_ = reinterpret_cast<void*>(LoadLibraryW(core_path.c_str()));
    if (!dl_handle_) {
        append_log(RETRO_LOG_ERROR,
                   "LoadLibrary failed (err=" + std::to_string(GetLastError()) + "): " +
                       core_path.u8string());
        return false;
    }
#else
    dl_handle_ = dlopen(core_path.c_str(), RTLD_LAZY);
    if (!dl_handle_) {
        append_log(RETRO_LOG_ERROR, std::string("dlopen failed: ") + (dlerror() ? dlerror() : "unknown"));
        return false;
    }
#endif

    bool ok = true;
    ok &= load_sym(dl_handle_, fn_retro_init, "retro_init");
    ok &= load_sym(dl_handle_, fn_retro_deinit, "retro_deinit");
    ok &= load_sym(dl_handle_, fn_retro_api_version, "retro_api_version");
    ok &= load_sym(dl_handle_, fn_retro_get_system_info, "retro_get_system_info");
    ok &= load_sym(dl_handle_, fn_retro_get_system_av_info, "retro_get_system_av_info");
    ok &= load_sym(dl_handle_, fn_retro_set_controller_port_device, "retro_set_controller_port_device");
    ok &= load_sym(dl_handle_, fn_retro_reset, "retro_reset");
    ok &= load_sym(dl_handle_, fn_retro_run, "retro_run");
    ok &= load_sym(dl_handle_, fn_retro_serialize_size, "retro_serialize_size");
    ok &= load_sym(dl_handle_, fn_retro_serialize, "retro_serialize");
    ok &= load_sym(dl_handle_, fn_retro_unserialize, "retro_unserialize");
    ok &= load_sym(dl_handle_, fn_retro_load_game, "retro_load_game");
    ok &= load_sym(dl_handle_, fn_retro_unload_game, "retro_unload_game");
    ok &= load_sym(dl_handle_, fn_retro_set_environment, "retro_set_environment");
    ok &= load_sym(dl_handle_, fn_retro_set_video_refresh, "retro_set_video_refresh");
    ok &= load_sym(dl_handle_, fn_retro_set_audio_sample, "retro_set_audio_sample");
    ok &= load_sym(dl_handle_, fn_retro_set_audio_sample_batch, "retro_set_audio_sample_batch");
    ok &= load_sym(dl_handle_, fn_retro_set_input_poll, "retro_set_input_poll");
    ok &= load_sym(dl_handle_, fn_retro_set_input_state, "retro_set_input_state");

    if (!ok) {
        shutdown();
        return false;
    }

    fn_retro_set_environment(&LibretroHost::cb_environment);
    fn_retro_set_video_refresh(&LibretroHost::cb_video_refresh);
    fn_retro_set_audio_sample(&LibretroHost::cb_audio_sample);
    fn_retro_set_audio_sample_batch(&LibretroHost::cb_audio_sample_batch);
    fn_retro_set_input_poll(&LibretroHost::cb_input_poll);
    fn_retro_set_input_state(&LibretroHost::cb_input_state);

    fn_retro_get_system_info(&sys_info_);
    fn_retro_init();
    core_loaded_ = true;

    append_log(RETRO_LOG_INFO,
               std::string("Loaded core: ") +
               (sys_info_.library_name ? sys_info_.library_name : "unknown") + " " +
               (sys_info_.library_version ? sys_info_.library_version : ""));
    return true;
}

bool LibretroHost::load_game(const fs::path& iso_path) {
    if (!core_loaded_) return false;
    if (game_loaded_) unload_game();

    std::error_code ec;
    if (!fs::exists(iso_path, ec)) {
        append_log(RETRO_LOG_ERROR, "ISO file not found: " + iso_path.string());
        return false;
    }

    iso_path_ = fs::weakly_canonical(iso_path, ec);
    if (iso_path_.empty()) iso_path_ = iso_path;

    retro_game_info game{};
    std::string path_str = iso_path_.u8string();
    game.path = path_str.c_str();
    game.data = nullptr;
    game.size = 0;

    std::vector<char> fallback_buf;
    if (!sys_info_.need_fullpath) {
        std::ifstream f(iso_path_, std::ios::binary | std::ios::ate);
        if (!f.is_open()) return false;
        auto sz = f.tellg();
        f.seekg(0, std::ios::beg);
        fallback_buf.resize(static_cast<size_t>(sz));
        f.read(fallback_buf.data(), sz);
        game.data = fallback_buf.data();
        game.size = fallback_buf.size();
    }

    hw_render_enabled_ = false;
    std::memset(&hw_cb_, 0, sizeof(hw_cb_));

    if (!fn_retro_load_game(&game)) {
        append_log(RETRO_LOG_ERROR, "retro_load_game failed for: " + path_str);
        return false;
    }

    game_loaded_ = true;
    fn_retro_get_system_av_info(&av_info_);
    if (av_info_.timing.fps <= 1.0) av_info_.timing.fps = 60.0;
    if (av_info_.timing.sample_rate <= 1.0) av_info_.timing.sample_rate = 44100.0;

    if (renderer_) {
        renderer_->ensure_fbo_size(av_info_.geometry.max_width, av_info_.geometry.max_height);
    }

    fn_retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);

    if (hw_render_enabled_ && hw_cb_.context_reset) {
        hw_cb_.context_reset();
    }

    append_log(RETRO_LOG_INFO, "Loaded game: " + iso_path_.filename().string());
    return true;
}

void LibretroHost::unload_game() {
    if (!core_loaded_ || !game_loaded_) return;
    if (hw_render_enabled_ && hw_cb_.context_destroy) {
        hw_cb_.context_destroy();
    }
    fn_retro_unload_game();
    game_loaded_ = false;
    hw_render_enabled_ = false;
}

void LibretroHost::shutdown() {
    unload_game();
    if (core_loaded_ && fn_retro_deinit) {
        fn_retro_deinit();
    }
    core_loaded_ = false;
    if (dl_handle_) {
#ifdef _WIN32
        FreeLibrary(static_cast<HMODULE>(dl_handle_));
#else
        dlclose(dl_handle_);
#endif
        dl_handle_ = nullptr;
    }
    if (g_host == this) {
        g_host = nullptr;
    }
}

void LibretroHost::run_frame() {
    if (core_loaded_ && game_loaded_) {
        fn_retro_run();
    }
}

void LibretroHost::reset_game() {
    if (core_loaded_ && game_loaded_) {
        fn_retro_reset();
        append_log(RETRO_LOG_INFO, "Game reset");
    }
}

fs::path LibretroHost::state_path_for_slot(int slot) const {
    std::string stem = iso_path_.empty() ? "game" : iso_path_.stem().string();
    return save_dir_ / (stem + ".state" + std::to_string(slot));
}

fs::path LibretroHost::state_thumb_path_for_slot(int slot) const {
    return fs::path(state_path_for_slot(slot).string() + ".png");
}

bool LibretroHost::has_state_slot(int slot) const {
    std::error_code ec;
    return game_loaded_ && fs::exists(state_path_for_slot(slot), ec);
}

bool LibretroHost::save_state_slot(int slot) {
    if (!core_loaded_ || !game_loaded_) return false;
    size_t sz = fn_retro_serialize_size();
    if (sz == 0) return false;

    std::vector<uint8_t> buf(sz);
    if (!fn_retro_serialize(buf.data(), sz)) {
        append_log(RETRO_LOG_WARN, "Failed to serialize state");
        return false;
    }

    std::vector<uint8_t> out_buf;
    uLongf comp_bound = compressBound(static_cast<uLong>(sz));
    out_buf.resize(kSavestateHeaderBytes + static_cast<size_t>(comp_bound));
    std::memcpy(out_buf.data(), kSavestateMagic, 4);
    write_u64_le(out_buf.data() + 4, static_cast<uint64_t>(sz));

    uLongf comp_len = comp_bound;
    int zres = compress2(out_buf.data() + kSavestateHeaderBytes, &comp_len,
                         buf.data(), static_cast<uLong>(sz), 3);
    if (zres == Z_OK) {
        out_buf.resize(kSavestateHeaderBytes + static_cast<size_t>(comp_len));
    } else {
        // Fallback to raw payload if zlib fails unexpectedly.
        out_buf = std::move(buf);
    }

    const fs::path target = state_path_for_slot(slot);
    const fs::path tmp = fs::path(target.string() + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out.write(reinterpret_cast<const char*>(out_buf.data()),
                  static_cast<std::streamsize>(out_buf.size()));
        if (!out.good()) {
            std::error_code ec;
            fs::remove(tmp, ec);
            return false;
        }
    }

    std::error_code ec;
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    append_log(RETRO_LOG_INFO, "Saved state to slot " + std::to_string(slot));
    return true;
}

bool LibretroHost::load_state_slot(int slot) {
    if (!core_loaded_ || !game_loaded_) return false;
    fs::path p = state_path_for_slot(slot);
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;

    auto sz = in.tellg();
    if (sz <= 0) return false;
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> file_bytes(static_cast<size_t>(sz));
    in.read(reinterpret_cast<char*>(file_bytes.data()), sz);
    if (!in.good() && !in.eof()) return false;

    if (file_bytes.size() >= kSavestateHeaderBytes &&
        std::memcmp(file_bytes.data(), kSavestateMagic, 4) == 0) {
        uint64_t raw_size = read_u64_le(file_bytes.data() + 4);
        if (raw_size == 0 || raw_size > kMaxSavestateRawBytes) {
            append_log(RETRO_LOG_WARN, "Corrupt compressed state header in slot " + std::to_string(slot));
            return false;
        }
        std::vector<uint8_t> raw(static_cast<size_t>(raw_size));
        uLongf out_len = static_cast<uLongf>(raw_size);
        int zres = uncompress(raw.data(), &out_len,
                              file_bytes.data() + kSavestateHeaderBytes,
                              static_cast<uLong>(file_bytes.size() - kSavestateHeaderBytes));
        if (zres != Z_OK || out_len != raw_size) {
            append_log(RETRO_LOG_WARN, "Failed to decompress state slot " + std::to_string(slot));
            return false;
        }
        if (!fn_retro_unserialize(raw.data(), raw.size())) {
            append_log(RETRO_LOG_WARN, "Failed to unserialize compressed state slot " + std::to_string(slot));
            return false;
        }
    } else if (!fn_retro_unserialize(file_bytes.data(), file_bytes.size())) {
        append_log(RETRO_LOG_WARN, "Failed to unserialize state slot " + std::to_string(slot));
        return false;
    }
    append_log(RETRO_LOG_INFO, "Loaded state from slot " + std::to_string(slot));
    return true;
}

void LibretroHost::set_input_state(uint16_t joypad_mask, int16_t lx, int16_t ly, int16_t rx, int16_t ry) {
    joypad_mask_ = joypad_mask;
    analog_lx_ = lx;
    analog_ly_ = ly;
    analog_rx_ = rx;
    analog_ry_ = ry;
}

void LibretroHost::set_option_value(const std::string& key, const std::string& value) {
    auto it = option_index_.find(key);
    if (it != option_index_.end()) {
        if (options_[it->second].current_value != value) {
            options_[it->second].current_value = value;
            options_dirty_ = true;
        }
    }
}

void LibretroHost::register_options_v2(const retro_core_options_v2* opts,
                                       const retro_core_options_v2* local) {
    if (!opts || !opts->definitions) return;

    std::unordered_map<std::string, std::string> cat_names;
    if (opts->categories) {
        for (size_t i = 0; opts->categories[i].key != nullptr; ++i) {
            const char* desc = opts->categories[i].desc ? opts->categories[i].desc : opts->categories[i].key;
            cat_names[opts->categories[i].key] = desc;
        }
    }
    if (local && local->categories) {
        for (size_t i = 0; local->categories[i].key != nullptr; ++i) {
            if (local->categories[i].desc) {
                cat_names[local->categories[i].key] = local->categories[i].desc;
            }
        }
    }

    for (size_t i = 0; opts->definitions[i].key != nullptr; ++i) {
        const auto& def = opts->definitions[i];
        CoreOption opt;
        opt.key = def.key;
        opt.desc = def.desc ? def.desc : def.key;
        opt.info = def.info ? def.info : "";
        opt.category_key = def.category_key ? def.category_key : "";
        if (!opt.category_key.empty() && cat_names.count(opt.category_key)) {
            opt.category_desc = cat_names[opt.category_key];
        }
        opt.default_value = def.default_value ? def.default_value : "";

        for (size_t v = 0; v < RETRO_NUM_CORE_OPTION_VALUES_MAX && def.values[v].value != nullptr; ++v) {
            std::string val = def.values[v].value;
            std::string lbl = def.values[v].label ? def.values[v].label : val;
            opt.values.push_back({val, lbl});
        }
        if (opt.default_value.empty() && !opt.values.empty()) {
            opt.default_value = opt.values[0].value;
        }

        auto existing = option_index_.find(opt.key);
        if (existing != option_index_.end()) {
            opt.current_value = options_[existing->second].current_value;
            options_[existing->second] = std::move(opt);
        } else {
            opt.current_value = opt.default_value;
            option_index_[opt.key] = options_.size();
            options_.push_back(std::move(opt));
        }
    }
    apply_preferred_defaults();
}

void LibretroHost::register_options_v1(const retro_core_option_definition* defs) {
    if (!defs) return;
    for (size_t i = 0; defs[i].key != nullptr; ++i) {
        const auto& def = defs[i];
        CoreOption opt;
        opt.key = def.key;
        opt.desc = def.desc ? def.desc : def.key;
        opt.info = def.info ? def.info : "";
        opt.default_value = def.default_value ? def.default_value : "";
        for (size_t v = 0; v < RETRO_NUM_CORE_OPTION_VALUES_MAX && def.values[v].value != nullptr; ++v) {
            std::string val = def.values[v].value;
            std::string lbl = def.values[v].label ? def.values[v].label : val;
            opt.values.push_back({val, lbl});
        }
        if (opt.default_value.empty() && !opt.values.empty()) {
            opt.default_value = opt.values[0].value;
        }
        auto existing = option_index_.find(opt.key);
        if (existing != option_index_.end()) {
            opt.current_value = options_[existing->second].current_value;
            options_[existing->second] = std::move(opt);
        } else {
            opt.current_value = opt.default_value;
            option_index_[opt.key] = options_.size();
            options_.push_back(std::move(opt));
        }
    }
    apply_preferred_defaults();
}

void LibretroHost::register_variables(const retro_variable* vars) {
    if (!vars) return;
    for (size_t i = 0; vars[i].key != nullptr; ++i) {
        CoreOption opt;
        opt.key = vars[i].key;
        std::string raw = vars[i].value ? vars[i].value : "";
        size_t semi = raw.find(';');
        if (semi != std::string::npos) {
            opt.desc = raw.substr(0, semi);
            std::string rest = raw.substr(semi + 1);
            size_t first = rest.find_first_not_of(' ');
            if (first != std::string::npos) rest = rest.substr(first);
            std::stringstream ss(rest);
            std::string item;
            while (std::getline(ss, item, '|')) {
                opt.values.push_back({item, item});
            }
        } else {
            opt.desc = opt.key;
        }
        if (!opt.values.empty()) {
            opt.default_value = opt.values[0].value;
        }
        auto existing = option_index_.find(opt.key);
        if (existing != option_index_.end()) {
            opt.current_value = options_[existing->second].current_value;
            options_[existing->second] = std::move(opt);
        } else {
            opt.current_value = opt.default_value;
            option_index_[opt.key] = options_.size();
            options_.push_back(std::move(opt));
        }
    }
    apply_preferred_defaults();
}

void LibretroHost::apply_preferred_defaults() {
    auto apply_if_valid = [this](const std::string& key, const std::string& val) {
        if (val.empty()) return;
        auto it = option_index_.find(key);
        if (it == option_index_.end()) return;
        auto& opt = options_[it->second];
        for (const auto& candidate : opt.values) {
            if (candidate.value == val) {
                opt.current_value = val;
                return;
            }
        }
    };

    apply_if_valid("ppsspp_internal_resolution", preferred_resolution_);
    apply_if_valid("ppsspp_texture_filtering", "Linear");
}

bool LibretroHost::handle_environment(unsigned cmd, void* data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_CAN_DUPE: {
            if (data) *static_cast<bool*>(data) = true;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: {
            if (data) *static_cast<const char**>(data) = system_dir_str_.c_str();
            return true;
        }
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: {
            if (data) *static_cast<const char**>(data) = save_dir_str_.c_str();
            return true;
        }
        case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY: {
            if (data) *static_cast<const char**>(data) = assets_dir_str_.c_str();
            return true;
        }
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            if (!data) return false;
            auto fmt = *static_cast<const retro_pixel_format*>(data);
            if (fmt == RETRO_PIXEL_FORMAT_XRGB8888 || fmt == RETRO_PIXEL_FORMAT_RGB565 ||
                fmt == RETRO_PIXEL_FORMAT_0RGB1555) {
                pixel_format_ = fmt;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER: {
            if (data) {
                *static_cast<retro_hw_context_type*>(data) = RETRO_HW_CONTEXT_OPENGL_CORE;
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_HW_RENDER: {
            if (!data) return false;
            auto* cb = static_cast<retro_hw_render_callback*>(data);
            if (cb->context_type != RETRO_HW_CONTEXT_OPENGL &&
                cb->context_type != RETRO_HW_CONTEXT_OPENGL_CORE) {
                append_log(RETRO_LOG_WARN, "Unsupported HW context type requested: " +
                                           std::to_string(cb->context_type));
                return false;
            }
            cb->get_current_framebuffer = &LibretroHost::cb_get_current_framebuffer;
            cb->get_proc_address = &LibretroHost::cb_get_proc_address;
            hw_cb_ = *cb;
            hw_render_enabled_ = true;
            if (verbose_) {
                std::fprintf(stderr, "[Host] SET_HW_RENDER type=%d ver=%u.%u depth=%d stencil=%d bl_origin=%d cache=%d\n",
                             static_cast<int>(hw_cb_.context_type), hw_cb_.version_major, hw_cb_.version_minor,
                             hw_cb_.depth ? 1 : 0, hw_cb_.stencil ? 1 : 0,
                             hw_cb_.bottom_left_origin ? 1 : 0, hw_cb_.cache_context ? 1 : 0);
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
            if (data) {
                static_cast<retro_log_callback*>(data)->log = &LibretroHost::cb_log_printf;
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_PERF_INTERFACE: {
            if (data) {
                auto* perf = static_cast<retro_perf_callback*>(data);
                perf->get_time_usec = &perf_get_time_usec;
                perf->get_cpu_features = &perf_get_cpu_features;
                perf->get_perf_counter = &perf_get_counter;
                perf->perf_register = &perf_register;
                perf->perf_start = &perf_start;
                perf->perf_stop = &perf_stop;
                perf->perf_log = &perf_log;
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: {
            return true;
        }
        case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: {
            if (data) *static_cast<unsigned*>(data) = 2;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: {
            register_options_v2(static_cast<const retro_core_options_v2*>(data), nullptr);
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL: {
            auto* intl = static_cast<const retro_core_options_v2_intl*>(data);
            if (intl) register_options_v2(intl->us, intl->local);
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS: {
            register_options_v1(static_cast<const retro_core_option_definition*>(data));
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL: {
            auto* intl = static_cast<const retro_core_options_intl*>(data);
            if (intl) register_options_v1(intl->us);
            return true;
        }
        case RETRO_ENVIRONMENT_SET_VARIABLES: {
            register_variables(static_cast<const retro_variable*>(data));
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY: {
            if (data) {
                auto* disp = static_cast<const retro_core_option_display*>(data);
                if (disp->key && option_index_.count(disp->key)) {
                    options_[option_index_[disp->key]].visible = disp->visible;
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            if (!data) return false;
            auto* var = static_cast<retro_variable*>(data);
            if (!var->key) {
                var->value = nullptr;
                return false;
            }
            auto it = option_index_.find(var->key);
            if (it != option_index_.end()) {
                var->value = options_[it->second].current_value.c_str();
                return true;
            }
            var->value = nullptr;
            return false;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: {
            if (data) {
                *static_cast<bool*>(data) = options_dirty_;
                options_dirty_ = false;
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_GEOMETRY: {
            if (data) {
                auto* geom = static_cast<const retro_game_geometry*>(data);
                av_info_.geometry.base_width = geom->base_width;
                av_info_.geometry.base_height = geom->base_height;
                if (geom->aspect_ratio > 0.0f) {
                    av_info_.geometry.aspect_ratio = geom->aspect_ratio;
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
            if (data) {
                av_info_ = *static_cast<const retro_system_av_info*>(data);
                if (renderer_) {
                    renderer_->ensure_fbo_size(av_info_.geometry.max_width, av_info_.geometry.max_height);
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_USERNAME: {
            if (data) *static_cast<const char**>(data) = "Player";
            return true;
        }
        case RETRO_ENVIRONMENT_GET_LANGUAGE: {
            if (data) *static_cast<unsigned*>(data) = RETRO_LANGUAGE_ENGLISH;
            return true;
        }
        case RETRO_ENVIRONMENT_SHUTDOWN: {
            core_requested_shutdown_ = true;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
        case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
        case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
            return true;
        default:
            return false;
    }
}

bool RETRO_CALLCONV LibretroHost::cb_environment(unsigned cmd, void* data) {
    return g_host ? g_host->handle_environment(cmd, data) : false;
}

void RETRO_CALLCONV LibretroHost::cb_video_refresh(const void* data, unsigned width,
                                                   unsigned height, size_t pitch) {
    if (!g_host || !g_host->renderer_) return;
    if (!data) {
        ++g_host->dup_frame_count_;
        return;
    }
    if (data == RETRO_HW_FRAME_BUFFER_VALID) {
        ++g_host->hw_frame_count_;
        g_host->renderer_->set_hw_frame_dimensions(width, height);
    } else {
        ++g_host->sw_frame_count_;
        g_host->renderer_->upload_software_frame(data, width, height, pitch, g_host->pixel_format_);
    }
}

void RETRO_CALLCONV LibretroHost::cb_audio_sample(int16_t left, int16_t right) {
    if (!g_host || !g_host->audio_cb_) return;
    int16_t stereo[2] = {left, right};
    g_host->audio_cb_(stereo, 1);
}

size_t RETRO_CALLCONV LibretroHost::cb_audio_sample_batch(const int16_t* data, size_t frames) {
    if (g_host && g_host->audio_cb_ && data && frames > 0) {
        g_host->audio_cb_(data, frames);
    }
    return frames;
}

void RETRO_CALLCONV LibretroHost::cb_input_poll(void) {
    // Polled cleanly once per frame in the SDL event loop.
}

int16_t RETRO_CALLCONV LibretroHost::cb_input_state(unsigned port, unsigned device,
                                                    unsigned index, unsigned id) {
    if (!g_host || port != 0) return 0;

    if (device == RETRO_DEVICE_JOYPAD) {
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
            return static_cast<int16_t>(g_host->joypad_mask_);
        }
        if (id < 16) {
            return (g_host->joypad_mask_ & (1u << id)) ? 1 : 0;
        }
    } else if (device == RETRO_DEVICE_ANALOG) {
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT) {
            return (id == RETRO_DEVICE_ID_ANALOG_X) ? g_host->analog_lx_ : g_host->analog_ly_;
        }
        if (index == RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
            return (id == RETRO_DEVICE_ID_ANALOG_X) ? g_host->analog_rx_ : g_host->analog_ry_;
        }
    }
    return 0;
}

uintptr_t RETRO_CALLCONV LibretroHost::cb_get_current_framebuffer(void) {
    if (!g_host || !g_host->renderer_) return 0;
    ++g_host->fbo_query_count_;
    return static_cast<uintptr_t>(g_host->renderer_->fbo_id());
}

retro_proc_address_t RETRO_CALLCONV LibretroHost::cb_get_proc_address(const char* sym) {
    if (!sym) return nullptr;
    return reinterpret_cast<retro_proc_address_t>(SDL_GL_GetProcAddress(sym));
}
