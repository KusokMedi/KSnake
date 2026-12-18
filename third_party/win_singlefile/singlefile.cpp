// KSnake single-file launcher for Windows.
//
// The game exe, SDL2.dll, SDL2_ttf.dll, assets/font.ttf, assets/sounds/*.wav
// and VERSION are embedded into this binary as RCDATA resources (see
// build_release.sh). At startup they are extracted to a temporary folder and
// the game is launched from there, so the result behaves like a normal folder
// install but ships as a single .exe. Scores are kept in %APPDATA% by the game
// (SDL_GetPrefPath), so nothing is lost when the temp folder is removed.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>

#include <cstring>
#include <string>
#include <vector>

namespace {

const int RC_GAME = 101;
const int RC_SDL2 = 102;
const int RC_SDL2TTF = 103;
const int RC_FONT = 104;
const int RC_VERSION = 105;
const int RC_SOUND_FIRST = 106;
const wchar_t* const kSoundFiles[] = {
    L"eat.wav",     L"gameover.wav", L"win.wav",      L"menu_move.wav", L"menu_select.wav",
    L"start.wav",   L"pause.wav",    L"resume.wav",   L"restart.wav",   L"new_record.wav",
};
const int RC_SOUND_COUNT = static_cast<int>(sizeof(kSoundFiles) / sizeof(kSoundFiles[0]));

bool extract_resource(int id, const std::wstring& dest) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!res) return false;
    HGLOBAL mem = LoadResource(nullptr, res);
    if (!mem) return false;
    void* data = LockResource(mem);
    DWORD size = SizeofResource(nullptr, res);
    if (!data || size == 0) return false;

    HANDLE f = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, data, size, &written, nullptr);
    CloseHandle(f);
    return ok != FALSE && written == size;
}

bool make_dir(const std::wstring& path) {
    if (CreateDirectoryW(path.c_str(), nullptr) != FALSE) return true;
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Удаляет распакованное дерево. Вызывается и на пути ошибки, и после игры:
// иначе неудачный запуск оставлял бы в %TEMP% exe с DLL-ками (около 15 МБ)
// навсегда.
void remove_extracted(const std::wstring& dir) {
    static const wchar_t* const kFiles[] = {L"KSnake.exe", L"SDL2.dll", L"SDL2_ttf.dll",
                                             L"VERSION"};
    for (const wchar_t* name : kFiles) {
        DeleteFileW((dir + L"\\" + name).c_str());
    }
    for (const wchar_t* name : kSoundFiles) {
        DeleteFileW((dir + L"\\assets\\sounds\\" + name).c_str());
    }
    DeleteFileW((dir + L"\\assets\\font.ttf").c_str());
    RemoveDirectoryW((dir + L"\\assets\\sounds").c_str());
    RemoveDirectoryW((dir + L"\\assets").c_str());
    RemoveDirectoryW(dir.c_str());
}

// Каталог создаётся атомарно: CreateDirectoryW возвращает FALSE с
// ERROR_ALREADY_EXISTS, если каталог уже есть. Поэтому проверять
// «не существует» перед созданием не нужно — такая проверка оставляла бы
// окно, в которое успевают подложить свой каталог или junction, и файлы
// уехали бы в чужое место. Имя угадывается из PID, поэтому результат
// всё равно проверяем: это должен быть обычный каталог, а не reparse point.
bool make_private_dir(const std::wstring& temp_root, std::wstring& out) {
    for (int i = 0; i < 10000; ++i) {
        std::wstring cand = temp_root + L"KSnake-data-" +
                            std::to_wstring(GetCurrentProcessId());
        if (i > 0) cand += L"-" + std::to_wstring(i);
        if (CreateDirectoryW(cand.c_str(), nullptr) == FALSE) {
            // Повтор имеет смысл только при занятом имени. Любая другая ошибка
            // (нет каталога TEMP, нет прав) воспроизведётся и на новой попытке,
            // поэтому 10000 итераций здесь — просто зависание на пустом месте.
            if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
            continue;
        }
        DWORD attr = GetFileAttributesW(cand.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
            (attr & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
            out = cand;
            return true;
        }
        RemoveDirectoryW(cand.c_str());
    }
    return false;
}

// Лаунчер запускается двойным кликом и не имеет консоли: без диалога любая
// фатальная ошибка выглядит как «ничего не произошло».
int fail_box(const std::wstring& what, int code) {
    MessageBoxW(nullptr, what.c_str(), L"KSnake", MB_OK | MB_ICONERROR);
    return code;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wchar_t buf[32768];
    DWORD n = GetTempPathW(static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])), buf);
    const std::wstring temp_root(buf, n);

    std::wstring dir;
    if (!make_private_dir(temp_root, dir)) {
        return fail_box(L"KSnake could not create a temporary folder.\n\n"
                        L"Check that the TEMP folder exists and is writable.",
                        1);
    }

    if (!make_dir(dir + L"\\assets") || !make_dir(dir + L"\\assets\\sounds")) {
        remove_extracted(dir);
        return fail_box(L"KSnake could not unpack its files to the temporary folder.", 2);
    }

    struct {
        int id;
        const wchar_t* rel;
        int err;
    } kFiles[] = {
        {RC_GAME, L"\\KSnake.exe", 3},
        {RC_SDL2, L"\\SDL2.dll", 4},
        {RC_SDL2TTF, L"\\SDL2_ttf.dll", 5},
        {RC_FONT, L"\\assets\\font.ttf", 6},
        {RC_VERSION, L"\\VERSION", 8},
    };
    for (const auto& item : kFiles) {
        if (extract_resource(item.id, dir + item.rel)) continue;
        remove_extracted(dir);
        return fail_box(L"KSnake could not unpack its files to the temporary folder.\n\n"
                        L"Missing resource: " + std::to_wstring(item.id),
                        item.err);
    }
    for (int i = 0; i < RC_SOUND_COUNT; ++i) {
        const int id = RC_SOUND_FIRST + i;
        if (extract_resource(id, dir + L"\\assets\\sounds\\" + kSoundFiles[i])) continue;
        remove_extracted(dir);
        return fail_box(L"KSnake could not unpack its files to the temporary folder.\n\n"
                        L"Missing resource: " + std::to_wstring(id),
                        9);
    }

    const wchar_t* raw = GetCommandLineW();
    std::vector<wchar_t> cmd(raw, raw + std::wcslen(raw) + 1);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    const std::wstring app = dir + L"\\KSnake.exe";
    BOOL ok = CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                              0, nullptr, dir.c_str(), &si, &pi);
    if (!ok) {
        const DWORD err = GetLastError();
        remove_extracted(dir);
        return fail_box(L"KSnake could not start the game executable.\n\n"
                        L"Error " + std::to_wstring(err),
                        7);
    }

    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);

    remove_extracted(dir);

    return static_cast<int>(code);
}