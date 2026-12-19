#include "filedialog.h"

#include <cstdlib>

#include "util.h"

namespace ks {
namespace {

std::string strip_line_endings(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

#ifdef _WIN32
std::string base64_encode(const std::string& in) {
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 3 <= in.size()) {
        const uint32_t v = (static_cast<uint32_t>(static_cast<unsigned char>(in[i])) << 16) |
                           (static_cast<uint32_t>(static_cast<unsigned char>(in[i + 1])) << 8) |
                           static_cast<uint32_t>(static_cast<unsigned char>(in[i + 2]));
        out.push_back(kAlphabet[(v >> 18) & 63]);
        out.push_back(kAlphabet[(v >> 12) & 63]);
        out.push_back(kAlphabet[(v >> 6) & 63]);
        out.push_back(kAlphabet[v & 63]);
        i += 3;
    }
    if (i < in.size()) {
        uint32_t v = static_cast<uint32_t>(static_cast<unsigned char>(in[i])) << 16;
        if (i + 1 < in.size()) {
            v |= static_cast<uint32_t>(static_cast<unsigned char>(in[i + 1])) << 8;
        }
        out.push_back(kAlphabet[(v >> 18) & 63]);
        out.push_back(kAlphabet[(v >> 12) & 63]);
        out.push_back(i + 1 < in.size() ? kAlphabet[(v >> 6) & 63] : '=');
        out.push_back('=');
    }
    return out;
}

std::string ps_quote(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\'') out += "''";
        else out.push_back(c);
    }
    return out;
}
#endif

}  // namespace

SaveDialogResult show_save_file_dialog(const std::string& title,
                                       const std::string& initial_path,
                                       const std::string& filter_name,
                                       const std::string& filter_pattern) {
    SaveDialogResult result;
#ifdef _WIN32
    const std::string initial_b64 = base64_encode(initial_path);
    std::string script;
    script += "Add-Type -AssemblyName System.Windows.Forms;";
    script += "$d = New-Object System.Windows.Forms.SaveFileDialog;";
    script += "$d.Title = '" + ps_quote(title) + "';";
    script += "$d.Filter = '" +
              ps_quote(filter_name + " (" + filter_pattern + ")|" + filter_pattern +
                       "|All files (*.*)|*.*") +
              "';";
    script += "$d.DefaultExt = 'json';";
    script += "$d.AddExtension = $true;";
    script += "$d.OverwritePrompt = $true;";
    script += "$d.FileName = [System.Text.Encoding]::UTF8.GetString("
              "[System.Convert]::FromBase64String('" +
              initial_b64 + "'));";
    script += "if ($d.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {";
    script += "[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding -ArgumentList $false;";
    script += "[Console]::Out.Write($d.FileName);";
    script += "}";

    std::string out;
    int rc = -1;
    const bool started = run_process_capture(
        {"powershell", "-NoProfile", "-NonInteractive", "-STA", "-ExecutionPolicy", "Bypass",
         "-Command", script},
        out, &rc);
    if (!started || rc != 0) {
        result.status = SaveDialogStatus::Unavailable;
        return result;
    }
    out = strip_line_endings(out);
    if (out.empty()) {
        result.status = SaveDialogStatus::Cancelled;
        return result;
    }
    result.status = SaveDialogStatus::Chosen;
    result.path = out;
    return result;
#else
    // Без графической сессии zenity/kdialog завершаются ошибкой, которую
    // не отличить от отмены пользователем; сразу уходим в запасной ввод.
    const char* display = std::getenv("DISPLAY");
    const char* wayland = std::getenv("WAYLAND_DISPLAY");
    if ((!display || !*display) && (!wayland || !*wayland)) {
        result.status = SaveDialogStatus::Unavailable;
        return result;
    }
    // zenity — стандартный диалог GTK (GNOME, XFCE, большинство сессий);
    // kdialog — запасной для окружений без zenity (KDE).
    {
        std::string out;
        int rc = -1;
        const bool started = run_process_capture(
            {"zenity", "--file-selection", "--save", "--confirm-overwrite", "--title", title,
             "--file-filter", filter_name + " | " + filter_pattern, "--filename", initial_path},
            out, &rc);
        if (started && rc == 0) {
            out = strip_line_endings(out);
            if (out.empty()) {
                result.status = SaveDialogStatus::Cancelled;
            } else {
                result.status = SaveDialogStatus::Chosen;
                result.path = out;
            }
            return result;
        }
        if (started && rc == 1) {
            result.status = SaveDialogStatus::Cancelled;
            return result;
        }
        if (started && rc != 127) {
            // zenity нашёлся, но завершился ошибкой (например, нет дисплея):
            // нет смысла пробовать ещё один GUI-диалог, уходим в запасной ввод.
            result.status = SaveDialogStatus::Unavailable;
            return result;
        }
    }
    {
        std::string out;
        int rc = -1;
        const bool started = run_process_capture(
            {"kdialog", "--title", title, "--getsavefilename", initial_path,
             filter_name + " (" + filter_pattern + ")"},
            out, &rc);
        if (started && rc == 0) {
            out = strip_line_endings(out);
            if (out.empty()) {
                result.status = SaveDialogStatus::Cancelled;
            } else {
                result.status = SaveDialogStatus::Chosen;
                result.path = out;
            }
            return result;
        }
        if (started && rc == 1) {
            result.status = SaveDialogStatus::Cancelled;
            return result;
        }
    }
    result.status = SaveDialogStatus::Unavailable;
    return result;
#endif
}

SaveDialogResult show_open_file_dialog(const std::string& title,
                                       const std::string& initial_path,
                                       const std::string& filter_name,
                                       const std::string& filter_pattern) {
    SaveDialogResult result;
#ifdef _WIN32
    const std::string initial_b64 = base64_encode(initial_path);
    std::string script;
    script += "Add-Type -AssemblyName System.Windows.Forms;";
    script += "$d = New-Object System.Windows.Forms.OpenFileDialog;";
    script += "$d.Title = '" + ps_quote(title) + "';";
    script += "$d.Filter = '" +
              ps_quote(filter_name + " (" + filter_pattern + ")|" + filter_pattern +
                       "|All files (*.*)|*.*") +
              "';";
    script += "$d.DefaultExt = 'json';";
    script += "$d.AddExtension = $true;";
    script += "$d.CheckFileExists = $true;";
    script += "$d.FileName = [System.Text.Encoding]::UTF8.GetString("
              "[System.Convert]::FromBase64String('" +
              initial_b64 + "'));";
    script += "if ($d.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {";
    script += "[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding -ArgumentList $false;";
    script += "[Console]::Out.Write($d.FileName);";
    script += "}";

    std::string out;
    int rc = -1;
    const bool started = run_process_capture(
        {"powershell", "-NoProfile", "-NonInteractive", "-STA", "-ExecutionPolicy", "Bypass",
         "-Command", script},
        out, &rc);
    if (!started || rc != 0) {
        result.status = SaveDialogStatus::Unavailable;
        return result;
    }
    out = strip_line_endings(out);
    if (out.empty()) {
        result.status = SaveDialogStatus::Cancelled;
        return result;
    }
    result.status = SaveDialogStatus::Chosen;
    result.path = out;
    return result;
#else
    const char* display = std::getenv("DISPLAY");
    const char* wayland = std::getenv("WAYLAND_DISPLAY");
    if ((!display || !*display) && (!wayland || !*wayland)) {
        result.status = SaveDialogStatus::Unavailable;
        return result;
    }
    {
        std::string out;
        int rc = -1;
        const bool started = run_process_capture(
            {"zenity", "--file-selection", "--title", title,
             "--file-filter", filter_name + " | " + filter_pattern, "--filename", initial_path},
            out, &rc);
        if (started && rc == 0) {
            out = strip_line_endings(out);
            if (out.empty()) {
                result.status = SaveDialogStatus::Cancelled;
            } else {
                result.status = SaveDialogStatus::Chosen;
                result.path = out;
            }
            return result;
        }
        if (started && rc == 1) {
            result.status = SaveDialogStatus::Cancelled;
            return result;
        }
        if (started && rc != 127) {
            result.status = SaveDialogStatus::Unavailable;
            return result;
        }
    }
    {
        std::string out;
        int rc = -1;
        const bool started = run_process_capture(
            {"kdialog", "--title", title, "--getopenfilename", initial_path,
             filter_name + " (" + filter_pattern + ")"},
            out, &rc);
        if (started && rc == 0) {
            out = strip_line_endings(out);
            if (out.empty()) {
                result.status = SaveDialogStatus::Cancelled;
            } else {
                result.status = SaveDialogStatus::Chosen;
                result.path = out;
            }
            return result;
        }
        if (started && rc == 1) {
            result.status = SaveDialogStatus::Cancelled;
            return result;
        }
    }
    result.status = SaveDialogStatus::Unavailable;
    return result;
#endif
}

}  // namespace ks
