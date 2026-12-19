#include "audio.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace ks {
namespace {

// Порядок обязан совпадать с enum class SoundId.
constexpr const char* SOUND_FILES[] = {
    "hover.wav",
    "click.wav",
    "click.wav", // Release: тот же ассет, но играется с другим pitch/gain
};
static_assert(sizeof(SOUND_FILES) / sizeof(SOUND_FILES[0]) ==
                  static_cast<size_t>(SoundId::Count),
              "SOUND_FILES must match SoundId");

std::string find_asset(const char* rel) {
    if (FILE* f = std::fopen(rel, "rb")) {
        std::fclose(f);
        return rel;
    }
    if (char* base = SDL_GetBasePath()) {
        std::string cand = std::string(base) + rel;
        SDL_free(base);
        if (FILE* f = std::fopen(cand.c_str(), "rb")) {
            std::fclose(f);
            return cand;
        }
    }
    return rel;
}

}  // namespace

Audio::~Audio() { shutdown(); }

bool Audio::init(LogFn log) {
    log_ = std::move(log);
    shutdown();
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        if (log_) log_("AUDIO unavailable: " + std::string(SDL_GetError()));
        return false;
    }
    audio_subsystem_ = true;

    SDL_AudioSpec want{};
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = &Audio::sdl_callback;
    want.userdata = this;
    device_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have_,
                                  SDL_AUDIO_ALLOW_FREQUENCY_CHANGE |
                                      SDL_AUDIO_ALLOW_CHANNELS_CHANGE);
    if (device_ == 0) {
        if (log_) log_("AUDIO device failed: " + std::string(SDL_GetError()));
        shutdown();
        return false;
    }
    if (have_.format != AUDIO_S16SYS || have_.channels < 1 || have_.freq < 1) {
        if (log_) log_("AUDIO unsupported format");
        shutdown();
        return false;
    }

    loaded_count_ = 0;
    master_gain_ = muted_ ? 0.0f : static_cast<float>(volume_percent_) / 100.0f;
    rng_state_ = static_cast<uint32_t>(SDL_GetPerformanceCounter()) | 1u;
    for (Voice& v : voices_) v = Voice{};
    for (int i = 0; i < static_cast<int>(SoundId::Count); ++i) {
        std::string rel = std::string("assets/sounds/") + SOUND_FILES[i];
        std::string path = find_asset(rel.c_str());
        std::string error;
        if (!load_sound(sounds_[i], path, error)) {
            if (log_) log_("AUDIO load failed path=" + path + " error=" + error);
            continue;
        }
        ++loaded_count_;
    }

    SDL_PauseAudioDevice(device_, 0);
    if (log_) {
        log_("AUDIO device freq=" + std::to_string(have_.freq) +
             " channels=" + std::to_string(have_.channels) +
             " sounds=" + std::to_string(loaded_count_) + "/" +
             std::to_string(static_cast<int>(SoundId::Count)));
    }
    if (loaded_count_ == 0) {
        shutdown();
        return false;
    }
    return true;
}

void Audio::shutdown() {
    if (device_ != 0) {
        SDL_CloseAudioDevice(device_);
        device_ = 0;
    }
    for (Sound& s : sounds_) s.pcm.clear();
    for (Voice& v : voices_) v = Voice{};
    loaded_count_ = 0;
    have_ = SDL_AudioSpec{};
    if (audio_subsystem_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_subsystem_ = false;
    }
}

uint32_t Audio::duration_ms(SoundId id) const {
    const int index = static_cast<int>(id);
    if (index < 0 || index >= static_cast<int>(SoundId::Count) || !available() ||
        have_.freq < 1 || have_.channels < 1) {
        return 0;
    }
    const size_t frames = sounds_[index].pcm.size() / static_cast<size_t>(have_.channels);
    return static_cast<uint32_t>(frames * 1000ULL / static_cast<uint64_t>(have_.freq));
}

void Audio::sdl_callback(void* userdata, Uint8* stream, int len) {
    static_cast<Audio*>(userdata)->mix(stream, len);
}

uint32_t Audio::next_random() {
    // xorshift32: дёшево и без дополнительных зависимостей.
    uint32_t x = rng_state_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state_ = x;
    return x;
}

void Audio::update_master_gain() {
    const float gain = muted_ ? 0.0f : static_cast<float>(volume_percent_) / 100.0f;
    if (device_ != 0) SDL_LockAudioDevice(device_);
    master_gain_ = gain;
    if (device_ != 0) SDL_UnlockAudioDevice(device_);
}

void Audio::set_volume(int percent) {
    volume_percent_ = std::max(0, std::min(100, percent));
    update_master_gain();
}

void Audio::set_muted(bool muted) {
    muted_ = muted;
    update_master_gain();
}

void Audio::set_pitch_enabled(bool enabled) {
    if (device_ != 0) SDL_LockAudioDevice(device_);
    pitch_enabled_ = enabled;
    if (device_ != 0) SDL_UnlockAudioDevice(device_);
}

void Audio::set_pitch_percent(int percent) {
    const int clamped = std::max(0, std::min(15, percent));
    if (device_ != 0) SDL_LockAudioDevice(device_);
    pitch_percent_ = clamped;
    if (device_ != 0) SDL_UnlockAudioDevice(device_);
}

void Audio::set_ui_sounds_enabled(bool enabled) {
    if (device_ != 0) SDL_LockAudioDevice(device_);
    ui_sounds_enabled_ = enabled;
    if (device_ != 0) SDL_UnlockAudioDevice(device_);
}

bool Audio::load_sound(Sound& sound, const std::string& file, std::string& error) {
    SDL_AudioSpec spec{};
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (SDL_LoadWAV(file.c_str(), &spec, &buf, &len) == nullptr || buf == nullptr) {
        error = SDL_GetError();
        return false;
    }
    if (len == 0) {
        SDL_FreeWAV(buf);
        error = "empty WAV";
        return false;
    }

    SDL_AudioCVT cvt{};
    const int needed = SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq,
                                         have_.format, have_.channels, have_.freq);
    if (needed < 0) {
        SDL_FreeWAV(buf);
        error = SDL_GetError();
        return false;
    }

    const Uint8* data = buf;
    Uint32 data_len = len;
    if (needed == 1) {
        cvt.len = len;
        cvt.buf = static_cast<Uint8*>(SDL_malloc(static_cast<size_t>(len) * cvt.len_mult));
        if (!cvt.buf) {
            SDL_FreeWAV(buf);
            error = "out of memory";
            return false;
        }
        std::memcpy(cvt.buf, buf, len);
        SDL_ConvertAudio(&cvt);
        data = cvt.buf;
        data_len = static_cast<Uint32>(cvt.len_cvt);
    }

    const bool aligned = (data_len % sizeof(int16_t)) == 0;
    if (!aligned || data_len == 0) {
        if (needed == 1) SDL_free(cvt.buf);
        SDL_FreeWAV(buf);
        error = "invalid converted length";
        return false;
    }
    sound.pcm.resize(data_len / sizeof(int16_t));
    std::memcpy(sound.pcm.data(), data, data_len);
    if (needed == 1) SDL_free(cvt.buf);
    SDL_FreeWAV(buf);
    return true;
}

bool Audio::play(SoundId id, bool replace_same, float pitch_mul, float gain_mul, bool force) {
    const int index = static_cast<int>(id);
    if (device_ == 0 || index < 0 || index >= static_cast<int>(SoundId::Count) ||
        sounds_[index].pcm.empty()) {
        return false;
    }
    if (!force && !ui_sounds_enabled_ &&
        (id == SoundId::Click || id == SoundId::Release)) {
        return false;
    }

    SDL_LockAudioDevice(device_);
    if (replace_same) {
        // Превью заменяет предыдущий такой же звук, чтобы не накапливать хвосты.
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[i].active && voices_[i].sound == &sounds_[index]) {
                voices_[i].active = false;
            }
        }
    }
    int slot = -1;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (!voices_[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        // Все голоса заняты: забираем тот, которому осталось меньше всего.
        size_t best_remaining = std::numeric_limits<size_t>::max();
        const size_t channels = static_cast<size_t>(have_.channels);
        for (int i = 0; i < kMaxVoices; ++i) {
            const size_t total = voices_[i].sound->pcm.size() / channels;
            const size_t remaining =
                voices_[i].frame < static_cast<double>(total)
                    ? total - static_cast<size_t>(voices_[i].frame)
                    : 0;
            if (remaining < best_remaining) {
                best_remaining = remaining;
                slot = i;
            }
        }
    }
    Voice& voice = voices_[slot];
    float gain = 1.0f;
    if (!replace_same) {
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[i].active && voices_[i].sound == &sounds_[index]) {
                gain *= 0.5f;
            }
        }
    }
    const float unit = static_cast<float>(next_random() & 0xFFFFFFu) /
                       static_cast<float>(0x1000000u);
    const float variation =
        pitch_enabled_ ? static_cast<float>(pitch_percent_) / 100.0f : 0.0f;
    voice.active = true;
    voice.sound = &sounds_[index];
    voice.frame = 0.0;
    voice.gain = gain * gain_mul;
    voice.pitch = (1.0f + (unit * 2.0f - 1.0f) * variation) * pitch_mul;
    SDL_UnlockAudioDevice(device_);
    return true;
}

void Audio::mix(Uint8* stream, int len) {
    std::memset(stream, 0, static_cast<size_t>(len));
    int16_t* out = reinterpret_cast<int16_t*>(stream);
    const size_t channels = static_cast<size_t>(have_.channels);
    const size_t frames = static_cast<size_t>(len) / (sizeof(int16_t) * channels);
    if (frames == 0) return;

    for (int v = 0; v < kMaxVoices; ++v) {
        Voice& voice = voices_[v];
        if (!voice.active || !voice.sound) continue;
        const size_t total_frames = voice.sound->pcm.size() / channels;
        for (size_t f = 0; f < frames; ++f) {
            const size_t i0 = static_cast<size_t>(voice.frame);
            if (i0 >= total_frames) {
                voice.active = false;
                break;
            }
            const size_t i1 = i0 + 1 < total_frames ? i0 + 1 : i0;
            // При выходе за последний кадр подмешиваем тишину — плавное затухание.
            const bool has_next = i0 + 1 < total_frames;
            const float frac =
                static_cast<float>(voice.frame - static_cast<double>(i0));
            for (size_t c = 0; c < channels; ++c) {
                const float s0 =
                    static_cast<float>(voice.sound->pcm[i0 * channels + c]);
                const float s1 = has_next
                                     ? static_cast<float>(
                                           voice.sound->pcm[i1 * channels + c])
                                     : 0.0f;
                const float sample = s0 + (s1 - s0) * frac;
                const int32_t add = static_cast<int32_t>(
                    std::lround(sample * voice.gain * master_gain_));
                const int32_t mixed = static_cast<int32_t>(out[f * channels + c]) + add;
                const int32_t clamped =
                    mixed < -32768 ? -32768 : (mixed > 32767 ? 32767 : mixed);
                out[f * channels + c] = static_cast<int16_t>(clamped);
            }
            voice.frame += static_cast<double>(voice.pitch);
        }
        if (voice.frame >= static_cast<double>(total_frames)) voice.active = false;
    }
}

}  // namespace ks
