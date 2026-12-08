#pragma once

#include <string>
#include <vector>

namespace naag {
namespace meta {

inline const std::vector<std::string>& controlKeywords() {
    static const std::vector<std::string> k = {
        "shuru", "khatam", "maan_lo", "agar", "toh", "nahi_to", "warna", "jab_tak",
        "har_ek", "in", "bas_kar", "rok_do", "agla", "aage_badho",
        "kaam", "wapas", "try", "koshish", "pakdo"
    };
    return k;
}

inline const std::vector<std::string>& builtinFunctions() {
    static const std::vector<std::string> k = {
        "dikha", "dikhao", "puch", "pucho", "lao", "number", "text", "lambai", "jodo",
        "random_num", "bar_bar", "ruko", "saaf_karo", "sort_karo"
    };
    return k;
}

inline const std::vector<std::string>& constLogicKeywords() {
    static const std::vector<std::string> k = {
        "sahi", "galat", "khali", "and", "or", "not"
    };
    return k;
}

inline const std::vector<std::string>& stdlibModules() {
    static const std::vector<std::string> k = {
        "math_box", "file_box", "table", "web", "game", "ml_box",
        "ai_box", "json_box", "system", "text_box", "awaz", "hardware", "ffi_box", "task_box"
    };
    return k;
}

inline const std::vector<std::string>& stdlibFunctions() {
    static const std::vector<std::string> k = {
        // math_box
        "total", "average", "sabse_bada", "sabse_chhota", "power", "root",
        // file_box
        "file_padho", "file_likho", "file_jodo", "script_path",
        // table
        "csv_kholo", "rows_gino", "filter_bada", "table_dikhao", "csv_save",
        // web
        "page_banao", "heading", "para", "button", "static_folder",
        "html_bhejo", "json_bhejo", "route_get", "route_post",
        "site_chalao", "http_get", "http_post",
        // json_box
        "json_padho", "json_likho",
        // system
        "chalao", "files_dikhao", "file_hai", "folder_banao", "samay", "env_pucho",
        // text_box
        "tukde", "jod_do", "badlo", "dhundo", "chhota", "bada", "saaf_text",
        // ml_box
        "train_regression", "predict_regression", "train_knn", "predict_knn",
        "kmeans_cluster", "neural_banao", "neural_train", "neural_predict",
        // ai_box
        "ai_local_pucho", "ai_gemini_pucho",
        // awaz
        "bolo", "awaz_bajao", "beep",
        // hardware
        "serial_kholo", "serial_likho", "serial_padho", "serial_band",
        // ffi_box
        "ffi_open", "ffi_bind", "ffi_call", "ffi_close",
        // task_box
        "task_spawn", "task_wait", "task_done", "task_cancel"
    };
    return k;
}

} // namespace meta
} // namespace naag
