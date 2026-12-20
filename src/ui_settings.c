#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "ui_settings.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#else
#include <direct.h>
#include <windows.h>
#include <wchar.h>
#endif

/* Enum order is shared with ui_settings.h; keep both catalogs complete. */
static const char *const zh[UI_TEXT_COUNT] = {
    "文件", "构建", "帮助", "设置", "新建 C", "新建 C++",
    "打开文件…", "打开文件夹…", "保存", "关闭标签页", "构建并运行",
    "显示输出", "隐藏输出", "输出", "关于方寸", "方寸：C/C++ 单文件原型",
    "语言", "简体中文", "English", "主题", "跟随系统", "浅色", "深色",
    "打开 C/C++ 源文件", "C/C++ 源文件", "打开工作区文件夹", "保存 C/C++ 源文件",
    "工作区", "未打开文件夹", "打开文件夹…", "打开文件夹以浏览文件。",
    "未保存的文件", "关闭标签页", "未命名 main.c", "未命名 main.cpp",
    "打开的标签页过多（最多 %d 个）", "编辑器已达 256 KiB 上限", "已达文件夹层级上限",
    "无法读取文件夹", "无法读取工作区", "已达文件夹数量上限", "仅显示前 256 项",
    "仅支持编辑 .c 和 .cpp 文件", "打开或新建 C/C++ 源文件以开始。",
    "构建", "运行", "没有活动文件", "没有文件", "编译：%d", "运行：%d",
    "未保存的文件", "退出方寸前保存所有已修改文件？", "取消", "放弃并退出", "全部保存并退出",
    "关闭未保存的标签页？", "关闭前保存对此文件的修改？", "放弃修改", "保存并关闭",
    "已完成", "运行前请先保存当前 C/C++ 源文件", "文件或进程 I/O 失败",
    "文件已存在或在磁盘上发生变化，未覆盖", "源文件超出编辑器容量",
    "未找到编译器，请配置 FC_CC 或 FC_CXX", "编译或链接失败，未运行程序",
    "程序以非零状态退出", "超过 10 秒，操作超时", "此系统尚未实现构建/运行后端", "未知结果",
    "视图", "放大文字", "缩小文字", "恢复文字大小",
    "下一个标签页", "上一个标签页",
    "编译器设置", "C 编译器", "C++ 编译器", "应用"
};
static const char *const en[UI_TEXT_COUNT] = {
    "File", "Build", "Help", "Settings", "New C", "New C++",
    "Open File...", "Open Folder...", "Save", "Close Tab", "Build & Run",
    "Show Output", "Hide Output", "Output", "About Fangcun", "Fangcun: C/C++ single-file prototype",
    "Language", "简体中文", "English", "Theme", "Follow System", "Light", "Dark",
    "Open C/C++ source", "C/C++ source", "Open workspace folder", "Save C/C++ source",
    "EXPLORER", "No folder opened", "Open Folder...", "Open a folder to browse its files.",
    "Unsaved file", "Close tab", "Untitled main.c", "Untitled main.cpp",
    "Too many open tabs (limit %d)", "Editor limit reached (256 KiB)", "Folder depth limit reached",
    "Cannot read folder", "Cannot read workspace", "Folder limit reached", "Only the first 256 entries are shown",
    "Only .c and .cpp files can be edited", "Open or create a C/C++ source file to begin.",
    "Build", "Run", "No active file", "No file", "Compile: %d", "Run: %d",
    "Unsaved files", "Save all changed files before exiting Fangcun?", "Cancel", "Discard & Exit", "Save All & Exit",
    "Close unsaved tab?", "Save changes before closing this file?", "Discard", "Save & Close",
    "Completed", "Save the current C/C++ source before running", "File or process I/O failed",
    "File exists or changed on disk; no overwrite", "Source exceeds the editor capacity",
    "Compiler missing; configure FC_CC or FC_CXX", "Compilation or linking failed; program not run",
    "Program exited with nonzero status", "Timed out after 10 seconds", "This build/run backend is not implemented on this OS", "Unknown result",
    "View", "Increase Text Size", "Decrease Text Size", "Reset Text Size",
    "Next Tab", "Previous Tab",
    "Compiler Settings", "C Compiler", "C++ Compiler", "Apply"
};

const char *ui_text(ui_language language, ui_text_key key) {
    if ((unsigned)key >= UI_TEXT_COUNT) return "";
    return language == UI_EN ? en[key] : zh[key];
}

const char *ui_result_text(ui_language language, fc_result result) {
    const ui_text_key keys[] = { UI_RESULT_OK, UI_RESULT_INVALID, UI_RESULT_IO, UI_RESULT_CONFLICT,
        UI_RESULT_TOO_LARGE, UI_RESULT_TOOL_MISSING, UI_RESULT_COMPILE_FAILED,
        UI_RESULT_RUN_FAILED, UI_RESULT_TIMED_OUT, UI_RESULT_UNSUPPORTED };
    return (unsigned)result < sizeof keys / sizeof keys[0] ?
        ui_text(language, keys[result]) : ui_text(language, UI_RESULT_UNKNOWN);
}

ui_settings ui_default_settings(void) {
    ui_settings s = { UI_ZH_CN, UI_THEME_SYSTEM, "", "" };
    return s;
}

#ifdef _WIN32
static int wide_path(const char *path, wchar_t *out, int cap) {
    return path && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, cap) > 0;
}
static FILE *open_settings_file(const char *path, const wchar_t *mode) {
    wchar_t wide[FC_PATH_CAP];
    return wide_path(path, wide, FC_PATH_CAP) ? _wfopen(wide, mode) : NULL;
}
static int rename_settings_file(const char *temp, const char *path) {
    wchar_t from[FC_PATH_CAP], to[FC_PATH_CAP];
    return wide_path(temp, from, FC_PATH_CAP) && wide_path(path, to, FC_PATH_CAP) &&
        MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
static void remove_settings_file(const char *path) {
    wchar_t wide[FC_PATH_CAP];
    if (wide_path(path, wide, FC_PATH_CAP)) _wremove(wide);
}
#else
static FILE *open_settings_file(const char *path, const char *mode) { return fopen(path, mode); }
static int rename_settings_file(const char *temp, const char *path) { return rename(temp, path) == 0; }
static void remove_settings_file(const char *path) { remove(path); }
#endif

#ifdef _WIN32
#define UI_READ_MODE L"rb"
#define UI_WRITE_MODE L"wb"
#else
#define UI_READ_MODE "rb"
#define UI_WRITE_MODE "wb"
#endif

int ui_load_settings(const char *path, ui_settings *out) {
    if (!path || !out) return 0;
    *out = ui_default_settings();
    FILE *f = open_settings_file(path, UI_READ_MODE);
    if (!f) return 0;
    char data[FC_PATH_CAP * 2 + 64];
    size_t n = fread(data, 1, sizeof data - 1, f);
    int bad = ferror(f) || n >= sizeof data - 1;
    if (fclose(f)) bad = 1;
    if (bad) return 0;
    data[n] = 0;
    int language, theme, used = 0;
    char cc[FC_PATH_CAP], cxx[FC_PATH_CAP];
    cc[0] = cxx[0] = 0;
    if (sscanf(data, "fangcun-ui-v2 %d %d %4095s %4095s%n", &language, &theme, cc, cxx, &used) != 4 ||
        !used || data[used] || (language != UI_ZH_CN && language != UI_EN) ||
        (theme < UI_THEME_SYSTEM || theme > UI_THEME_DARK)) return 0;
    out->language = (ui_language)language;
    out->theme = (ui_theme)theme;
    snprintf(out->cc_path, sizeof out->cc_path, "%s", cc);
    snprintf(out->cxx_path, sizeof out->cxx_path, "%s", cxx);
    return 1;
}

int ui_save_settings(const char *path, ui_settings settings) {
    if (!path || (settings.language != UI_ZH_CN && settings.language != UI_EN) ||
        settings.theme < UI_THEME_SYSTEM || settings.theme > UI_THEME_DARK) return 0;
    size_t length = strlen(path);
    if (length > FC_PATH_CAP - 5) return 0;
    char temp[FC_PATH_CAP];
    memcpy(temp, path, length);
    memcpy(temp + length, ".tmp", 5);
    FILE *f = open_settings_file(temp, UI_WRITE_MODE);
    if (!f) return 0;
    int ok = fprintf(f, "fangcun-ui-v2 %d %d %s %s\n", settings.language, settings.theme,
                     settings.cc_path, settings.cxx_path) > 0;
    if (fclose(f)) ok = 0;
    if (!ok) { remove_settings_file(temp); return 0; }
    if (!rename_settings_file(temp, path)) { remove_settings_file(temp); return 0; }
    return 1;
}

int ui_settings_path(char *out, size_t cap) {
    if (!out || !cap) return 0;
#ifdef _WIN32
    const char *sep = "\\";
    wchar_t wide_home[FC_PATH_CAP];
    DWORD home_len = GetEnvironmentVariableW(L"APPDATA", wide_home, FC_PATH_CAP);
    if (!home_len || home_len >= FC_PATH_CAP) return 0;
    char home_utf8[FC_PATH_CAP];
    if (!WideCharToMultiByte(CP_UTF8, 0, wide_home, -1, home_utf8, FC_PATH_CAP, NULL, NULL)) return 0;
    const char *home = home_utf8;
#else
    const char *home = getenv("HOME");
    const char *sep = "/";
#endif
    if (!home || !*home) return 0;
    char dir[FC_PATH_CAP];
#ifdef _WIN32
    const char *prefix = "";
#else
    const char *prefix = ".";
#endif
    int n = snprintf(dir, sizeof dir, "%s%s%sfangcun", home, sep, prefix);
    if (n < 0 || n >= (int)sizeof dir) return 0;
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    if (!wide_path(dir, wide, FC_PATH_CAP)) return 0;
    if (_wmkdir(wide) && errno != EEXIST) return 0;
    DWORD attr = GetFileAttributesW(wide);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return 0;
#else
    if (mkdir(dir, 0700) && errno != EEXIST) return 0;
    struct stat st;
    if (stat(dir, &st) || !S_ISDIR(st.st_mode)) return 0;
#endif
    n = snprintf(out, cap, "%s%sui-settings.txt", dir, sep);
    return n > 0 && (size_t)n < cap;
}
