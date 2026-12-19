#include "data_io.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "settings.h"
#include "util.h"

namespace ks {

bool export_game_data(const std::string& export_path, const Settings& settings, int best_score) {
    nlohmann::json j;
    j["type"] = "ksnake-export";
    j["v"] = 1;
    j["settings"] = {
        {"volume", settings.volume},
        {"muted", settings.muted},
        {"pitch_enabled", settings.pitch_enabled},
        {"pitch_percent", settings.pitch_percent},
        {"click_sounds", settings.click_sounds},
        {"fullscreen_on_start", settings.fullscreen_on_start},
        {"show_fps", settings.show_fps},
        {"hide_cursor", settings.hide_cursor},
        {"skin", settings.skin},
        {"vsync", settings.vsync},
        {"fps_unlock", settings.fps_unlock},
        {"fps_limit", settings.fps_limit},
    };
    j["best_score"] = best_score > 0 ? best_score : 0;
    const std::string plain = j.dump(2) + "\n";
    // Экспорт шифруется тем же blob-форматом, что и данные в папке игры.
    return write_text_file(export_path, encode_blob(plain, "export"));
}

bool import_game_data(const std::string& export_path, const std::string& legacy_export_path,
                      Settings& out_settings, int& out_best_score) {
    std::string body;
    if (!read_text_file(export_path, body)) {
        if (!read_text_file(legacy_export_path, body)) return false;
    }
    std::string plain;
    if (decode_blob(body, "export", plain)) {
        body = plain;
    }
    try {
        const auto j = nlohmann::json::parse(body);
        if (!j.is_object()) return false;
        if (j.value("type", "") != "ksnake-export") return false;
        if (!j.contains("settings") || !j["settings"].is_object()) return false;
        const auto& s = j["settings"];
        Settings ns = default_settings();
        auto get_int = [&](const char* k, int& v) {
            auto it = s.find(k);
            if (it != s.end() && it->is_number()) {
                try { v = it->get<int>(); } catch (...) {}
            }
        };
        auto get_bool = [&](const char* k, bool& v) {
            auto it = s.find(k);
            if (it != s.end() && it->is_boolean()) v = it->get<bool>();
        };
        auto get_string = [&](const char* k, std::string& v) {
            auto it = s.find(k);
            if (it == s.end() || !it->is_string()) return;
            try { v = it->get<std::string>(); } catch (...) {}
        };
        get_int("volume", ns.volume);
        get_bool("muted", ns.muted);
        get_bool("pitch_enabled", ns.pitch_enabled);
        get_int("pitch_percent", ns.pitch_percent);
        get_bool("click_sounds", ns.click_sounds);
        get_bool("fullscreen_on_start", ns.fullscreen_on_start);
        get_bool("show_fps", ns.show_fps);
        get_bool("hide_cursor", ns.hide_cursor);
        get_string("skin", ns.skin);
        get_bool("vsync", ns.vsync);
        get_bool("fps_unlock", ns.fps_unlock);
        get_int("fps_limit", ns.fps_limit);
        ns = sanitize_settings(ns);

        int bs = 0;
        if (j.contains("best_score") && j["best_score"].is_number_integer()) {
            try { bs = j["best_score"].get<int>(); } catch (...) { bs = 0; }
        }
        if (bs < 0) bs = 0;
        out_settings = ns;
        out_best_score = bs;
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::string> build_data_view_lines(const std::string& pref_dir,
                                               const std::string& scores_path,
                                               const std::string& settings_path,
                                               int best_score,
                                               const std::string& export_path) {
    std::vector<std::string> code;
    try {
        auto push_json_block = [&](const std::string& indent, const std::string& key,
                                   const std::string& raw, bool trailing_comma) {
            code.push_back(indent + "\"" + key + "\":");
            std::string source = raw;
            {
                std::string plain;
                for (const char* ctx : {"export", "settings", "scores", "update"}) {
                    if (decode_blob(raw, ctx, plain)) { source = plain; break; }
                }
            }
            std::string pretty = source;
            try {
                pretty = nlohmann::json::parse(source).dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
            } catch (...) {
                // Не JSON — показываем как обычный текст построчно.
                std::string normalized = source;
                if (!normalized.empty() && normalized.back() == '\n') normalized.pop_back();
                if (!normalized.empty() && normalized.back() == '\r') normalized.pop_back();
                size_t start = 0;
                bool first = true;
                while (start <= normalized.size()) {
                    size_t end = normalized.find('\n', start);
                    std::string line = (end == std::string::npos) ? normalized.substr(start)
                                                                  : normalized.substr(start, end - start);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    if (first) {
                        code.push_back(indent + "  " + line);
                        first = false;
                    } else {
                        code.push_back(indent + "  " + line);
                    }
                    if (end == std::string::npos) break;
                    start = end + 1;
                }
                if (first) code.push_back(indent + "  \"\"");
                if (trailing_comma) code.back() += ",";
                return;
            }
            // Pretty JSON: разбиваем на строки и добавляем отступ.
            size_t start = 0;
            bool last_line = false;
            while (!last_line) {
                size_t end = pretty.find('\n', start);
                std::string line;
                if (end == std::string::npos) {
                    line = pretty.substr(start);
                    last_line = true;
                } else {
                    line = pretty.substr(start, end - start);
                }
                if (last_line && trailing_comma) line += ",";
                code.push_back(indent + "  " + line);
                if (last_line) break;
                start = end + 1;
            }
        };

        code.push_back("{");
        code.push_back("  \"pref_dir\": " + nlohmann::json(pref_dir).dump() + ",");
        code.push_back("  \"scores_path\": " + nlohmann::json(scores_path).dump() + ",");
        code.push_back("  \"settings_path\": " + nlohmann::json(settings_path).dump() + ",");
        code.push_back("  \"best_score_memory\": " + std::to_string(best_score) + ",");
        code.push_back("  \"files\": [");

        std::vector<std::string> files;
        std::error_code ec;
        if (!pref_dir.empty() && std::filesystem::exists(pref_dir, ec)) {
            for (const auto& e : std::filesystem::directory_iterator(pref_dir, ec)) {
                if (ec) break;
                std::error_code ec2;
                if (e.is_regular_file(ec2)) files.push_back(e.path().filename().string());
            }
        }
        std::sort(files.begin(), files.end());
        if (files.empty()) {
            code.push_back("    { \"name\": null, \"status\": \"no files\" }");
        }
        for (size_t i = 0; i < files.size(); ++i) {
            const std::string& name = files[i];
            const std::string path = pref_dir + name;
            std::error_code ec2;
            const auto sz = std::filesystem::file_size(path, ec2);
            const unsigned long long b = ec2 ? 0ULL : static_cast<unsigned long long>(sz);
            std::string content;
            const bool ok = read_text_file(path, content);
            if (!ok) content = "<missing/unreadable>";
            {
                std::string safe;
                safe.reserve(content.size());
                for (unsigned char c : content) {
                    if (c == '\0') { safe += "\\0"; continue; }
                    if (c == '\n' || c == '\t' || c == '\r' || (c >= 32 && c != 127)) safe.push_back(static_cast<char>(c));
                    else { char buf[8]; std::snprintf(buf, sizeof(buf), "\\x%02X", c); safe += buf; }
                }
                content = safe;
            }
            code.push_back("    {");
            code.push_back("      \"name\": " + nlohmann::json(name).dump() + ",");
            code.push_back("      \"size_bytes\": " + std::to_string(b) + ",");
            push_json_block("      ", "content", content, false);
            code.push_back(std::string("    }") + (i + 1 < files.size() ? "," : ""));
        }
        code.push_back("  ],");
        code.push_back("  \"export_file\": {");
        {
            std::error_code ec3;
            const bool exists = !export_path.empty() && std::filesystem::exists(export_path, ec3);
            code.push_back("    \"path\": " + nlohmann::json(export_path).dump() + ",");
            code.push_back(std::string("    \"exists\": ") + (exists ? "true" : "false") + ",");
            if (exists) {
                const auto sz = std::filesystem::file_size(export_path, ec3);
                const unsigned long long b = ec3 ? 0ULL : static_cast<unsigned long long>(sz);
                code.push_back("    \"size_bytes\": " + std::to_string(b) + ",");
                std::string content;
                const bool ok = read_text_file(export_path, content);
                if (!ok) content = "<missing/unreadable>";
                {
                    std::string decoded;
                    bool decoded_ok = false;
                    for (const char* ctx : {"export", "settings", "scores", "update"}) {
                        if (decode_blob(content, ctx, decoded)) { content = decoded; decoded_ok = true; break; }
                    }
                    if (!decoded_ok) {
                        std::string safe;
                        safe.reserve(content.size());
                        for (unsigned char c : content) {
                            if (c == '\0') { safe += "\\0"; continue; }
                            if (c == '\n' || c == '\t' || c == '\r' || (c >= 32 && c != 127)) safe.push_back(static_cast<char>(c));
                            else { char buf[8]; std::snprintf(buf, sizeof(buf), "\\x%02X", c); safe += buf; }
                        }
                        content = safe;
                    }
                }
                push_json_block("    ", "content", content, false);
            } else {
                code.push_back("    \"size_bytes\": 0,");
                code.push_back("    \"content\": null");
            }
        }
        code.push_back("  }");
        code.push_back("}");
    } catch (const std::exception& e) {
        code.clear();
        code.push_back("{");
        code.push_back(std::string("  \"error\": ") + nlohmann::json(std::string(e.what())).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
        code.push_back("}");
    } catch (...) {
        code.clear();
        code.push_back("{\"error\":\"failed to build data view\"}");
    }
    return code;
}

}  // namespace ks
