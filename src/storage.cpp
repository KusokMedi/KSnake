#include "storage.h"

#include <SDL.h>
#include <nlohmann/json.hpp>

#include <cerrno>
#include <cstdio>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "util.h"

namespace ks {

using json = nlohmann::json;

namespace {

// Заведомо больше любого настоящего scores.json (там один счёт и подпись).
// Ограничение не даёт гигантскому файлу съесть память: он считается повреждённым.
constexpr size_t kMaxScoreFileBytes = 64 * 1024;

#ifdef _WIN32
// Пути приходят в UTF-8 (SDL_GetPrefPath), поэтому на Windows их нужно
// переводить в UTF-16: узкий access на не-ASCII путях не работает.
int path_access(const std::string& p, int mode) {
    return _waccess(utf8_to_wide(p).c_str(), mode);
}
#else
int path_access(const std::string& p, int mode) {
    return ::access(p.c_str(), mode);
}
#endif

// Межпроцессная блокировка вокруг чтения-изменения-записи scores.json.
// Блокируется отдельный стабильный файл scores.json.lock, а не сам scores.json:
// на POSIX rename() подменяет inode, и flock на старом файле уже ничего не
// защищает. Lock-файл не удаляется: удаление открыло бы гонку, когда новый
// процесс создаёт второй файл с тем же именем и блокировки не пересекаются.
class ScoreLock {
public:
    ScoreLock(const std::string& path, bool exclusive) {
#ifdef _WIN32
        const std::string lock_path = path + ".lock";
        handle_ = CreateFileW(utf8_to_wide(lock_path).c_str(), GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) {
            handle_ = nullptr;
            return;
        }
        OVERLAPPED ov{};
        const DWORD flags = exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0;
        if (!LockFileEx(handle_, flags, 0, 1, 0, &ov)) {
            CloseHandle(handle_);
            handle_ = nullptr;
        }
#else
        const std::string lock_path = path + ".lock";
        fd_ = ::open(lock_path.c_str(), O_RDWR | O_CREAT, 0644);
        if (fd_ < 0) return;
        const int op = exclusive ? LOCK_EX : LOCK_SH;
        while (::flock(fd_, op) != 0) {
            if (errno == EINTR) continue;
            ::close(fd_);
            fd_ = -1;
            break;
        }
#endif
    }

    ~ScoreLock() {
#ifdef _WIN32
        if (handle_) {
            OVERLAPPED ov{};
            UnlockFileEx(handle_, 0, 1, 0, &ov);
            CloseHandle(handle_);
        }
#else
        if (fd_ >= 0) ::close(fd_);  // close снимает flock
#endif
    }

    ScoreLock(const ScoreLock&) = delete;
    ScoreLock& operator=(const ScoreLock&) = delete;

    bool held() const {
#ifdef _WIN32
        return handle_ != nullptr;
#else
        return fd_ >= 0;
#endif
    }

private:
#ifdef _WIN32
    HANDLE handle_ = nullptr;
#else
    int fd_ = -1;
#endif
};

// Чтение файла с различением отсутствия, ошибки ввода-вывода и превышения
// разумного размера. Пути UTF-8: на Windows открываем через _wopen.
ScoreLoadResult read_score_bytes(const std::string& path, std::string& out) {
    out.clear();
#ifdef _WIN32
    const int fd = _wopen(utf8_to_wide(path).c_str(), _O_RDONLY | _O_BINARY);
    if (fd < 0) {
        return {errno == ENOENT ? ScoreLoadStatus::Missing : ScoreLoadStatus::IoError, 0};
    }
    char buf[4096];
    bool io_error = false;
    bool too_big = false;
    for (;;) {
        const int n = _read(fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR) continue;
            io_error = true;
            break;
        }
        if (n == 0) break;
        if (out.size() + static_cast<size_t>(n) > kMaxScoreFileBytes) {
            too_big = true;
            break;
        }
        out.append(buf, static_cast<size_t>(n));
    }
    _close(fd);
#else
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        return {errno == ENOENT ? ScoreLoadStatus::Missing : ScoreLoadStatus::IoError, 0};
    }
    char buf[4096];
    bool io_error = false;
    bool too_big = false;
    for (;;) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR) continue;
            io_error = true;
            break;
        }
        if (n == 0) break;
        if (out.size() + static_cast<size_t>(n) > kMaxScoreFileBytes) {
            too_big = true;
            break;
        }
        out.append(buf, static_cast<size_t>(n));
    }
    ::close(fd);
#endif
    if (io_error) return {ScoreLoadStatus::IoError, 0};
    if (too_big) return {ScoreLoadStatus::Corrupt, 0};
    return {ScoreLoadStatus::Ok, 0};
}

ScoreLoadResult parse_score_body(const std::string& body) {
    json j;
    try {
        j = json::parse(body);
    } catch (...) {
        return {ScoreLoadStatus::Corrupt, 0};
    }
    if (!j.is_object()) return {ScoreLoadStatus::Corrupt, 0};
    try {
        auto it = j.find("sign");
        if (it == j.end() || !it->is_number_unsigned()) return {ScoreLoadStatus::Corrupt, 0};
        json payload = j;
        payload.erase("sign");
        if (fnv1a(payload.dump()) != it->get<uint32_t>()) return {ScoreLoadStatus::Corrupt, 0};
        if (!j.contains("best_score") || !j["best_score"].is_number_integer()) {
            return {ScoreLoadStatus::Corrupt, 0};
        }
        int v = j["best_score"].get<int>();
        if (v <= 0) return {ScoreLoadStatus::Corrupt, 0};
        return {ScoreLoadStatus::Ok, v};
    } catch (...) {
        // Подпись или счёт могут быть числом вне диапазона целевого типа.
        // Повреждённый пользовательский файл не должен завершать игру.
        return {ScoreLoadStatus::Corrupt, 0};
    }
}

// Чтение без взятия блокировки: вызывается либо под уже взятой ScoreLock,
// либо как безопасный fallback, когда lock-файл создать нельзя.
ScoreLoadResult read_score_unlocked(const std::string& path) {
    std::string body;
    ScoreLoadResult raw = read_score_bytes(path, body);
    if (raw.status != ScoreLoadStatus::Ok) return raw;
    // Новый формат: обфусцированный контейнер.
    std::string plain;
    if (decode_blob(body, "scores", plain)) {
        return parse_score_body(plain);
    }
    // Совместимость со старыми версиями (1.0-1.1.3): plain JSON scores.json.
    return parse_score_body(body);
}

// Запись с fsync до rename: иначе после атомарного rename на диск может лечь
// пустой файл, если система выключилась сразу после игры.
bool write_file_synced(const std::string& path, const std::string& body) {
#ifdef _WIN32
    FILE* f = _wfopen(utf8_to_wide(path).c_str(), L"wb");
    if (!f) return false;
    bool ok = std::fwrite(body.data(), 1, body.size(), f) == body.size();
    if (std::fflush(f) != 0) ok = false;
    if (ok && _commit(_fileno(f)) != 0) ok = false;
    if (std::fclose(f) != 0) ok = false;
    return ok;
#else
    int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    bool ok = true;
    size_t off = 0;
    while (off < body.size()) {
        ssize_t n = ::write(fd, body.data() + off, body.size() - off);
        if (n <= 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        off += static_cast<size_t>(n);
    }
    if (ok && ::fsync(fd) != 0) ok = false;
    if (::close(fd) != 0) ok = false;
    return ok;
#endif
}

// std::rename на Windows не перезаписывает существующий файл, поэтому там
// отдельный вызов с MOVEFILE_REPLACE_EXISTING.
bool replace_file(const std::string& tmp, const std::string& path) {
#ifdef _WIN32
    return MoveFileExW(utf8_to_wide(tmp).c_str(), utf8_to_wide(path).c_str(),
                       MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return std::rename(tmp.c_str(), path.c_str()) == 0;
#endif
}

}  // namespace

std::string user_pref_dir() {
    char* p = SDL_GetPrefPath("KSnake", "KSnake");
    if (!p) return std::string(".");
    std::string dir(p);
    SDL_free(p);
    return dir;
}

ScoreLoadResult load_best_score_ex(const std::string& path) {
    ScoreLock lock(path, false);
    return read_score_unlocked(path);
}

int load_best_score(const std::string& path) {
    ScoreLoadResult r = load_best_score_ex(path);
    return r.status == ScoreLoadStatus::Ok ? r.score : 0;
}

const char* score_load_status_name(ScoreLoadStatus status) {
    switch (status) {
        case ScoreLoadStatus::Ok: return "ok";
        case ScoreLoadStatus::Missing: return "missing";
        case ScoreLoadStatus::IoError: return "io_error";
        case ScoreLoadStatus::Corrupt: return "corrupt";
    }
    return "unknown";
}

SaveScoreResult save_best_score(const std::string& path, int score) {
    SaveScoreResult res;
    const int target = score > 0 ? score : 0;

    ScoreLock lock(path, true);
    if (!lock.held()) {
        // Заблокировать не удалось (например, каталог только для чтения). Если
        // на диске уже лежит не меньший рекорд, запись и не нужна — это можно
        // подтвердить и без блокировки.
        ScoreLoadResult cur = read_score_unlocked(path);
        if (cur.status == ScoreLoadStatus::Ok && cur.score >= target && target > 0) {
            res.confirmed = true;
            res.best = cur.score;
        }
        return res;
    }

    ScoreLoadResult cur = read_score_unlocked(path);
    if (cur.status == ScoreLoadStatus::IoError) {
        // Что лежит на диске — неизвестно; затирать его нельзя.
        return res;
    }
    const int disk_best = cur.status == ScoreLoadStatus::Ok ? cur.score : 0;

    // Неположительный счёт рекордом не является и файл не создаёт.
    if (target <= 0) {
        res.confirmed = true;
        res.best = disk_best;
        return res;
    }
    // Рекорд на диске уже не меньше: перезапись не нужна.
    if (target <= disk_best) {
        res.confirmed = true;
        res.best = disk_best;
        return res;
    }

    json j;
    j["best_score"] = target;
    std::string body = j.dump();
    j["sign"] = fnv1a(body);
    // Внутри контейнера хранится подписанный JSON (совместимый по смыслу),
    // а снаружи — обфусцированный blob (нечитаемый в блокноте).
    body = encode_blob(j.dump(), "scores");

    const std::string tmp = path + ".tmp";
    // Файл, помеченный игроком read-only, не трогаем. rename() на POSIX
    // перезаписывает цель независимо от её прав — важны только права на каталог,
    // — поэтому флаг проверяем сами, иначе атомарность тихо сломала бы его.
    if (path_access(path, F_OK) == 0 && path_access(path, W_OK) != 0) return res;
    if (!write_file_synced(tmp, body) || !replace_file(tmp, path)) {
        // Не сработало — убираем мусор, но старый scores.json не трогаем: он
        // остаётся целым, это и есть смысл атомарной записи.
        remove_file(tmp);
        return res;
    }

    res.confirmed = true;
    res.wrote = true;
    res.best = target;
    return res;
}

}  // namespace ks
