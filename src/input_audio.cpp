#include "input_audio.hpp"
#include "libretro.h"

#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace fs = std::filesystem;

namespace {

std::string lower_ext(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

fs::path find_ui_sound_file(const fs::path& sound_dir) {
    std::error_code ec;
    if (sound_dir.empty() || !fs::exists(sound_dir, ec)) return {};

    fs::path preferred = sound_dir / "ps5-selection-button.mp3";
    if (fs::exists(preferred, ec) && fs::is_regular_file(preferred, ec)) {
        return preferred;
    }

    std::vector<fs::path> candidates;
    for (const auto& entry : fs::directory_iterator(sound_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().filename() == "psp_boot_sound.mp3") continue;
        std::string ext = lower_ext(entry.path());
        if (ext == ".mp3" || ext == ".wav") {
            candidates.push_back(entry.path());
        }
    }
    if (candidates.empty()) return {};
    std::sort(candidates.begin(), candidates.end());
    return candidates.front();
}

bool decode_sound_to_stereo_s16(const fs::path& path, int target_rate,
                                std::vector<int16_t>& out_stereo,
                                double max_leading_trim_sec = 0.06) {
    out_stereo.clear();
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    std::streamsize sz = in.tellg();
    if (sz <= 0) return false;
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> file_bytes(static_cast<size_t>(sz));
    if (!in.read(reinterpret_cast<char*>(file_bytes.data()), sz)) {
        return false;
    }

    std::string ext = lower_ext(path);
    std::vector<int16_t> raw_interleaved;
    int src_channels = 0;
    int src_rate = 0;

    if (ext == ".mp3") {
        drmp3_config cfg{};
        drmp3_uint64 frame_count = 0;
        drmp3_int16* pcm = drmp3_open_memory_and_read_pcm_frames_s16(
            file_bytes.data(), file_bytes.size(), &cfg, &frame_count, nullptr);
        if (!pcm || frame_count == 0 || cfg.channels == 0 || cfg.sampleRate == 0) {
            if (pcm) drmp3_free(pcm, nullptr);
            return false;
        }
        src_channels = static_cast<int>(cfg.channels);
        src_rate = static_cast<int>(cfg.sampleRate);
        raw_interleaved.assign(pcm, pcm + static_cast<size_t>(frame_count) * src_channels);
        drmp3_free(pcm, nullptr);
    } else if (ext == ".wav") {
        SDL_AudioSpec wav_spec{};
        Uint8* wav_buf = nullptr;
        Uint32 wav_len = 0;
        SDL_RWops* rw = SDL_RWFromConstMem(file_bytes.data(), static_cast<int>(file_bytes.size()));
        if (!rw || !SDL_LoadWAV_RW(rw, 1, &wav_spec, &wav_buf, &wav_len)) {
            return false;
        }
        SDL_AudioCVT cvt{};
        int build_ok = SDL_BuildAudioCVT(
            &cvt, wav_spec.format, wav_spec.channels, wav_spec.freq,
            AUDIO_S16SYS, 2, target_rate);
        if (build_ok < 0) {
            SDL_FreeWAV(wav_buf);
            return false;
        }
        std::vector<Uint8> buf(static_cast<size_t>(wav_len) * static_cast<size_t>(std::max(1, cvt.len_mult)));
        std::memcpy(buf.data(), wav_buf, wav_len);
        SDL_FreeWAV(wav_buf);
        cvt.buf = buf.data();
        cvt.len = static_cast<int>(wav_len);
        if (build_ok > 0 && SDL_ConvertAudio(&cvt) != 0) {
            return false;
        }
        size_t s16_count = static_cast<size_t>(cvt.len_cvt) / sizeof(int16_t);
        const int16_t* ptr = reinterpret_cast<const int16_t*>(cvt.buf);
        raw_interleaved.assign(ptr, ptr + s16_count);
        src_channels = 2;
        src_rate = target_rate;
    } else {
        return false;
    }

    const size_t src_frames = raw_interleaved.size() / static_cast<size_t>(src_channels);
    if (src_frames == 0) return false;

    // Resample (if needed) and normalize into stereo @ target_rate.
    const size_t dst_frames = (src_rate == target_rate)
                                  ? src_frames
                                  : std::max<size_t>(1, (src_frames * static_cast<size_t>(target_rate)) /
                                                            static_cast<size_t>(src_rate));
    out_stereo.resize(dst_frames * 2);

    auto sample_lr = [&](size_t frame_idx, float& l, float& r) {
        size_t idx = std::min(frame_idx, src_frames - 1) * static_cast<size_t>(src_channels);
        if (src_channels == 1) {
            l = r = static_cast<float>(raw_interleaved[idx]);
        } else {
            l = static_cast<float>(raw_interleaved[idx]);
            r = static_cast<float>(raw_interleaved[idx + 1]);
        }
    };

    int32_t peak = 0;
    for (size_t i = 0; i < dst_frames; ++i) {
        float l = 0.0f, r = 0.0f;
        if (src_rate == target_rate) {
            sample_lr(i, l, r);
        } else {
            double pos = (static_cast<double>(i) * src_rate) / static_cast<double>(target_rate);
            size_t i0 = static_cast<size_t>(pos);
            float frac = static_cast<float>(pos - static_cast<double>(i0));
            float l0 = 0.0f, r0 = 0.0f, l1 = 0.0f, r1 = 0.0f;
            sample_lr(i0, l0, r0);
            sample_lr(i0 + 1, l1, r1);
            l = l0 + (l1 - l0) * frac;
            r = r0 + (r1 - r0) * frac;
        }
        int16_t il = static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(l)), -32768, 32767));
        int16_t ir = static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(r)), -32768, 32767));
        out_stereo[i * 2] = il;
        out_stereo[i * 2 + 1] = ir;
        peak = std::max<int32_t>(peak, std::max(std::abs(il), std::abs(ir)));
    }

    if (peak <= 0) {
        out_stereo.clear();
        return false;
    }

    // Trim encoder / file leading silence so UI and boot sounds match visual timing.
    const int32_t thresh = std::max<int32_t>(32, peak / 40);
    size_t first_active = 0;
    const size_t max_trim = std::min(
        dst_frames > 1 ? dst_frames - 1 : 0,
        static_cast<size_t>(target_rate * std::max(0.0, max_leading_trim_sec)));
    while (first_active < max_trim) {
        int32_t amp = std::max(std::abs(out_stereo[first_active * 2]),
                               std::abs(out_stereo[first_active * 2 + 1]));
        if (amp >= thresh) break;
        ++first_active;
    }
    const size_t preroll = std::min<size_t>(first_active, static_cast<size_t>(target_rate / 500));
    const size_t trim_frames = first_active - preroll;
    if (trim_frames > 0) {
        out_stereo.erase(out_stereo.begin(),
                         out_stereo.begin() + static_cast<std::ptrdiff_t>(trim_frames * 2));
    }

    const size_t final_frames = out_stereo.size() / 2;
    if (final_frames == 0) return false;

    // Gentle normalization (~52% full-scale peak) + 2ms fade-in/fade-out to eliminate pops.
    const float gain = std::clamp(17000.0f / static_cast<float>(peak), 0.5f, 3.0f);
    const size_t fade = std::min(final_frames / 4, static_cast<size_t>(target_rate * 0.002));
    for (size_t i = 0; i < final_frames; ++i) {
        float env = 1.0f;
        if (fade > 0 && i < fade) {
            env = static_cast<float>(i) / static_cast<float>(fade);
        } else if (fade > 0 && i + fade >= final_frames) {
            env = static_cast<float>(final_frames - 1 - i) / static_cast<float>(fade);
        }
        float s = gain * env;
        out_stereo[i * 2] = static_cast<int16_t>(
            std::clamp(static_cast<int>(std::lround(out_stereo[i * 2] * s)), -32768, 32767));
        out_stereo[i * 2 + 1] = static_cast<int16_t>(
            std::clamp(static_cast<int>(std::lround(out_stereo[i * 2 + 1] * s)), -32768, 32767));
    }
    return true;
}

} // namespace

InputAudioSystem::~InputAudioSystem() {
    shutdown_ui_audio();
    shutdown_audio();
    shutdown_controllers();
}

bool InputAudioSystem::init_audio(int sample_rate) {
    shutdown_audio();
    sample_rate_ = sample_rate > 8000 ? sample_rate : 44100;

    SDL_AudioSpec desired{};
    desired.freq = sample_rate_;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 1024;
    desired.callback = nullptr;

    SDL_AudioSpec obtained{};
    audio_dev_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (audio_dev_ == 0) {
        std::fprintf(stderr, "[Audio] Failed to open audio device: %s\n", SDL_GetError());
        return false;
    }

    sample_rate_ = obtained.freq;
    SDL_PauseAudioDevice(audio_dev_, 0);
    return true;
}

void InputAudioSystem::shutdown_audio() {
    if (audio_dev_ != 0) {
        SDL_CloseAudioDevice(audio_dev_);
        audio_dev_ = 0;
    }
}

void InputAudioSystem::clear_audio() {
    if (audio_dev_ != 0) {
        SDL_ClearQueuedAudio(audio_dev_);
    }
}

double InputAudioSystem::queued_audio_ms() const {
    if (audio_dev_ == 0 || sample_rate_ <= 0) return 0.0;
    uint32_t bytes = SDL_GetQueuedAudioSize(audio_dev_);
    double frames = static_cast<double>(bytes) / (2.0 * sizeof(int16_t));
    return (frames * 1000.0) / static_cast<double>(sample_rate_);
}

void InputAudioSystem::push_audio(const int16_t* frames, size_t frame_count, float volume) {
    if (audio_dev_ == 0 || !frames || frame_count == 0) return;

    // Keep latency tight (~95 ms cap) so fighting-game audio never lags behind visuals.
    const uint32_t max_bytes = static_cast<uint32_t>(sample_rate_ * 2 * sizeof(int16_t) * 0.095);
    if (SDL_GetQueuedAudioSize(audio_dev_) > max_bytes) {
        SDL_ClearQueuedAudio(audio_dev_);
    }

    const size_t sample_count = frame_count * 2;
    if (volume >= 0.999f) {
        SDL_QueueAudio(audio_dev_, frames, static_cast<uint32_t>(sample_count * sizeof(int16_t)));
        return;
    }
    if (volume <= 0.001f) {
        return;
    }

    audio_scratch_.resize(sample_count);
    const int32_t scale = static_cast<int32_t>(std::clamp(volume, 0.0f, 1.0f) * 4096.0f);
    for (size_t i = 0; i < sample_count; ++i) {
        int32_t val = (static_cast<int32_t>(frames[i]) * scale) >> 12;
        audio_scratch_[i] = static_cast<int16_t>(std::clamp(val, -32768, 32767));
    }
    SDL_QueueAudio(audio_dev_, audio_scratch_.data(),
                   static_cast<uint32_t>(sample_count * sizeof(int16_t)));
}

void InputAudioSystem::init_controllers() {
    shutdown_controllers();
    int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i) {
        if (SDL_IsGameController(i)) {
            SDL_GameController* gc = SDL_GameControllerOpen(i);
            if (gc) {
                SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc));
                controllers_.push_back({id, gc});
            }
        }
    }
}

void InputAudioSystem::shutdown_controllers() {
    for (auto& c : controllers_) {
        if (c.handle) {
            SDL_GameControllerClose(c.handle);
        }
    }
    controllers_.clear();
}

void InputAudioSystem::handle_controller_event(const SDL_Event& ev) {
    if (ev.type == SDL_CONTROLLERDEVICEADDED) {
        int idx = ev.cdevice.which;
        if (SDL_IsGameController(idx)) {
            SDL_GameController* gc = SDL_GameControllerOpen(idx);
            if (gc) {
                SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc));
                for (const auto& c : controllers_) {
                    if (c.instance_id == id) {
                        SDL_GameControllerClose(gc);
                        return;
                    }
                }
                controllers_.push_back({id, gc});
            }
        }
    } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
        SDL_JoystickID id = ev.cdevice.which;
        for (auto it = controllers_.begin(); it != controllers_.end(); ++it) {
            if (it->instance_id == id) {
                if (it->handle) SDL_GameControllerClose(it->handle);
                controllers_.erase(it);
                break;
            }
        }
    }
}

void SDLCALL InputAudioSystem::ui_audio_callback(void* userdata, Uint8* stream, int len) {
    auto* self = static_cast<InputAudioSystem*>(userdata);
    if (!stream || len <= 0) return;

    std::memset(stream, 0, static_cast<size_t>(len));
    if (!self) return;

    int16_t* out = reinterpret_cast<int16_t*>(stream);
    const size_t total_samples = static_cast<size_t>(len) / sizeof(int16_t);

    for (size_t s = 0; s < total_samples; ++s) {
        int32_t acc = 0;
        for (size_t v = 0; v < kMaxUiVoices; ++v) {
            ActiveVoice& voice = self->ui_voices_[v];
            if (!voice.active) continue;
            const auto& bank = self->ui_sfx_banks_[voice.bank_idx];
            if (voice.pos < bank.size()) {
                acc += static_cast<int32_t>(bank[voice.pos] * voice.gain);
                ++voice.pos;
            }
            if (voice.pos >= bank.size()) {
                voice.active = false;
            }
        }
        out[s] = static_cast<int16_t>(std::clamp(acc, -32768, 32767));
    }
}

bool InputAudioSystem::init_ui_audio(const fs::path& sound_dir, const fs::path& ppsspp_sfx_dir) {
    shutdown_ui_audio();

    fs::path button_file = find_ui_sound_file(sound_dir);
    struct OptionalBank {
        UiSfx kind;
        const char* filename;
    };
    constexpr OptionalBank kOptionalBanks[] = {
        {UiSfx::Confirm, "sfx_confirm.wav"},
        {UiSfx::Back, "sfx_back.wav"},
        {UiSfx::ToggleOn, "sfx_toggle_on.wav"},
        {UiSfx::ToggleOff, "sfx_toggle_off.wav"},
        {UiSfx::Boot, "psp_boot_sound.mp3"},
    };

    auto find_optional = [&](const char* name) -> fs::path {
        std::error_code ec;
        if (!sound_dir.empty()) {
            fs::path p = sound_dir / name;
            if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) return p;
        }
        if (!ppsspp_sfx_dir.empty()) {
            fs::path p = ppsspp_sfx_dir / name;
            if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) return p;
        }
        return {};
    };

    bool any_source = !button_file.empty();
    if (!any_source) {
        for (const auto& entry : kOptionalBanks) {
            if (!find_optional(entry.filename).empty()) {
                any_source = true;
                break;
            }
        }
    }
    if (!any_source) {
        return false;
    }

    SDL_AudioSpec desired{};
    desired.freq = 44100;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 512;
    desired.callback = ui_audio_callback;
    desired.userdata = this;

    SDL_AudioSpec obtained{};
    ui_audio_dev_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (ui_audio_dev_ == 0) {
        std::fprintf(stderr, "[Audio] Failed to open UI audio device: %s\n", SDL_GetError());
        return false;
    }
    ui_sample_rate_ = obtained.freq > 0 ? obtained.freq : 44100;

    bool loaded_any = false;
    if (!button_file.empty()) {
        if (decode_sound_to_stereo_s16(button_file, ui_sample_rate_,
                                       ui_sfx_banks_[static_cast<size_t>(UiSfx::Button)])) {
            loaded_any = true;
        } else {
            std::fprintf(stderr, "[Audio] Failed to decode UI sound: %s\n", button_file.string().c_str());
        }
    }

    for (const auto& entry : kOptionalBanks) {
        fs::path p = find_optional(entry.filename);
        const double max_trim_sec = (entry.kind == UiSfx::Boot) ? 4.0 : 0.06;
        if (!p.empty() && decode_sound_to_stereo_s16(p, ui_sample_rate_,
                                                     ui_sfx_banks_[static_cast<size_t>(entry.kind)],
                                                     max_trim_sec)) {
            loaded_any = true;
        }
    }

    if (!loaded_any) {
        shutdown_ui_audio();
        return false;
    }

    SDL_PauseAudioDevice(ui_audio_dev_, 0);
    return true;
}

void InputAudioSystem::shutdown_ui_audio() {
    if (ui_audio_dev_ != 0) {
        SDL_CloseAudioDevice(ui_audio_dev_);
        ui_audio_dev_ = 0;
    }
    for (auto& v : ui_voices_) {
        v.active = false;
        v.bank_idx = 0;
        v.pos = 0;
    }
    for (auto& bank : ui_sfx_banks_) {
        bank.clear();
    }
}

void InputAudioSystem::play_ui_sound(float volume, UiSfx kind) {
    if (ui_audio_dev_ == 0) return;
    const float clamped = std::clamp(volume, 0.0f, 1.0f);
    if (clamped <= 0.005f) return;

    size_t bank_idx = static_cast<size_t>(kind);
    if (bank_idx >= kUiSfxCount || ui_sfx_banks_[bank_idx].empty()) {
        if (kind == UiSfx::Boot) {
            return;
        }
        bank_idx = static_cast<size_t>(UiSfx::Button);
    }
    if (ui_sfx_banks_[bank_idx].empty()) {
        for (size_t i = 0; i < kUiSfxCount; ++i) {
            if (!ui_sfx_banks_[i].empty()) {
                bank_idx = i;
                break;
            }
        }
        if (ui_sfx_banks_[bank_idx].empty()) return;
    }

    SDL_LockAudioDevice(ui_audio_dev_);
    size_t chosen = 0;
    size_t max_pos = 0;
    for (size_t i = 0; i < kMaxUiVoices; ++i) {
        if (!ui_voices_[i].active) {
            chosen = i;
            break;
        }
        if (ui_voices_[i].pos >= max_pos) {
            max_pos = ui_voices_[i].pos;
            chosen = i;
        }
    }
    ui_voices_[chosen].bank_idx = bank_idx;
    ui_voices_[chosen].pos = 0;
    ui_voices_[chosen].gain = clamped;
    ui_voices_[chosen].active = true;
    SDL_UnlockAudioDevice(ui_audio_dev_);
}

std::string InputAudioSystem::primary_controller_name() const {
    if (controllers_.empty() || !controllers_[0].handle) return "None";
    const char* name = SDL_GameControllerName(controllers_[0].handle);
    return name ? name : "Gamepad";
}

std::vector<SDL_GameController*> InputAudioSystem::controller_handles() const {
    std::vector<SDL_GameController*> out;
    out.reserve(controllers_.size());
    for (const auto& c : controllers_) {
        if (c.handle) out.push_back(c.handle);
    }
    return out;
}

void InputAudioSystem::poll_input(bool suppress_input, uint16_t& joypad_mask,
                                  int16_t& lx, int16_t& ly, int16_t& rx, int16_t& ry) const {
    joypad_mask = 0;
    lx = 0;
    ly = 0;
    rx = 0;
    ry = 0;

    if (suppress_input) return;

    auto set_btn = [&joypad_mask](unsigned retro_id) {
        joypad_mask |= static_cast<uint16_t>(1u << retro_id);
    };

    const uint8_t* keys = SDL_GetKeyboardState(nullptr);
    if (keys) {
        if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) set_btn(RETRO_DEVICE_ID_JOYPAD_UP);
        if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]) set_btn(RETRO_DEVICE_ID_JOYPAD_DOWN);
        if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]) set_btn(RETRO_DEVICE_ID_JOYPAD_LEFT);
        if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) set_btn(RETRO_DEVICE_ID_JOYPAD_RIGHT);

        // Dual layout: WASD + UIJKOL (arcade/hitbox) and Arrows + ZXCVQE
        if (keys[SDL_SCANCODE_U] || keys[SDL_SCANCODE_Z]) set_btn(RETRO_DEVICE_ID_JOYPAD_Y);      // Square (P)
        if (keys[SDL_SCANCODE_I] || keys[SDL_SCANCODE_X]) set_btn(RETRO_DEVICE_ID_JOYPAD_X);      // Triangle (S)
        if (keys[SDL_SCANCODE_J] || keys[SDL_SCANCODE_C]) set_btn(RETRO_DEVICE_ID_JOYPAD_B);      // Cross (K)
        if (keys[SDL_SCANCODE_K] || keys[SDL_SCANCODE_V]) set_btn(RETRO_DEVICE_ID_JOYPAD_A);      // Circle (HS)
        if (keys[SDL_SCANCODE_O] || keys[SDL_SCANCODE_Q]) set_btn(RETRO_DEVICE_ID_JOYPAD_L);      // L (Dust)
        if (keys[SDL_SCANCODE_L] || keys[SDL_SCANCODE_E]) set_btn(RETRO_DEVICE_ID_JOYPAD_R);      // R (Taunt/Macro)

        if (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER]) set_btn(RETRO_DEVICE_ID_JOYPAD_START);
        if (keys[SDL_SCANCODE_RSHIFT] || keys[SDL_SCANCODE_BACKSPACE]) set_btn(RETRO_DEVICE_ID_JOYPAD_SELECT);
    }

    for (const auto& c : controllers_) {
        SDL_GameController* gc = c.handle;
        if (!gc) continue;

        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_UP)) set_btn(RETRO_DEVICE_ID_JOYPAD_UP);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) set_btn(RETRO_DEVICE_ID_JOYPAD_DOWN);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) set_btn(RETRO_DEVICE_ID_JOYPAD_LEFT);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) set_btn(RETRO_DEVICE_ID_JOYPAD_RIGHT);

        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A)) set_btn(RETRO_DEVICE_ID_JOYPAD_B);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B)) set_btn(RETRO_DEVICE_ID_JOYPAD_A);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_X)) set_btn(RETRO_DEVICE_ID_JOYPAD_Y);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_Y)) set_btn(RETRO_DEVICE_ID_JOYPAD_X);

        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) set_btn(RETRO_DEVICE_ID_JOYPAD_L);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) set_btn(RETRO_DEVICE_ID_JOYPAD_R);
        if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) set_btn(RETRO_DEVICE_ID_JOYPAD_L);
        if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) set_btn(RETRO_DEVICE_ID_JOYPAD_R);

        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START)) set_btn(RETRO_DEVICE_ID_JOYPAD_START);
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_BACK)) set_btn(RETRO_DEVICE_ID_JOYPAD_SELECT);

        constexpr int16_t kDeadzone = 4500;
        int16_t ax = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
        int16_t ay = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
        if (std::abs(ax) > kDeadzone) lx = ax;
        if (std::abs(ay) > kDeadzone) ly = ay;
    }
}
