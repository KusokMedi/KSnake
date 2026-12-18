#pragma once

#include <SDL.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ks {

// Звуковые эффекты игры. Порядок совпадает с таблицей файлов в audio.cpp.
enum class SoundId {
    Eat,
    GameOver,
    Win,
    MenuMove,
    MenuSelect,
    Start,
    Pause,
    Resume,
    Restart,
    NewRecord,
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

    // delay_ms задерживает старт, чтобы отдельный звук рекорда не наложился на
    // джингл окончания партии.
    void play(SoundId id, uint32_t delay_ms = 0);

private:
    static constexpr int kMaxVoices = 12;

    struct Sound {
        // Межкадровый PCM уже в формате открытого устройства.
        std::vector<int16_t> pcm;
    };

    struct Voice {
        bool active = false;
        const Sound* sound = nullptr;
        size_t frame = 0;
        uint64_t start_frame = 0;
    };

    static void sdl_callback(void* userdata, Uint8* stream, int len);
    void mix(Uint8* stream, int len);
    bool load_sound(Sound& sound, const std::string& file, std::string& error);

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioSpec have_{};
    Sound sounds_[static_cast<int>(SoundId::Count)];
    Voice voices_[kMaxVoices];
    uint64_t played_frames_ = 0;
    int loaded_count_ = 0;
    bool audio_subsystem_ = false;
    LogFn log_;
};

}  // namespace ks
