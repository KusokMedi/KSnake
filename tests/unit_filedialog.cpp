// Юнит-тесты выбора пути сохранения (src/filedialog.cpp) на POSIX-заглушках
// zenity/kdialog. Запуск: см. docs/TESTING.md.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "filedialog.h"

namespace {

int g_pass = 0;
int g_fail = 0;
const std::string kRoot = "/tmp/ks_unit_filedialog";

void check(bool ok, const std::string& what) {
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

void write_executable(const std::string& path, const std::string& body) {
    std::ofstream f(path, std::ios::binary);
    f << body;
    f.close();
    chmod(path.c_str(), 0755);
}

std::string read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

struct SavedEnv {
    std::string path;
    std::string display;
    std::string wayland;
    bool has_path = false;
    bool has_display = false;
    bool has_wayland = false;
    SavedEnv() {
        if (const char* p = std::getenv("PATH")) { has_path = true; path = p; }
        if (const char* p = std::getenv("DISPLAY")) { has_display = true; display = p; }
        if (const char* p = std::getenv("WAYLAND_DISPLAY")) { has_wayland = true; wayland = p; }
    }
    ~SavedEnv() {
        if (has_path) setenv("PATH", path.c_str(), 1); else unsetenv("PATH");
        if (has_display) setenv("DISPLAY", display.c_str(), 1); else unsetenv("DISPLAY");
        if (has_wayland) setenv("WAYLAND_DISPLAY", wayland.c_str(), 1); else unsetenv("WAYLAND_DISPLAY");
    }
};

void reset_env() {
    setenv("DISPLAY", ":99", 1);
    unsetenv("WAYLAND_DISPLAY");
}

}  // namespace

int main() {
    std::system(("/bin/rm -rf " + kRoot).c_str());
    std::system(("/bin/mkdir -p " + kRoot + "/ok " + kRoot + "/cancel " + kRoot + "/kdialog " +
                 kRoot + "/empty " + kRoot + "/error " + kRoot + "/nobin").c_str());

    write_executable(kRoot + "/ok/zenity",
                     "#!/bin/sh\n"
                     "for a in \"$@\"; do printf '%s\\n' \"$a\"; done > \"${0%/*}/args.txt\"\n"
                     "printf '/tmp/chosen path/KSnake-данные.json\\n'\n");
    write_executable(kRoot + "/cancel/zenity", "#!/bin/sh\nexit 1\n");
    write_executable(kRoot + "/kdialog/kdialog", "#!/bin/sh\nprintf '/tmp/kdialog.json\\n'\n");
    write_executable(kRoot + "/empty/zenity", "#!/bin/sh\nexit 0\n");
    write_executable(kRoot + "/error/zenity", "#!/bin/sh\nexit 2\n");

    SavedEnv saved;

    reset_env();
    setenv("PATH", (kRoot + "/ok").c_str(), 1);
    {
        ks::SaveDialogResult r = ks::show_save_file_dialog(
            "Export KSnake data", "/home/u/KSnake-data-export.json", "JSON files", "*.json");
        check(r.status == ks::SaveDialogStatus::Chosen, "zenity chosen status");
        check(r.path == "/tmp/chosen path/KSnake-данные.json",
              "zenity path trims newline and keeps spaces/UTF-8 (got \"" + r.path + "\")");
        const std::string args = read_file(kRoot + "/ok/args.txt");
        check(args.find("--save\n") != std::string::npos, "zenity receives --save");
        check(args.find("/home/u/KSnake-data-export.json\n") != std::string::npos,
              "zenity receives initial path as one argument");
        check(args.find("--filename\n") != std::string::npos, "zenity receives --filename");
    }

    reset_env();
    setenv("PATH", (kRoot + "/cancel").c_str(), 1);
    {
        ks::SaveDialogResult r = ks::show_save_file_dialog("T", "/tmp/a.json", "JSON", "*.json");
        check(r.status == ks::SaveDialogStatus::Cancelled, "zenity rc=1 is Cancelled");
    }

    reset_env();
    setenv("PATH", (kRoot + "/empty").c_str(), 1);
    {
        ks::SaveDialogResult r = ks::show_save_file_dialog("T", "/tmp/a.json", "JSON", "*.json");
        check(r.status == ks::SaveDialogStatus::Cancelled, "zenity empty output is Cancelled");
    }

    reset_env();
    setenv("PATH", (kRoot + "/error").c_str(), 1);
    {
        ks::SaveDialogResult r = ks::show_save_file_dialog("T", "/tmp/a.json", "JSON", "*.json");
        check(r.status == ks::SaveDialogStatus::Unavailable, "zenity rc=2 is Unavailable");
    }

    reset_env();
    setenv("PATH", (kRoot + "/kdialog").c_str(), 1);
    {
        ks::SaveDialogResult r = ks::show_save_file_dialog("T", "/tmp/a.json", "JSON", "*.json");
        check(r.status == ks::SaveDialogStatus::Chosen, "missing zenity falls back to kdialog");
        check(r.path == "/tmp/kdialog.json", "kdialog path parsed (got \"" + r.path + "\")");
    }

    reset_env();
    setenv("PATH", (kRoot + "/nobin").c_str(), 1);
    {
        ks::SaveDialogResult r = ks::show_save_file_dialog("T", "/tmp/a.json", "JSON", "*.json");
        check(r.status == ks::SaveDialogStatus::Unavailable,
              "no dialog binaries -> Unavailable for in-game fallback");
    }

    setenv("PATH", (kRoot + "/ok").c_str(), 1);
    unsetenv("DISPLAY");
    unsetenv("WAYLAND_DISPLAY");
    {
        ks::SaveDialogResult r = ks::show_save_file_dialog("T", "/tmp/a.json", "JSON", "*.json");
        check(r.status == ks::SaveDialogStatus::Unavailable,
              "no display -> Unavailable without launching zenity");
    }

    std::system(("/bin/rm -rf " + kRoot).c_str());
    std::printf("\nunit_filedialog: pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
