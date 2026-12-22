#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "ui_settings.h"
#include "toolchain.h"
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
    "文件", "执行", "帮助", "工具", "C 文件", "C++ 文件", "打开文件…", "打开文件夹…", "保存", "关闭标签页", "构建并运行",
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
    "未检测到可用编译器；请在 工具 → 选项 中配置", "编译或链接失败，未运行程序",
    "程序以非零状态退出", "操作超时", "未找到 CMake；请在 工具 → 选项 中配置路径",
    "此系统尚未实现构建/运行后端", "未知结果",
    "视图", "放大文字", "缩小文字", "恢复文字大小",
    "下一个标签页", "上一个标签页",
    "选项", "C 编译器", "C++ 编译器", "应用",
    "静态库", "动态库", "项目名称",
    "名称以字母或下划线开头，仅含 ASCII 字母、数字、_、-，长度不超过 63，且不得为 Windows 保留名",
    "位置", "浏览…", "将创建的文件", "目标目录已存在",
    "请先选择位置", "创建", "已创建项目 %s", "构建项目",
    "库项目已构建；示例程序在 build/ 目录下", "项目目录名不是可运行的目标名，已仅构建",
    "CMake 路径（留空使用 FC_CMAKE 或 PATH）", "CMake 生成器（留空使用平台默认）",
    "配置：%d", "构建：%d",
    "可执行程序", "生成 main 与 CMake 配置，构建出一个可直接运行的程序，适合应用与练习",
    "代码库", "区分公开头文件与内部实现，构建为静态或动态库，供其他项目复用",
    "编译进使用它的程序，单文件即完整，部署最简单",
    "运行时单独加载，可被多个程序共享，便于独立升级",
    "C 与 C++ 模板均遵循 CMake 3.16 基线（C11 / C++17）",
    "窗口", "全部保存", "关闭全部标签页", "退出", "编译",
    "关闭全部标签页？", "关闭的某些标签页尚未保存，是否保存修改？",
    "放弃并关闭", "全部保存并关闭", "已保存全部文件",
    "编译器套件", "自动", "手动输入", "重新检测", "CMake",
    "新建…", "新建", "项目",
    "创建未命名的 main.c 标签页，适合练习、刷题和快速验证想法；保存时再选择位置。",
    "创建未命名的 main.cpp 标签页，适合小规模 C++ 练习；保存时再选择位置。",
    "模板内容",
    "外观", "工具链", "默认文字大小",
    "库类型",
    "方寸用这些工具编译和构建项目。平时保持「自动」即可；检测不到时再选择套件、手动输入，或添加搜索目录。",
    "搜索目录", "自动检测会额外扫描这些目录及其子目录（含各自的 bin）。",
    "添加目录…", "移除",
    "选择 C 编译器", "选择 C++ 编译器", "选择 CMake",
    "显示项目面板", "隐藏项目面板",
    "Git", "提交记录", "此文件夹不是 Git 仓库", "未检测到 Git，请安装后重试",
    "更改", "已暂存", "提交信息", "提交",
    "初始化 Git 仓库", "暂存全部", "推送", "拉取",
    "无更改", "没有需要提交的内容", "提交失败",
    "选择文件查看差异", "差异预览", "分支",
    "已修改", "新增", "已删除", "未跟踪",
    "选择 Git 可执行文件",
    "欢迎使用方寸", "新建一个项目，或打开已有文件夹开始编写 C/C++ 程序。",
    "搜索项目", "最近打开", "还没有最近打开的项目", "没有匹配的项目",
    "欢迎页", "从最近列表移除",
    "新建项目", "打开", "克隆仓库", "本地 C/C++ IDE", "或新建单文件直接开始：",
    "仓库 URL（HTTPS、SSH 或本地路径）", "克隆到", "克隆", "选择文件夹",
    "请输入仓库地址", "请先选择目标文件夹", "未检测到 Git；请先在 工具 → 选项 配置", "克隆失败",
    "目标文件夹已存在",
    "隐藏提交记录", "刷新提交记录", "隐藏提交面板",
    "Agent", "关闭 Agent", "输入消息…", "发送", "请先在 工具 → 选项 → 模型 中添加大模型并设为默认", "批准", "拒绝",
    "暂存的更改", "未追踪的文件", "暂存", "取消暂存", "全部取消暂存",
    "编辑器", "启动时打开上次项目", "默认编码", "UTF-8", "GBK",
    "默认换行符", "LF (Unix)", "CRLF (Windows)", "显示行号", "行 %d, 列 %d",
    "关闭文件夹", "关闭当前文件夹？", "关闭文件夹会一并关闭其中的标签页，未保存的修改将丢失。",
    "字体", "字号", "Tab 宽度", "使用 Tab 字符", "自动换行", "括号自动补全",
    "Tab 和缩进", "输入", "显示",
    "%d 空格", "Tab (%d)", "缩进设置…", "Sarasa Fixed SC（内置）",
    "Agent", "服务提供方", "Anthropic 官方", "OpenAI 官方", "OpenAI 兼容端点",
    "接口地址（自定义端点）", "API 密钥", "模型名称", "清除密钥",
    "密钥明文保存在安装目录 config/ 下，仅本机可见",
    "上下文窗口（token）", "已省略较早的 %d 条消息",
    "模型", "+ 添加模型", "显示名称", "默认", "设为默认", "编辑", "删除", "保存模型",
    "尚未添加大模型：添加并设为默认后即可对话",
    "模型校验失败：%s", "正在校验模型可用性，请稍候…",
    "正在克隆仓库…", "取消克隆", "正在取消…", "已取消"
};
static const char *const en[UI_TEXT_COUNT] = {
    "File", "Execute", "Help", "Tools", "C file", "C++ file",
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
    "No usable compiler detected; configure one in Tools > Options", "Compilation or linking failed; program not run",
    "Program exited with nonzero status", "Timed out", "CMake missing; configure its path in Tools > Options",
    "This build/run backend is not implemented on this OS", "Unknown result",
    "View", "Increase Text Size", "Decrease Text Size", "Reset Text Size",
    "Next Tab", "Previous Tab",
    "Options", "C Compiler", "C++ Compiler", "Apply",
    "Static library", "Shared library", "Project name",
    "Starts with a letter or underscore; ASCII letters, digits, _ and - only; at most 63 chars; not a Windows reserved name",
    "Location", "Browse...", "Files to be created", "Target directory already exists",
    "Choose a location first", "Create", "Project %s created", "Build Project",
    "Library project built; the example binary is under build/",
    "Directory name is not a runnable target; built only",
    "CMake path (empty = FC_CMAKE or PATH)", "CMake generator (empty = platform default)",
    "Configure: %d", "Build: %d",
    "Executable program", "Generates main and a CMake setup that builds one runnable program; suited to apps and exercises",
    "Code library", "Splits public headers from internal code and builds a static or shared library for reuse",
    "Compiled into the programs that use it; one file, simplest to deploy",
    "Loaded at runtime; shared across programs and upgradable independently",
    "Both templates target CMake 3.16 (C11 / C++17)",
    "Window", "Save All", "Close All Tabs", "Exit", "Compile",
    "Close all tabs?", "Some tabs to close are unsaved; save their changes?",
    "Discard & Close", "Save All & Close", "All files saved",
    "Compiler suite", "Automatic", "Manual input", "Rescan", "CMake",
    "New...", "New", "Project",
    "An untitled main.c tab for exercises and quick experiments; pick a location when saving.",
    "An untitled main.cpp tab for small C++ exercises; pick a location when saving.",
    "Template",
    "Appearance", "Toolchain", "Default Text Size",
    "Library Type",
    "Fangcun builds with these tools. Keep Automatic normally; pick a suite, type a path, or add a search folder when nothing is found.",
    "Search Folders", "Detection also scans these folders and their subfolders (each one's bin).",
    "Add Folder...", "Remove",
    "Choose the C compiler", "Choose the C++ compiler", "Choose CMake",
    "Show Project Panel", "Hide Project Panel",
    "Git", "Commit Log", "This folder is not a Git repository", "Git not found; install it and retry",
    "Changes", "Staged", "Commit message", "Commit",
    "Initialize Git Repository", "Stage All", "Push", "Pull",
    "No changes", "Nothing to commit", "Commit failed",
    "Select file to view diff", "Diff", "Branch",
    "Modified", "Added", "Deleted", "Untracked",
    "Choose Git executable",
    "Welcome to Fangcun", "Create a new project, or open an existing folder to start coding in C/C++.",
    "Search projects", "Recent", "No recent projects yet", "No matching projects",
    "Welcome", "Remove from recent",
    "New Project", "Open", "Clone Repository", "Local C/C++ IDE", "Or start with a single file:",
    "Repository URL (HTTPS, SSH or local path)", "Clone into", "Clone", "Choose folder",
    "Enter a repository URL first", "Choose a destination folder first", "Git not detected; configure it in Tools > Options first", "Clone failed",
    "The destination folder already exists",
    "Hide commit log", "Refresh commit log", "Hide commit panel",
    "Agent", "Close Agent", "Type a message...", "Send", "Add a model and set it as default first (Tools > Options > Models)", "Approve", "Reject",
    "Staged Changes", "Untracked Files", "Stage Changes", "Unstage Changes", "Unstage All Changes",
    "Editor", "Open last project on startup", "Default Encoding", "UTF-8", "GBK",
    "Default Line Ending", "LF (Unix)", "CRLF (Windows)", "Show Line Numbers", "Ln %d, Col %d",
    "Close Folder", "Close the current folder?",
    "Closing the folder also closes its tabs; unsaved changes will be lost.",
    "Font", "Font size", "Tab width", "Use tab character", "Soft wrap", "Auto-close brackets",
    "Tabs and Indents", "Input", "Display",
    "%d spaces", "Tab (%d)", "Configure Indents…", "Sarasa Fixed SC (bundled)",
    "Agent", "Provider", "Anthropic", "OpenAI", "OpenAI-compatible endpoint",
    "Endpoint URL (custom endpoint)", "API key", "Model", "Clear key",
    "The key is stored in plain text under the install directory's config/; visible on this machine only",
    "Context window (tokens)", "Omitted %d earlier messages",
    "Models", "+ Add model", "Display name", "Default", "Set as default", "Edit", "Delete", "Save model",
    "No model configured: add one and set it as default to start chatting",
    "Model check failed: %s", "Checking model availability, please wait…",
    "Cloning repository…", "Cancel clone", "Cancelling…", "Cancelled"
};

const char *ui_text(ui_language language, ui_text_key key) {
    if ((unsigned)key >= UI_TEXT_COUNT) return "";
    return language == UI_EN ? en[key] : zh[key];
}

const char *ui_result_text(ui_language language, fc_result result) {
    const ui_text_key keys[] = { UI_RESULT_OK, UI_RESULT_INVALID, UI_RESULT_IO, UI_RESULT_CONFLICT,
        UI_RESULT_TOO_LARGE, UI_RESULT_TOOL_MISSING, UI_RESULT_COMPILE_FAILED,
        UI_RESULT_RUN_FAILED, UI_RESULT_TIMED_OUT, UI_RESULT_CMAKE_MISSING, UI_RESULT_UNSUPPORTED,
        UI_RESULT_CANCELLED };
    return (unsigned)result < sizeof keys / sizeof keys[0] ?
        ui_text(language, keys[result]) : ui_text(language, UI_RESULT_UNKNOWN);
}

ui_settings ui_default_settings(void) {
    ui_settings s;
    memset(&s, 0, sizeof s);
    s.language = UI_ZH_CN;
    s.theme = UI_THEME_SYSTEM;
    s.open_last_project = 1;
    s.show_line_numbers = 1;
    s.font_size = 13;
    s.tab_size = 4;
    s.soft_wrap = 1;
    s.auto_close_brackets = 1;
    s.default_model = -1;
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

/* Line-based cursor for the v3 file format; strips a trailing CR. */
static char *next_line(char **cursor) {
    char *start = *cursor;
    if (!start || !*start) return NULL;
    char *nl = strchr(start, '\n');
    if (nl) { *nl = 0; *cursor = nl + 1; }
    else *cursor = start + strlen(start);
    size_t len = strlen(start);
    if (len && start[len - 1] == '\r') start[len - 1] = 0;
    return start;
}

int ui_load_settings(const char *path, ui_settings *out) {
    if (!path || !out) return 0;
    *out = ui_default_settings();
    FILE *f = open_settings_file(path, UI_READ_MODE);
    if (!f) return 0;
    char data[FC_PATH_CAP * 4 + 128];
    size_t n = fread(data, 1, sizeof data - 1, f);
    int bad = ferror(f) || n >= sizeof data - 1;
    if (fclose(f)) bad = 1;
    if (bad) return 0;
    data[n] = 0;

    /* v4: values..generator. v5: + toolchain dirs. v6: + git line and dirs.
       v7: + trailing recent-folder lines. v8: + editor behavior line.
       v9: + font family line. v10: + four Agent configuration lines.
       v11: + Agent context window line. v12: Agent lines become a model list
       ("count default" line plus six lines per model); v10/v11 upgrade by
       migrating the single Agent config into one model entry. */
    char *cursor = data;
    char *header = next_line(&cursor);
    int ver = 0;
    if (header && !strcmp(header, "fangcun-ui-v4")) ver = 4;
    else if (header && !strcmp(header, "fangcun-ui-v5")) ver = 5;
    else if (header && (!strcmp(header, "fangcun-ui-v6") || !strcmp(header, "fangcun-ui-v7")))
        ver = 6;
    else if (header && !strcmp(header, "fangcun-ui-v8")) ver = 7;
    else if (header && !strcmp(header, "fangcun-ui-v9")) ver = 8;
    else if (header && !strcmp(header, "fangcun-ui-v10")) ver = 9;
    else if (header && !strcmp(header, "fangcun-ui-v11")) ver = 10;
    else if (header && !strcmp(header, "fangcun-ui-v12")) ver = 11;
    if (ver) {
        char *values = next_line(&cursor);
        char *cc = next_line(&cursor);
        char *cxx = next_line(&cursor);
        char *cmake = next_line(&cursor);
        char *git = "";
        if (ver >= 6) {
            git = next_line(&cursor);
            if (!git) return 0;
        }
        char *generator = next_line(&cursor);
        if (!values || !cc || !cxx || !cmake || !generator) return 0;
        int language, theme, zoom;
        if (sscanf(values, "%d %d %d", &language, &theme, &zoom) != 3 ||
            (language != UI_ZH_CN && language != UI_EN) ||
            (theme < UI_THEME_SYSTEM || theme > UI_THEME_DARK) ||
            zoom < -3 || zoom > 5) return 0;
        if (strlen(cc) >= FC_PATH_CAP || strlen(cxx) >= FC_PATH_CAP ||
            strlen(cmake) >= FC_PATH_CAP || strlen(git) >= FC_PATH_CAP ||
            strlen(generator) >= UI_GENERATOR_MAX) return 0;
        out->language = (ui_language)language;
        out->theme = (ui_theme)theme;
        out->text_zoom = zoom;
        snprintf(out->cc_path, sizeof out->cc_path, "%s", cc);
        snprintf(out->cxx_path, sizeof out->cxx_path, "%s", cxx);
        snprintf(out->cmake_path, sizeof out->cmake_path, "%s", cmake);
        snprintf(out->git_path, sizeof out->git_path, "%s", git);
        snprintf(out->generator, sizeof out->generator, "%s", generator);
        if (ver >= 7) {
            char *editor = next_line(&cursor);
            int open_last, enc, eol, linen, fsize = 13, tabw = 4, utab = 0, wrap = 1, autoc = 1;
            if (!editor) return 0;
            int got = sscanf(editor, "%d %d %d %d %d %d %d %d %d", &open_last, &enc, &eol, &linen,
                             &fsize, &tabw, &utab, &wrap, &autoc);
            if (got < 4 || got == 5 || got == 6 || got == 7 || got == 8 ||
                open_last < 0 || open_last > 1 || enc < 0 || enc > 1 ||
                eol < 0 || eol > 1 || linen < 0 || linen > 1) return 0;
            if (got == 9 && (fsize < 6 || fsize > 72 || tabw < 1 || tabw > 16 ||
                utab < 0 || utab > 1 || wrap < 0 || wrap > 1 || autoc < 0 || autoc > 1)) return 0;
            out->open_last_project = open_last;
            out->default_encoding = enc;
            out->default_eol = eol;
            out->show_line_numbers = linen;
            if (got == 9) {
                out->font_size = fsize;
                out->tab_size = tabw;
                out->use_tabs = utab;
                out->soft_wrap = wrap;
                out->auto_close_brackets = autoc;
            }
            if (ver >= 8) {
                char *family = next_line(&cursor);
                if (!family || strlen(family) >= sizeof out->font_family) return 0;
                snprintf(out->font_family, sizeof out->font_family, "%s", family);
            }
            if (ver == 9 || ver == 10) {
                /* v10/v11 single-Agent config: migrate into one model entry. */
                char *provider_line = next_line(&cursor);
                char *base = next_line(&cursor);
                char *key = next_line(&cursor);
                char *model = next_line(&cursor);
                int cw = 0;
                if (!provider_line || !base || !key || !model) return 0;
                int provider;
                if (sscanf(provider_line, "%d", &provider) != 1 ||
                    provider < FC_AGENT_NONE || provider > FC_AGENT_CUSTOM) return 0;
                if (strlen(base) >= sizeof out->models[0].base_url ||
                    strlen(key) >= sizeof out->models[0].api_key ||
                    strlen(model) >= sizeof out->models[0].model) return 0;
                if (ver >= 10) {
                    char *ctx = next_line(&cursor);
                    if (!ctx || sscanf(ctx, "%d", &cw) != 1 ||
                        cw < 0 || cw > 100000000) return 0;
                }
                if (provider != FC_AGENT_NONE) {
                    fc_model *m = &out->models[0];
                    memset(m, 0, sizeof *m);
                    snprintf(m->name, sizeof m->name, "%s", model[0] ? model : "Agent");
                    m->provider = (fc_agent_provider)provider;
                    snprintf(m->base_url, sizeof m->base_url, "%s", base);
                    snprintf(m->api_key, sizeof m->api_key, "%s", key);
                    snprintf(m->model, sizeof m->model, "%s", model);
                    m->context_window = cw;
                    out->model_count = 1;
                    out->default_model = 0;
                }
            } else if (ver >= 11) {
                /* v12: "count default" line, then six lines per model. */
                char *counts = next_line(&cursor);
                int count = 0, def = -1;
                if (!counts || sscanf(counts, "%d %d", &count, &def) != 2 ||
                    count < 0 || count > FC_MODEL_MAX ||
                    (count == 0 && def != -1) ||
                    (count > 0 && (def < 0 || def >= count))) return 0;
                for (int i = 0; i < count; i++) {
                    char *name = next_line(&cursor);
                    char *pl = next_line(&cursor);
                    char *base = next_line(&cursor);
                    char *key = next_line(&cursor);
                    char *model = next_line(&cursor);
                    char *ctxl = next_line(&cursor);
                    int provider = 0, cw = 0;
                    if (!name || !pl || !base || !key || !model || !ctxl ||
                        sscanf(pl, "%d", &provider) != 1 ||
                        sscanf(ctxl, "%d", &cw) != 1 ||
                        provider < FC_AGENT_ANTHROPIC || provider > FC_AGENT_CUSTOM ||
                        cw < 0 || cw > 100000000 ||
                        strlen(name) >= sizeof out->models[0].name ||
                        strlen(base) >= sizeof out->models[0].base_url ||
                        strlen(key) >= sizeof out->models[0].api_key ||
                        strlen(model) >= sizeof out->models[0].model) return 0;
                    fc_model *m = &out->models[i];
                    memset(m, 0, sizeof *m);
                    snprintf(m->name, sizeof m->name, "%s", name);
                    m->provider = (fc_agent_provider)provider;
                    snprintf(m->base_url, sizeof m->base_url, "%s", base);
                    snprintf(m->api_key, sizeof m->api_key, "%s", key);
                    snprintf(m->model, sizeof m->model, "%s", model);
                    m->context_window = cw;
                }
                out->model_count = count;
                out->default_model = count ? def : -1;
            }
        }
        if (ver >= 5) {
            for (int i = 0; i < FC_TOOLCHAIN_DIRS_MAX; i++) {
                char *folder = next_line(&cursor);
                if (!folder) break;
                if (strlen(folder) >= FC_PATH_CAP) return 0;
                snprintf(out->toolchain_dirs[i], sizeof out->toolchain_dirs[i], "%s", folder);
            }
        }
        /* Trailing recent-folder lines (v7); older files simply have none. */
        for (int i = 0; i < FC_RECENT_MAX; i++) {
            char *folder = next_line(&cursor);
            if (!folder || !*folder) break;
            if (strlen(folder) >= FC_PATH_CAP) return 0;
            snprintf(out->recent_folders[i], sizeof out->recent_folders[i], "%s", folder);
            out->recent_count = i + 1;
        }
        return 1;
    }

    /* v3 (no zoom field) upgrades with the default 0. */
    if (header && !strcmp(header, "fangcun-ui-v3")) {
        char *values = next_line(&cursor);
        char *cc = next_line(&cursor);
        char *cxx = next_line(&cursor);
        char *cmake = next_line(&cursor);
        char *generator = next_line(&cursor);
        if (!values || !cc || !cxx || !cmake || !generator) return 0;
        int language, theme;
        if (sscanf(values, "%d %d", &language, &theme) != 2 ||
            (language != UI_ZH_CN && language != UI_EN) ||
            (theme < UI_THEME_SYSTEM || theme > UI_THEME_DARK)) return 0;
        if (strlen(cc) >= FC_PATH_CAP || strlen(cxx) >= FC_PATH_CAP ||
            strlen(cmake) >= FC_PATH_CAP || strlen(generator) >= UI_GENERATOR_MAX) return 0;
        out->language = (ui_language)language;
        out->theme = (ui_theme)theme;
        snprintf(out->cc_path, sizeof out->cc_path, "%s", cc);
        snprintf(out->cxx_path, sizeof out->cxx_path, "%s", cxx);
        snprintf(out->cmake_path, sizeof out->cmake_path, "%s", cmake);
        snprintf(out->generator, sizeof out->generator, "%s", generator);
        return 1;
    }

    /* v2 (single line, no cmake/generator) upgrades with empty new fields. */
    int language, theme, used = 0;
    char cc[FC_PATH_CAP], cxx[FC_PATH_CAP];
    cc[0] = cxx[0] = 0;
    if (sscanf(data, "fangcun-ui-v2 %d %d %4095s %4095s%n", &language, &theme, cc, cxx, &used) != 4 ||
        !used || data[used] ||
        (language != UI_ZH_CN && language != UI_EN) ||
        (theme < UI_THEME_SYSTEM || theme > UI_THEME_DARK)) return 0;
    out->language = (ui_language)language;
    out->theme = (ui_theme)theme;
    snprintf(out->cc_path, sizeof out->cc_path, "%s", cc);
    snprintf(out->cxx_path, sizeof out->cxx_path, "%s", cxx);
    return 1;
}

int ui_save_settings(const char *path, ui_settings settings) {
    if (!path || (settings.language != UI_ZH_CN && settings.language != UI_EN) ||
        settings.theme < UI_THEME_SYSTEM || settings.theme > UI_THEME_DARK ||
        settings.text_zoom < -3 || settings.text_zoom > 5 ||
        settings.font_size < 6 || settings.font_size > 72 ||
        settings.tab_size < 1 || settings.tab_size > 16 ||
        settings.use_tabs < 0 || settings.use_tabs > 1 ||
        settings.soft_wrap < 0 || settings.soft_wrap > 1 ||
        settings.auto_close_brackets < 0 || settings.auto_close_brackets > 1 ||
        strchr(settings.font_family, '\n') || strchr(settings.font_family, '\r')) return 0;
    if (strchr(settings.cc_path, '\n') || strchr(settings.cxx_path, '\n') ||
        strchr(settings.cmake_path, '\n') || strchr(settings.git_path, '\n') ||
        strchr(settings.generator, '\n')) return 0;
    if (settings.model_count < 0 || settings.model_count > FC_MODEL_MAX ||
        settings.default_model >= settings.model_count ||
        settings.default_model < (settings.model_count ? 0 : -1)) return 0;
    for (int i = 0; i < settings.model_count; i++) {
        const fc_model *m = &settings.models[i];
        if (m->provider < FC_AGENT_ANTHROPIC || m->provider > FC_AGENT_CUSTOM) return 0;
        if (m->context_window < 0 || m->context_window > 100000000) return 0;
        if (strchr(m->name, '\n') || strchr(m->base_url, '\n') ||
            strchr(m->api_key, '\n') || strchr(m->model, '\n')) return 0;
    }
    for (int i = 0; i < FC_TOOLCHAIN_DIRS_MAX; i++)
        if (strchr(settings.toolchain_dirs[i], '\n')) return 0;
    for (int i = 0; i < settings.recent_count; i++)
        if (strchr(settings.recent_folders[i], '\n')) return 0;
    size_t length = strlen(path);
    if (length > FC_PATH_CAP - 5) return 0;
    char temp[FC_PATH_CAP];
    memcpy(temp, path, length);
    memcpy(temp + length, ".tmp", 5);
    FILE *f = open_settings_file(temp, UI_WRITE_MODE);
    if (!f) return 0;
    int ok = fprintf(f, "fangcun-ui-v12\n%d %d %d\n%s\n%s\n%s\n%s\n%s\n%d %d %d %d %d %d %d %d %d\n%s\n",
                     settings.language,
                     settings.theme, settings.text_zoom, settings.cc_path, settings.cxx_path,
                     settings.cmake_path, settings.git_path, settings.generator,
                     settings.open_last_project, settings.default_encoding,
                     settings.default_eol, settings.show_line_numbers,
                     settings.font_size, settings.tab_size, settings.use_tabs,
                     settings.soft_wrap, settings.auto_close_brackets,
                     settings.font_family) > 0;
    ok = ok && fprintf(f, "%d %d\n", settings.model_count,
                       settings.model_count ? settings.default_model : -1) > 0;
    for (int i = 0; ok && i < settings.model_count; i++)
        ok = fprintf(f, "%s\n%d\n%s\n%s\n%s\n%d\n", settings.models[i].name,
                     (int)settings.models[i].provider, settings.models[i].base_url,
                     settings.models[i].api_key, settings.models[i].model,
                     settings.models[i].context_window) > 0;
    for (int i = 0; ok && i < FC_TOOLCHAIN_DIRS_MAX; i++)
        ok = fprintf(f, "%s\n", settings.toolchain_dirs[i]) > 0;
    for (int i = 0; ok && i < settings.recent_count; i++)
        ok = fprintf(f, "%s\n", settings.recent_folders[i]) > 0;
    if (fclose(f)) ok = 0;
    if (!ok) { remove_settings_file(temp); return 0; }
    if (!rename_settings_file(temp, path)) { remove_settings_file(temp); return 0; }
    return 1;
}

void ui_note_recent_folder(ui_settings *s, const char *path) {
    if (!s || !path || !*path) return;
    int existing = -1;
    for (int i = 0; i < s->recent_count; i++)
        if (!strcmp(s->recent_folders[i], path)) { existing = i; break; }
    if (existing >= 0) {
        if (existing == 0) return;
        char tmp[FC_PATH_CAP];
        snprintf(tmp, sizeof tmp, "%s", s->recent_folders[existing]);
        for (int i = existing; i > 0; i--)
            snprintf(s->recent_folders[i], sizeof s->recent_folders[i], "%s", s->recent_folders[i - 1]);
        snprintf(s->recent_folders[0], FC_PATH_CAP, "%s", tmp);
        return;
    }
    if (s->recent_count >= FC_RECENT_MAX) {
        for (int i = FC_RECENT_MAX - 1; i > 0; i--)
            snprintf(s->recent_folders[i], sizeof s->recent_folders[i], "%s", s->recent_folders[i - 1]);
    } else {
        for (int i = s->recent_count; i > 0; i--)
            snprintf(s->recent_folders[i], sizeof s->recent_folders[i], "%s", s->recent_folders[i - 1]);
        s->recent_count++;
    }
    snprintf(s->recent_folders[0], FC_PATH_CAP, "%s", path);
}

static int ensure_dir(const char *dir) {
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    if (!wide_path(dir, wide, FC_PATH_CAP)) return 0;
    if (_wmkdir(wide) && errno != EEXIST) return 0;
    DWORD attr = GetFileAttributesW(wide);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    if (mkdir(dir, 0700) && errno != EEXIST) return 0;
    struct stat st;
    return !stat(dir, &st) && S_ISDIR(st.st_mode);
#endif
}

int ui_settings_path(char *out, size_t cap) {
    if (!out || !cap) return 0;
    char install[FC_PATH_CAP];
    if (!fc_install_dir(install, sizeof install)) return 0;
    char dir[FC_PATH_CAP];
    int n = snprintf(dir, sizeof dir, "%sconfig", install);
    if (n < 0 || n >= (int)sizeof dir) return 0;
    if (!ensure_dir(dir)) return 0;
#ifdef _WIN32
    n = snprintf(out, cap, "%s\\ui-settings.txt", dir);
#else
    n = snprintf(out, cap, "%s/ui-settings.txt", dir);
#endif
    return n > 0 && (size_t)n < cap;
}

/* Pre-install-dir location, used once to carry existing settings over. */
static int legacy_settings_path(char *out, size_t cap) {
#ifdef _WIN32
    wchar_t wide_home[FC_PATH_CAP];
    DWORD home_len = GetEnvironmentVariableW(L"APPDATA", wide_home, FC_PATH_CAP);
    if (!home_len || home_len >= FC_PATH_CAP) return 0;
    char home_utf8[FC_PATH_CAP];
    if (!WideCharToMultiByte(CP_UTF8, 0, wide_home, -1, home_utf8, FC_PATH_CAP, NULL, NULL)) return 0;
    int n = snprintf(out, cap, "%s\\fangcun\\ui-settings.txt", home_utf8);
#else
    const char *home = getenv("HOME");
    if (!home || !*home) return 0;
    int n = snprintf(out, cap, "%s/.fangcun/ui-settings.txt", home);
#endif
    return n > 0 && (size_t)n < cap;
}

int ui_load_settings_migrating(const char *path, ui_settings *out) {
    if (!path || !out) return 0;
    if (ui_load_settings(path, out)) return 1;
    char legacy[FC_PATH_CAP];
    if (!legacy_settings_path(legacy, sizeof legacy)) return 0;
    if (!ui_load_settings(legacy, out)) return 0;
    ui_save_settings(path, *out);   /* best effort; exit-time save retries */
    return 1;
}
