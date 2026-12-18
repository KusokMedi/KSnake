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

    void play(SoundId id);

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
        // Случайный pitch в пределах ±6% (~полутон) делает повторы живее.
        float pitch = 1.0f;
    };

    static void sdl_callback(void* userdata, Uint8* stream, int len);
    void mix(Uint8* stream, int len);
    bool load_sound(Sound& sound, const std::string& file, std::string& error);
    uint32_t next_random();

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioSpec have_{};
    Sound sounds_[static_cast<int>(SoundId::Count)];
    Voice voices_[kMaxVoices];
    uint32_t rng_state_ = 0x9E3779B9u;
    int loaded_count_ = 0;
    bool audio_subsystem_ = false;
    LogFn log_;
};

}  // namespace ks
