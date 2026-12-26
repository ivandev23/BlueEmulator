#pragma once

#include <SDL2/SDL.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class InputAudioSystem {
public:
    InputAudioSystem() = default;
    ~InputAudioSystem();

    InputAudioSystem(const InputAudioSystem&) = delete;
    InputAudioSystem& operator=(const InputAudioSystem&) = delete;

    bool init_audio(int sample_rate);
    void shutdown_audio();
    void push_audio(const int16_t* frames, size_t frame_count, float volume);
    void clear_audio();
    double queued_audio_ms() const;

    bool init_ui_audio(const std::filesystem::path& sound_dir);
    void shutdown_ui_audio();
    void play_ui_sound(float volume = 1.0f);

    void init_controllers();
    void shutdown_controllers();
    void handle_controller_event(const SDL_Event& ev);
    void poll_input(bool suppress_input, uint16_t& joypad_mask,
                    int16_t& lx, int16_t& ly, int16_t& rx, int16_t& ry) const;

    int connected_controllers() const { return static_cast<int>(controllers_.size()); }
    std::string primary_controller_name() const;
    std::vector<SDL_GameController*> controller_handles() const;

private:
    struct ActiveVoice {
        size_t pos = 0;
        float gain = 1.0f;
        bool active = false;
    };

    static void SDLCALL ui_audio_callback(void* userdata, Uint8* stream, int len);

    SDL_AudioDeviceID audio_dev_ = 0;
    int sample_rate_ = 44100;
    std::vector<int16_t> audio_scratch_;

    SDL_AudioDeviceID ui_audio_dev_ = 0;
    int ui_sample_rate_ = 44100;
    std::vector<int16_t> ui_sfx_stereo_;
    static constexpr size_t kMaxUiVoices = 8;
    ActiveVoice ui_voices_[kMaxUiVoices]{};

    struct ControllerEntry {
        SDL_JoystickID instance_id;
        SDL_GameController* handle;
    };
    std::vector<ControllerEntry> controllers_;
};
