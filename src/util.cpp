#include "util.h"

#include <cerrno>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ks {
namespace {

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

}  // namespace

std::string trim_str(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return std::string();
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

void set_process_name(const char* name) {
#ifdef __linux__
    // Меняет /proc/self/comm: имя в top/htop/системном мониторе. На Windows имя
    // процесса — это имя exe, изменить его нельзя, поэтому там это no-op.
    if (name && *name) prctl(PR_SET_NAME, name, 0, 0, 0);
#else
    (void)name;
#endif
}

uint32_t fnv1a(const std::string& s) {
    uint32_t h = 2166136261u;
    for (char c : s) {
        h ^= static_cast<uint8_t>(c);
        h *= 16777619u;
    }
    return h;
}

bool parse_version(const std::string& s, Version& out) {
    out.fill(0);
    size_t i = 0;
    while (i < s.size() && !is_digit(s[i])) ++i;
    if (i >= s.size()) return false;
    for (size_t part = 0; part < out.size(); ++part) {
        if (i >= s.size() || !is_digit(s[i])) break;
        int v = 0;
        while (i < s.size() && is_digit(s[i])) {
            if (v < 100000) v = v * 10 + (s[i] - '0');
            ++i;
        }
        out[part] = v;
        if (i < s.size() && s[i] == '.') {
            ++i;
        } else {
            break;
        }
    }
    return true;
}

std::string format_version(const Version& v) {
    size_t last = 1;  // меньше двух частей версия не печатается
    for (size_t i = 1; i < v.size(); ++i) {
        if (v[i] != 0) last = i;
    }
    std::string s = std::to_string(v[0]);
    for (size_t i = 1; i <= last; ++i) s += "." + std::to_string(v[i]);
    return s;
}

int compare_versions(const Version& a, const Version& b) {
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

#ifdef _WIN32
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

namespace {
FILE* open_utf8(const std::string& path, const wchar_t* mode) {
    return _wfopen(utf8_to_wide(path).c_str(), mode);
}
}  // namespace
#else
namespace {
FILE* open_utf8(const std::string& path, const char* mode) {
    return std::fopen(path.c_str(), mode);
}
}  // namespace
#endif

bool read_text_file(const std::string& path, std::string& out) {
    out.clear();
#ifdef _WIN32
    FILE* f = open_utf8(path, L"rb");
#else
    FILE* f = open_utf8(path, "rb");
#endif
    if (!f) return false;
    char buf[8192];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    bool ok = std::ferror(f) == 0;
    std::fclose(f);
    return ok;
}

bool write_text_file(const std::string& path, const std::string& body, bool append) {
#ifdef _WIN32
    FILE* f = open_utf8(path, append ? L"ab" : L"wb");
#else
    FILE* f = open_utf8(path, append ? "ab" : "wb");
#endif
    if (!f) return false;
    bool ok = body.empty() || std::fwrite(body.data(), 1, body.size(), f) == body.size();
    std::fclose(f);
    return ok;
}

bool remove_file(const std::string& path) {
#ifdef _WIN32
    return _wremove(utf8_to_wide(path).c_str()) == 0;
#else
    return std::remove(path.c_str()) == 0;
#endif
}

namespace {

#ifdef _WIN32

// Правила кавычения CreateProcess: аргумент оборачивается в кавычки только если
// внутри есть пробел или кавычка. Обратный слэш перед кавычкой — часть escape-
// последовательности \" , поэтому такие слэши удваиваются, а хвостовые слэши
// удваиваются всегда: иначе "C:\Program Files\" закроет кавычку слэшем и
// аргумент прилипнет к следующему (или потеряет последний слэш).
std::string quote_win_arg(const std::string& s) {
    if (s.empty()) return "\"\"";
    if (s.find_first_of(" \t\n\v\"") == std::string::npos) return s;

    std::string out = "\"";
    size_t backslashes = 0;
    for (char c : s) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out += c;
            backslashes = 0;
            continue;
        }
        out.append(backslashes, '\\');
        backslashes = 0;
        out += c;
    }
    out.append(backslashes * 2, '\\');
    out += "\"";
    return out;
}

// Job Object, который убивает дочерние процессы при закрытии последнего хэндла:
// без него curl пережил бы игру и остался бы висеть в фоне.
struct KillOnCloseJob {
    HANDLE handle = nullptr;
    explicit KillOnCloseJob(bool enabled) {
        if (!enabled) return;
        handle = CreateJobObjectW(nullptr, nullptr);
        if (!handle) return;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(handle, JobObjectExtendedLimitInformation, &info,
                                sizeof(info));
    }
    ~KillOnCloseJob() {
        if (handle) CloseHandle(handle);
    }
    KillOnCloseJob(const KillOnCloseJob&) = delete;
    KillOnCloseJob& operator=(const KillOnCloseJob&) = delete;
};

// Общий запуск: wait=true — ждём и читаем код возврата.
bool spawn(const std::vector<std::string>& args, bool wait, int* exit_code) {
    if (args.empty() || args[0].empty()) return false;
    if (exit_code) *exit_code = -1;

    std::wstring cmd;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i) cmd += L' ';
        cmd += utf8_to_wide(quote_win_arg(args[i]));
    }
    std::vector<wchar_t> cmd_buf(cmd.begin(), cmd.end());
    cmd_buf.push_back(L'\0');

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    // Job Object создаём только для run_process: там он спасает от осиротевшего
    // curl при выходе из игры. Для spawn_detached ребёнок (xdg-open) обязан
    // пережить игру, поэтому закрытие хэндла сразу после запуска убило бы его.
    KillOnCloseJob job(wait);
    if (!CreateProcessW(nullptr, cmd_buf.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    if (job.handle) AssignProcessToJobObject(job.handle, pi.hProcess);
    CloseHandle(pi.hThread);
    if (!wait) {
        CloseHandle(pi.hProcess);
        return true;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    if (GetExitCodeProcess(pi.hProcess, &code)) {
        if (exit_code) *exit_code = static_cast<int>(code);
    }
    CloseHandle(pi.hProcess);
    return true;
}

// Запуск с захватом stdout. Возвращает false только если CreateProcess не
// удалось запустить процесс.
bool spawn_capture(const std::vector<std::string>& args, std::string& out, int* exit_code) {
    out.clear();
    if (args.empty() || args[0].empty()) return false;
    if (exit_code) *exit_code = -1;

    std::wstring cmd;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i) cmd += L' ';
        cmd += utf8_to_wide(quote_win_arg(args[i]));
    }
    std::vector<wchar_t> cmd_buf(cmd.begin(), cmd.end());
    cmd_buf.push_back(L'\0');

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return false;
    if (!SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(read_pipe);
        CloseHandle(write_pipe);
        return false;
    }

    // stdin и stderr уводим в NUL: унаследованный stdin может быть занят, а
    // ошибки/предупреждения PowerShell не должны попадать в захваченный stdout
    // вместе с выбранным путём.
    HANDLE nul_in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                OPEN_EXISTING, 0, nullptr);
    HANDLE nul_err = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = (nul_in != INVALID_HANDLE_VALUE) ? nul_in : GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = write_pipe;
    si.hStdError = (nul_err != INVALID_HANDLE_VALUE) ? nul_err : write_pipe;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    KillOnCloseJob job(true);
    if (!CreateProcessW(nullptr, cmd_buf.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        if (nul_in != INVALID_HANDLE_VALUE) CloseHandle(nul_in);
        if (nul_err != INVALID_HANDLE_VALUE) CloseHandle(nul_err);
        CloseHandle(read_pipe);
        CloseHandle(write_pipe);
        return false;
    }
    if (nul_in != INVALID_HANDLE_VALUE) CloseHandle(nul_in);
    if (nul_err != INVALID_HANDLE_VALUE) CloseHandle(nul_err);
    if (job.handle) AssignProcessToJobObject(job.handle, pi.hProcess);
    CloseHandle(write_pipe);
    CloseHandle(pi.hThread);

    char buf[4096];
    DWORD n = 0;
    while (ReadFile(read_pipe, buf, sizeof(buf), &n, nullptr) && n > 0) {
        out.append(buf, n);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    if (GetExitCodeProcess(pi.hProcess, &code)) {
        if (exit_code) *exit_code = static_cast<int>(code);
    }
    CloseHandle(pi.hProcess);
    CloseHandle(read_pipe);
    return true;
}

#else  // POSIX

bool spawn_capture(const std::vector<std::string>& args, std::string& out, int* exit_code) {
    out.clear();
    if (args.empty() || args[0].empty()) return false;
    if (exit_code) *exit_code = -1;

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    int pipefd[2];
    if (pipe(pipefd) != 0) return false;
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return false;
    }
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() == 1) _exit(127);
        setsid();
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO) close(devnull);
        }
        if (pipefd[1] != STDOUT_FILENO) close(pipefd[1]);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    close(pipefd[1]);
    char buf[4096];
    ssize_t n = 0;
    while ((n = read(pipefd[0], buf, sizeof(buf))) > 0) out.append(buf, static_cast<size_t>(n));
    if (n < 0 && errno == EINTR) {
        // дочитываем после сигнала
        while ((n = read(pipefd[0], buf, sizeof(buf))) > 0) out.append(buf, static_cast<size_t>(n));
    }
    close(pipefd[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) break;
    }
    if (exit_code) {
        *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }
    return true;
}

bool spawn(const std::vector<std::string>& args, bool wait, int* exit_code) {
    if (args.empty() || args[0].empty()) return false;
    if (exit_code) *exit_code = -1;

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        // Родитель мог умереть между fork и prctl — тогда уже ничего не делаем.
        if (getppid() == 1) _exit(127);
        setsid();
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO) close(devnull);
        }
        execvp(argv[0], argv.data());
        _exit(127);
    }
    if (!wait) return true;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) break;  // ECHILD и прочие: ждать больше нечего
    }
    if (exit_code) {
        *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }
    return true;
}

#endif

}  // namespace

bool run_process(const std::vector<std::string>& args, int* exit_code) {
    return spawn(args, true, exit_code);
}

bool spawn_detached(const std::vector<std::string>& args) {
    return spawn(args, false, nullptr);
}

bool run_process_capture(const std::vector<std::string>& args, std::string& out,
                         int* exit_code) {
    return spawn_capture(args, out, exit_code);
}

namespace {

uint32_t mix32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

void append_u32_le(std::string& out, uint32_t v) {
    out.push_back(static_cast<char>(v & 0xffu));
    out.push_back(static_cast<char>((v >> 8) & 0xffu));
    out.push_back(static_cast<char>((v >> 16) & 0xffu));
    out.push_back(static_cast<char>((v >> 24) & 0xffu));
}

bool read_u32_le(const std::string& s, size_t off, uint32_t& v) {
    if (off + 4 > s.size()) return false;
    v = static_cast<uint32_t>(static_cast<unsigned char>(s[off])) |
        (static_cast<uint32_t>(static_cast<unsigned char>(s[off + 1])) << 8) |
        (static_cast<uint32_t>(static_cast<unsigned char>(s[off + 2])) << 16) |
        (static_cast<uint32_t>(static_cast<unsigned char>(s[off + 3])) << 24);
    return true;
}

uint32_t blob_seed(const std::string& context) {
    return fnv1a(std::string("KSnake::blob::v1::") + context);
}

std::string make_keystream(uint32_t seed, size_t n) {
    std::string out;
    out.resize(n);
    uint32_t x = seed ? seed : 0xA53C9E21u;
    for (size_t i = 0; i < n; ++i) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        uint32_t b = x ^ mix32(seed + static_cast<uint32_t>(i * 2654435761u));
        out[i] = static_cast<char>(static_cast<unsigned char>(b & 0xffu));
    }
    return out;
}

uint32_t blob_checksum(const std::string& plain, const std::string& context) {
    return fnv1a(plain + "\n--\n" + context + "\n--\nKSD1");
}

}  // namespace

std::string encode_blob(const std::string& plain, const std::string& context) {
    static const char kMagic[4] = {'K', 'S', 'D', '1'};
    const uint32_t seed = blob_seed(context);
    const std::string ks = make_keystream(seed, plain.size());
    std::string payload;
    payload.resize(plain.size());
    for (size_t i = 0; i < plain.size(); ++i) {
        payload[i] = static_cast<char>(static_cast<unsigned char>(plain[i]) ^
                                       static_cast<unsigned char>(ks[i]));
    }
    std::string out;
    out.append(kMagic, 4);
    append_u32_le(out, static_cast<uint32_t>(plain.size()));
    append_u32_le(out, blob_checksum(plain, context));
    out += payload;
    return out;
}

bool decode_blob(const std::string& blob, const std::string& context, std::string& plain) {
    if (blob.size() < 12) return false;
    if (!(blob[0] == 'K' && blob[1] == 'S' && blob[2] == 'D' && blob[3] == '1')) return false;
    uint32_t size = 0;
    uint32_t sum = 0;
    if (!read_u32_le(blob, 4, size)) return false;
    if (!read_u32_le(blob, 8, sum)) return false;
    if (blob.size() != 12 + static_cast<size_t>(size)) return false;
    const uint32_t seed = blob_seed(context);
    const std::string ks = make_keystream(seed, size);
    plain.clear();
    plain.resize(size);
    for (size_t i = 0; i < size; ++i) {
        plain[i] = static_cast<char>(static_cast<unsigned char>(blob[12 + i]) ^
                                     static_cast<unsigned char>(ks[i]));
    }
    return blob_checksum(plain, context) == sum;
}

}  // namespace ks
