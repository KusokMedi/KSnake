#pragma once

#include <string>

namespace ks {

enum class SaveDialogStatus { Chosen, Cancelled, Unavailable };

struct SaveDialogResult {
    SaveDialogStatus status = SaveDialogStatus::Unavailable;
    std::string path;
};

// Показывает системный диалог сохранения файла. На Linux используются zenity
// или kdialog, на Windows — PowerShell SaveFileDialog. Если системный диалог
// недоступен, возвращается Unavailable: вызывающий код показывает запасной
// ввод пути прямо в игре. Cancelled означает, что пользователь закрыл диалог.
SaveDialogResult show_save_file_dialog(const std::string& title,
                                       const std::string& initial_path,
                                       const std::string& filter_name,
                                       const std::string& filter_pattern);

// Аналогично для выбора существующего файла (импорт).
SaveDialogResult show_open_file_dialog(const std::string& title,
                                       const std::string& initial_path,
                                       const std::string& filter_name,
                                       const std::string& filter_pattern);

}  // namespace ks
