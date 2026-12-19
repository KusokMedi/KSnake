#pragma once

#include <SDL.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ks {

// Звуковые эффекты интерфейса. Порядок совпадает с таблицей файлов в audio.cpp.
enum class SoundId {
    Hover,
    Click,
    Release,
    Count,
};

// Смешивает короткие WAV-эффекты через встроенный SDL2 audio: звук открывается
// отдельно от видео, поэтому отсутствие аудиоустройства не мешает запуску игры.
class Audio {
public:
    // Сообщения в лог отладки (--debug), который ведёт main.
    using LogFn = std::function<void(const std::string&)>;

    Audio() = default;
    ~Audio();

    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    // false — устройство не открылось или не загрузился ни один звук; play()
    // после этого безопасно ничего не делает.
    bool init(LogFn log = {});
    // Закрывает устройство; вызывать до SDL_Quit.
    void shutdown();

    bool available() const { return device_ != 0; }
    int loaded_count() const { return loaded_count_; }
    uint32_t duration_ms(SoundId id) const;

    // Громкость 0..100%, mute и случайная вариация Pitch 0..15%.
    void set_volume(int percent);
    void set_muted(bool muted);
    void set_pitch_enabled(bool enabled);
    void set_pitch_percent(int percent);
    void set_ui_sounds_enabled(bool enabled);
    int volume_percent() const { return volume_percent_; }
    bool muted() const { return muted_; }
    bool pitch_enabled() const { return pitch_enabled_; }
    int pitch_percent() const { return pitch_percent_; }
    bool ui_sounds_enabled() const { return ui_sounds_enabled_; }

    // replace_same: отключить уже играющие голоса этого же звука (для превью).
    // pitch_mul/gain_mul позволяют переиспользовать звук для "отжатия" и т.п.
    // force=true позволяет проигрывать UI-звук даже при выключенных click sounds
    // (например, превью громкости/питча в настройках).
    // Возвращает true, если звук реально был поставлен на воспроизведение.
    bool play(SoundId id, bool replace_same = false, float pitch_mul = 1.0f,
              float gain_mul = 1.0f, bool force = false);

private:
    static constexpr int kMaxVoices = 64;

    struct Sound {
        // PCM уже в формате открытого устройства.
        std::vector<int16_t> pcm;
    };

    struct Voice {
        bool active = false;
        const Sound* sound = nullptr;
        // Позиция чтения в исходных кадрах (дробная — из-за изменения pitch).
        double frame = 0.0;
        // Каждый следующий наложившийся звук того же типа запускается тише
        // (множитель 0.5), чтобы быстрые наведения не перегружали микшер.
        float gain = 1.0f;
        // Случайный pitch в пределах настроенного разброса (по умолчанию ±6%).
        float pitch = 1.0f;
    };

    static void sdl_callback(void* userdata, Uint8* stream, int len);
    void mix(Uint8* stream, int len);
    bool load_sound(Sound& sound, const std::string& file, std::string& error);
    uint32_t next_random();
    void update_master_gain();

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioSpec have_{};
    Sound sounds_[static_cast<int>(SoundId::Count)];
    Voice voices_[kMaxVoices];
    uint32_t rng_state_ = 0x9E3779B9u;
    int volume_percent_ = 100;
    bool muted_ = false;
    bool pitch_enabled_ = true;
    int pitch_percent_ = 6;
    bool ui_sounds_enabled_ = true;
    float master_gain_ = 1.0f;
    int loaded_count_ = 0;
    bool audio_subsystem_ = false;
    LogFn log_;
};

}  // namespace ks
