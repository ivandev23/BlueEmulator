#pragma once

#include <SDL2/SDL.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

/**
 * @brief Tipos de efectos de sonido de interfaz disponibles.
 */
enum class UiSfx {
    Button = 0,
    Confirm,
    Back,
    ToggleOn,
    ToggleOff,
    Boot,
};

/**
 * @brief Subsistema SDL2 encargado de la cola de audio del juego, SFX de interfaz y mandos.
 *
 * Limita la cola de audio PCM estéreo a ~95 ms en `push_audio` para mantener sincronización baja
 * de latencia en juegos de lucha, además de mezclar hasta `8` voces simultáneas para sonidos de UI.
 */
class InputAudioSystem {
public:
    InputAudioSystem() = default;
    ~InputAudioSystem();

    InputAudioSystem(const InputAudioSystem&) = delete;
    InputAudioSystem& operator=(const InputAudioSystem&) = delete;

    /** @brief Abre el dispositivo de audio SDL2 para el emulador a la frecuencia `sample_rate`. */
    bool init_audio(int sample_rate);
    /** @brief Cierra la cola de audio del juego cuando se descarga la ISO o se cierra la aplicación. */
    void shutdown_audio();
    /** @brief Encola muestras PCM `int16_t` estéreo aplicando volumen por aritmética fija y tope de ~95 ms. */
    void push_audio(const int16_t* frames, size_t frame_count, float volume);
    /** @brief Vacía instantáneamente la cola de audio (usado al pausar o abrir el menú superpuesto). */
    void clear_audio();
    /** @brief Devuelve los milisegundos de audio actualmente encolados en el dispositivo SDL2. */
    double queued_audio_ms() const;

    /** @brief Carga el sonido principal de botones y los SFX adicionales de PPSSPP (`sfx_*.wav`). */
    bool init_ui_audio(const std::filesystem::path& sound_dir,
                       const std::filesystem::path& ppsspp_sfx_dir = {});
    /** @brief Detiene y libera el dispositivo de audio dedicado a efectos de interfaz. */
    void shutdown_ui_audio();
    /** @brief Dispara una voz superpuesta del sonido UI indicado con ganancia `volume`. */
    void play_ui_sound(float volume = 1.0f, UiSfx kind = UiSfx::Button);

    /** @brief Enumera y abre los mandos SDL_GameController conectados al iniciar. */
    void init_controllers();
    /** @brief Cierra todos los mandos SDL_GameController abiertos. */
    void shutdown_controllers();
    /** @brief Procesa eventos *hotplug* `SDL_CONTROLLERDEVICEADDED` / `SDL_CONTROLLERDEVICEREMOVED`. */
    void handle_controller_event(const SDL_Event& ev);
    /** @brief Construye la máscara RetroPad de 16 bits y ejes analógicos combinando teclado y mandos. */
    void poll_input(bool suppress_input, uint16_t& joypad_mask,
                    int16_t& lx, int16_t& ly, int16_t& rx, int16_t& ry) const;

    /** @brief Número de mandos activos detectados actualmente. */
    int connected_controllers() const { return static_cast<int>(controllers_.size()); }
    /** @brief Nombre legible del primer mando conectado, o `"None"` si no hay ninguno. */
    std::string primary_controller_name() const;
    /** @brief Vector de punteros `SDL_GameController*` activos (sincronizado con Dear ImGui). */
    std::vector<SDL_GameController*> controller_handles() const;

private:
    struct ActiveVoice {
        size_t bank_idx = 0;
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
    static constexpr size_t kUiSfxCount = 6;
    std::array<std::vector<int16_t>, kUiSfxCount> ui_sfx_banks_;
    static constexpr size_t kMaxUiVoices = 8;
    ActiveVoice ui_voices_[kMaxUiVoices]{};

    struct ControllerEntry {
        SDL_JoystickID instance_id;
        SDL_GameController* handle;
    };
    std::vector<ControllerEntry> controllers_;
};
