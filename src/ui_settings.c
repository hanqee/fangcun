#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "ui_settings.h"
#include "toolchain.h"
#include "log.h"
#include "cJSON.h"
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
    "自动", "手动输入", "重新检测", "CMake",
    "新建…", "新建", "项目",
    "创建未命名的 main.c 标签页，适合练习、刷题和快速验证想法；保存时再选择位置。",
    "创建未命名的 main.cpp 标签页，适合小规模 C++ 练习；保存时再选择位置。",
    "模板内容",
    "外观", "工具链", "默认文字大小",
    "库类型",
    "方寸C 用这些工具编译和构建项目。指定编译器安装目录（如 C:\\mingw64）后自动探测其中的 gcc、g++、make；留空则按 内置目录 → 环境变量 PATH → 常见安装位置 检测。",
    "选择 CMake",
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
    "正在克隆仓库…", "取消克隆", "正在取消…", "已取消",
    "开发者", "开发者模式已开启，诊断日志写入 logs/fangcun.log", "开发者模式已关闭",
    "再点 %d 次开启开发者模式", "日志级别",
    "错误", "警告", "信息", "调试", "打开日志位置", "关闭开发者模式",
    "Markdown 文件", "未命名 Markdown",
    "创建未命名的 Markdown 标签页，适合写笔记、README 与说明文档；保存时再选择位置。",
    "预览",
    "+ 图片", "支持拖入或添加图片（png/jpg/gif/webp，单张不超过 4MB，最多 3 张）",
    "每条消息最多 3 张图片", "图片超过 4MB 上限",
    "无法作为图片读取（格式不支持或文件损坏）", "这张图片已经附加过了",
    "%d 张图片读取失败，已跳过", "查看图片",
    "模型",
    "保存工作区状态",
    "方寸C 将在项目目录创建 .fangcun/ 保存布局与打开的文件。是否把 .fangcun/ 加入 .gitignore？",
    "加入 .gitignore", "不加入",
    "保存会话", "新会话", "历史会话", "删除会话",
    "会话已保存", "会话已恢复", "会话已删除",
    "当前 Agent 后端不支持会话持久化", "会话操作失败（详见日志）",
    "刷新工作区", "启动",
    "打开", "复制绝对路径", "在文件管理器中显示", "在文件管理器中打开", "刷新",
    "已复制路径", "无法在文件管理器中显示该位置",
    "新建文件…", "新建文件夹…", "重命名…", "删除",
    "新建文件", "新建文件夹", "重命名",
    "重命名", "名称", "输入名称",
    "位置：%s", "当前名称：%s",
    "删除", "确定要永久删除文件“%s”吗？此操作无法撤销。",
    "确定要永久删除文件夹“%s”及其全部内容吗？此操作无法撤销。",
    "%d 个已打开的标签页将同时关闭。", "其中有 %d 个未保存的修改将丢失。",
    "名称不能为空", "名称不能是 . 或 ..", "名称包含不允许的字符",
    "名称不能以空格开头或结尾，也不能以点结尾", "该名称为系统保留名称",
    "名称过长（最多 255 字节）", "同名文件或文件夹已存在", "文件操作失败",
    "路径无效或超出当前工作区",
    "方寸智能体", "新建任务", "历史任务", "搜索任务",
    "暂无已保存的会话", "输入关键词筛选会话", "没有匹配的会话",
    "复制相对路径",
    "运行", "编译", "运行参数",
    "C 编译参数", "C++ 编译参数", "链接库",
    "命令行参数", "工作目录", "环境变量",
    "附加到编译命令的空格分隔参数；留空保持默认", "传给程序的空格分隔参数",
    "留空：单文件取源文件目录，项目取项目目录", "NAME=value，多条用分号分隔；留空继承当前环境",
    "关闭",
    "编译器目录", "选择编译器目录", "探测结果", "留空＝自动（环境变量 → 常见安装目录）"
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
    "Automatic", "Manual input", "Rescan", "CMake",
    "New...", "New", "Project",
    "An untitled main.c tab for exercises and quick experiments; pick a location when saving.",
    "An untitled main.cpp tab for small C++ exercises; pick a location when saving.",
    "Template",
    "Appearance", "Toolchain", "Default Text Size",
    "Library Type",
    "Fangcun builds with these tools. Point it at a compiler install folder (e.g. C:\\mingw64) and it detects gcc, g++ and make inside; leave it empty to scan bundled dir, then PATH, then common locations.",
    "Choose CMake",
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
    "Cloning repository…", "Cancel clone", "Cancelling…", "Cancelled",
    "Developer", "Developer mode is on; the diagnostic log is written to logs/fangcun.log",
    "Developer mode is off",
    "%d more clicks to enable developer mode", "Log Level",
    "Error", "Warn", "Info", "Debug", "Open Log Folder", "Disable developer mode",
    "Markdown file", "Untitled Markdown",
    "An untitled Markdown tab for notes, READMEs and documentation; pick a location when saving.",
    "Preview",
    "+ Image", "Drop or add image files (png/jpg/gif/webp, up to 4MB each, max 3)",
    "Up to 3 images per message", "Image exceeds the 4MB limit",
    "Cannot be read as an image (unsupported or corrupt)", "This image is already attached",
    "Skipped %d unreadable image(s)", "View Image",
    "Model",
    "Save Workspace State",
    "Fangcun C creates .fangcun/ in the project folder to store layout and open files. Add .fangcun/ to .gitignore?",
    "Add to .gitignore", "Keep as is",
    "Save Session", "New Session", "Saved Sessions", "Delete Session",
    "Session saved", "Session restored", "Session deleted",
    "The current Agent backend does not support session persistence",
    "Session operation failed (see log)",
    "Refresh workspace",
    "Startup",
    "Open", "Copy Absolute Path", "Reveal in File Manager", "Open in File Manager", "Refresh",
    "Path copied", "Could not reveal the location in the file manager",
    "New File...", "New Folder...", "Rename...", "Delete",
    "New File", "New Folder", "Rename",
    "Rename", "Name", "Enter a name",
    "Location: %s", "Current name: %s",
    "Delete", "Permanently delete file \"%s\"? This cannot be undone.",
    "Permanently delete folder \"%s\" and everything inside? This cannot be undone.",
    "%d open tabs will be closed.", "%d unsaved changes will be lost.",
    "Name cannot be empty", "Name cannot be . or ..", "Name contains invalid characters",
    "Name cannot start or end with a space, or end with a dot",
    "This name is reserved by the system", "Name is too long (up to 255 bytes)",
    "A file or folder with this name already exists", "File operation failed",
    "The path is invalid or outside the current workspace",
    "Fangcun Agent", "New Task", "Task History", "Search Tasks",
    "No saved sessions yet", "Filter sessions by keyword", "No matching sessions",
    "Copy Relative Path",
    "Run", "Compile", "Runtime",
    "C compiler flags", "C++ compiler flags", "Link libraries",
    "Command-line arguments", "Working directory", "Environment variables",
    "Space-separated flags appended to the compile command; empty keeps the defaults",
    "Space-separated arguments passed to the program",
    "Empty: single file uses the source folder, projects use the project folder",
    "NAME=value pairs separated by ';'; empty inherits the current environment",
    "Close",
    "Compiler Folder", "Choose the compiler folder", "Detected Tools", "Empty = auto (PATH → common install folders)"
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
    s.log_level = 2; /* FC_LOG_INFO */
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

/* JSON enum catalogs; index order matches the enums in ui_settings.h. */
static const char *const ui_lang_names[2] = { "zh-CN", "en" };
static const char *const ui_theme_names[3] = { "system", "light", "dark" };
static const char *const ui_provider_names[3] = { "anthropic", "openai", "custom" };
static const char *const ui_encoding_names[2] = { "utf8", "gbk" };
static const char *const ui_eol_names[2] = { "lf", "crlf" };
static const char *const ui_log_level_names[4] = { "error", "warn", "info", "debug" };

/* Whole-file read into a malloc'd NUL-terminated buffer; NULL on missing,
   I/O error or oversize. The caller frees. */
static char *read_settings_text(const char *path) {
    FILE *f = open_settings_file(path, UI_READ_MODE);
    if (!f) return NULL;
    enum { UI_FILE_MAX = 262144 };
    char *data = malloc(UI_FILE_MAX + 1);
    if (!data) { fclose(f); return NULL; }
    size_t n = fread(data, 1, UI_FILE_MAX, f);
    int bad = ferror(f) || n >= (size_t)UI_FILE_MAX;
    if (fclose(f)) bad = 1;
    if (bad) { free(data); return NULL; }
    data[n] = 0;
    return data;
}

/* Legacy line format, headers v2..v12. Kept for one-time migration. */
static int ui_load_txt_text(char *data, ui_settings *out) {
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

/* Field readers: absent keys keep the default already in *out; a present key
   must match the expected type and range or the whole file is rejected. */
static int json_string(const cJSON *obj, const char *key, char *out, size_t cap) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it) return 1;
    if (!cJSON_IsString(it) || strlen(it->valuestring) >= cap) return 0;
    memcpy(out, it->valuestring, strlen(it->valuestring) + 1);
    return 1;
}

static int json_int(const cJSON *obj, const char *key, int lo, int hi,
                    int *out_val, int *found) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    *found = it != NULL;
    if (!it) return 1;
    if (!cJSON_IsNumber(it)) return 0;
    double d = it->valuedouble;
    if (d != (double)(int)d || d < lo || d > hi) return 0;
    *out_val = (int)d;
    return 1;
}

static int json_bool(const cJSON *obj, const char *key, int *out_val) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it) return 1;
    if (!cJSON_IsBool(it)) return 0;
    *out_val = cJSON_IsTrue(it) ? 1 : 0;
    return 1;
}

static int json_enum(const cJSON *obj, const char *key, const char *const *names,
                     int count, int *out_val) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it) return 1;
    if (!cJSON_IsString(it)) return 0;
    for (int i = 0; i < count; i++)
        if (!strcmp(it->valuestring, names[i])) { *out_val = i; return 1; }
    return 0;
}

/* Array of strings into a fixed 2-D char buffer; empty entries rejected. */
static int json_string_array(const cJSON *arr, char (*out)[FC_PATH_CAP],
                             int max, int *count, int reject_empty) {
    if (!cJSON_IsArray(arr)) return 0;
    if (cJSON_GetArraySize(arr) > max) return 0;
    int n = 0;
    cJSON *it = NULL;
    cJSON_ArrayForEach(it, arr) {
        if (!cJSON_IsString(it) || strlen(it->valuestring) >= FC_PATH_CAP) return 0;
        if (reject_empty && !it->valuestring[0]) return 0;
        snprintf(out[n], FC_PATH_CAP, "%s", it->valuestring);
        n++;
    }
    *count = n;
    return 1;
}

static int json_model(const cJSON *item, fc_model *m) {
    if (!cJSON_IsObject(item)) return 0;
    int provider = 0, cw = 0, found = 0;
    char name[sizeof m->name], base[sizeof m->base_url], key[sizeof m->api_key],
         model[sizeof m->model];
    name[0] = base[0] = key[0] = model[0] = 0;
    if (!json_string(item, "name", name, sizeof name) ||
        !json_string(item, "baseUrl", base, sizeof base) ||
        !json_string(item, "apiKey", key, sizeof key) ||
        !json_string(item, "model", model, sizeof model) ||
        !json_int(item, "contextWindow", 0, 100000000, &cw, &found)) return 0;
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(item, "provider");
    if (!p || !cJSON_IsString(p)) return 0;
    for (int i = 0; i < 3; i++)
        if (!strcmp(p->valuestring, ui_provider_names[i])) provider = i + 1;
    if (!provider) return 0;
    memset(m, 0, sizeof *m);
    snprintf(m->name, sizeof m->name, "%s", name);
    snprintf(m->base_url, sizeof m->base_url, "%s", base);
    snprintf(m->api_key, sizeof m->api_key, "%s", key);
    snprintf(m->model, sizeof m->model, "%s", model);
    m->provider = (fc_agent_provider)provider;
    m->context_window = cw;
    return 1;
}

static int ui_load_json_text(const char *text, ui_settings *out) {
    cJSON *root = cJSON_Parse(text);
    if (!root) return 0;
    int ok = 0, v = 0, found = 0;
    if (!cJSON_IsObject(root)) { cJSON_Delete(root); return 0; }
    do {
        if (!json_int(root, "version", 1, 1, &v, &found) || !found) break;
        v = (int)out->language;
        if (!json_enum(root, "language", ui_lang_names, 2, &v)) break;
        out->language = (ui_language)v;
        v = (int)out->theme;
        if (!json_enum(root, "theme", ui_theme_names, 3, &v)) break;
        out->theme = (ui_theme)v;
        if (!json_int(root, "textZoom", -3, 5, &out->text_zoom, &found)) break;
        const cJSON *tc = cJSON_GetObjectItemCaseSensitive(root, "toolchain");
        if (tc) {
            if (!cJSON_IsObject(tc)) break;
            if (!json_string(tc, "cc", out->cc_path, sizeof out->cc_path) ||
                !json_string(tc, "cxx", out->cxx_path, sizeof out->cxx_path) ||
                !json_string(tc, "cmake", out->cmake_path, sizeof out->cmake_path) ||
                !json_string(tc, "git", out->git_path, sizeof out->git_path) ||
                !json_string(tc, "generator", out->generator, sizeof out->generator) ||
                !json_string(tc, "compilerRoot", out->compiler_root,
                             sizeof out->compiler_root)) break;
            const cJSON *dirs = cJSON_GetObjectItemCaseSensitive(tc, "searchDirs");
            if (dirs) {
                int n = 0;
                if (!json_string_array(dirs, out->toolchain_dirs,
                                       FC_TOOLCHAIN_DIRS_MAX, &n, 0)) break;
            }
        }
        const cJSON *ed = cJSON_GetObjectItemCaseSensitive(root, "editor");
        if (ed) {
            if (!cJSON_IsObject(ed)) break;
            if (!json_bool(ed, "openLastProject", &out->open_last_project)) break;
            v = out->default_encoding;
            if (!json_enum(ed, "encoding", ui_encoding_names, 2, &v)) break;
            out->default_encoding = v;
            v = out->default_eol;
            if (!json_enum(ed, "eol", ui_eol_names, 2, &v)) break;
            out->default_eol = v;
            if (!json_bool(ed, "showLineNumbers", &out->show_line_numbers) ||
                !json_string(ed, "fontFamily", out->font_family, sizeof out->font_family) ||
                !json_int(ed, "fontSize", 6, 72, &out->font_size, &found) ||
                !json_int(ed, "tabSize", 1, 16, &out->tab_size, &found) ||
                !json_bool(ed, "useTabs", &out->use_tabs) ||
                !json_bool(ed, "softWrap", &out->soft_wrap) ||
                !json_bool(ed, "autoCloseBrackets", &out->auto_close_brackets)) break;
        }
        const cJSON *run = cJSON_GetObjectItemCaseSensitive(root, "run");
        if (run) {
            if (!cJSON_IsObject(run)) break;
            if (!json_string(run, "extraCFlags", out->extra_cflags, sizeof out->extra_cflags) ||
                !json_string(run, "extraCxxFlags", out->extra_cxxflags, sizeof out->extra_cxxflags) ||
                !json_string(run, "linkLibs", out->link_libs, sizeof out->link_libs) ||
                !json_string(run, "runArgs", out->run_args, sizeof out->run_args) ||
                !json_string(run, "runCwd", out->run_cwd, sizeof out->run_cwd) ||
                !json_string(run, "runEnv", out->run_env, sizeof out->run_env)) break;
        }
        const cJSON *ag = cJSON_GetObjectItemCaseSensitive(root, "agent");
        if (ag) {
            if (!cJSON_IsObject(ag)) break;
            const cJSON *models = cJSON_GetObjectItemCaseSensitive(ag, "models");
            if (models) {
                if (!cJSON_IsArray(models) ||
                    cJSON_GetArraySize(models) > FC_MODEL_MAX) break;
                int i = 0;
                cJSON *it = NULL;
                int bad = 0;
                cJSON_ArrayForEach(it, models) {
                    if (!json_model(it, &out->models[i])) { bad = 1; break; }
                    i++;
                }
                if (bad) break;
                out->model_count = i;
            }
            const cJSON *dm = cJSON_GetObjectItemCaseSensitive(ag, "defaultModel");
            if (dm) {
                if (!cJSON_IsNumber(dm)) break;
                double d = dm->valuedouble;
                if (d != (double)(int)d) break;
                int def = (int)d;
                if (out->model_count == 0) {
                    if (def != -1) break;
                } else if (def < 0 || def >= out->model_count) break;
                out->default_model = def;
            } else if (out->model_count > 0) {
                out->default_model = 0;
            }
        }
        const cJSON *recent = cJSON_GetObjectItemCaseSensitive(root, "recentFolders");
        if (recent) {
            int n = 0;
            if (!json_string_array(recent, out->recent_folders, FC_RECENT_MAX, &n, 1)) break;
            out->recent_count = n;
        }
        const cJSON *dv = cJSON_GetObjectItemCaseSensitive(root, "developer");
        if (dv) {
            if (!cJSON_IsObject(dv)) break;
            if (!json_bool(dv, "devMode", &out->dev_mode)) break;
            v = out->log_level;
            if (!json_enum(dv, "logLevel", ui_log_level_names, 4, &v)) break;
            out->log_level = v;
        }
        ok = 1;
    } while (0);
    cJSON_Delete(root);
    return ok;
}

/* Format is decided by content, not by file name: JSON starts with '{' after
   leading whitespace, everything else goes to the legacy line parser. */
int ui_load_settings(const char *path, ui_settings *out) {
    if (!path || !out) return 0;
    *out = ui_default_settings();
    char *data = read_settings_text(path);
    if (!data) return 0;
    char *p = data;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    int ok = *p == '{' ? ui_load_json_text(p, out) : ui_load_txt_text(data, out);
    free(data);
    return ok;
}

static int file_exists(const char *path) {
    FILE *f = open_settings_file(path, UI_READ_MODE);
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int ensure_dir(const char *dir);

int ui_save_settings(const char *path, ui_settings settings) {
    if (!path || (settings.language != UI_ZH_CN && settings.language != UI_EN) ||
        settings.theme < UI_THEME_SYSTEM || settings.theme > UI_THEME_DARK ||
        settings.text_zoom < -3 || settings.text_zoom > 5 ||
        settings.font_size < 6 || settings.font_size > 72 ||
        settings.tab_size < 1 || settings.tab_size > 16 ||
        settings.use_tabs < 0 || settings.use_tabs > 1 ||
        settings.soft_wrap < 0 || settings.soft_wrap > 1 ||
        settings.auto_close_brackets < 0 || settings.auto_close_brackets > 1 ||
        settings.dev_mode < 0 || settings.dev_mode > 1 ||
        settings.log_level < 0 || settings.log_level > 3 ||
        settings.recent_count < 0 || settings.recent_count > FC_RECENT_MAX) return 0;
    if (settings.model_count < 0 || settings.model_count > FC_MODEL_MAX ||
        settings.default_model >= settings.model_count ||
        settings.default_model < (settings.model_count ? 0 : -1)) return 0;
    for (int i = 0; i < settings.model_count; i++) {
        const fc_model *m = &settings.models[i];
        if (m->provider < FC_AGENT_ANTHROPIC || m->provider > FC_AGENT_CUSTOM) return 0;
        if (m->context_window < 0 || m->context_window > 100000000) return 0;
    }
    size_t length = strlen(path);
    if (length > FC_PATH_CAP - 5) return 0;

    cJSON *root = cJSON_CreateObject();
    if (!root) return 0;
    cJSON_AddNumberToObject(root, "version", 1);
    cJSON_AddStringToObject(root, "language", ui_lang_names[settings.language]);
    cJSON_AddStringToObject(root, "theme", ui_theme_names[settings.theme]);
    cJSON_AddNumberToObject(root, "textZoom", settings.text_zoom);
    cJSON *tc = cJSON_AddObjectToObject(root, "toolchain");
    cJSON_AddStringToObject(tc, "cc", settings.cc_path);
    cJSON_AddStringToObject(tc, "cxx", settings.cxx_path);
    cJSON_AddStringToObject(tc, "cmake", settings.cmake_path);
    cJSON_AddStringToObject(tc, "git", settings.git_path);
    cJSON_AddStringToObject(tc, "generator", settings.generator);
    cJSON_AddStringToObject(tc, "compilerRoot", settings.compiler_root);
    cJSON *dirs = cJSON_AddArrayToObject(tc, "searchDirs");
    for (int i = 0; i < FC_TOOLCHAIN_DIRS_MAX; i++)
        if (settings.toolchain_dirs[i][0])
            cJSON_AddItemToArray(dirs, cJSON_CreateString(settings.toolchain_dirs[i]));
    cJSON *ed = cJSON_AddObjectToObject(root, "editor");
    cJSON_AddBoolToObject(ed, "openLastProject", settings.open_last_project);
    cJSON_AddStringToObject(ed, "encoding", ui_encoding_names[settings.default_encoding]);
    cJSON_AddStringToObject(ed, "eol", ui_eol_names[settings.default_eol]);
    cJSON_AddBoolToObject(ed, "showLineNumbers", settings.show_line_numbers);
    cJSON_AddStringToObject(ed, "fontFamily", settings.font_family);
    cJSON_AddNumberToObject(ed, "fontSize", settings.font_size);
    cJSON_AddNumberToObject(ed, "tabSize", settings.tab_size);
    cJSON_AddBoolToObject(ed, "useTabs", settings.use_tabs);
    cJSON_AddBoolToObject(ed, "softWrap", settings.soft_wrap);
    cJSON_AddBoolToObject(ed, "autoCloseBrackets", settings.auto_close_brackets);
    cJSON *run = cJSON_AddObjectToObject(root, "run");
    cJSON_AddStringToObject(run, "extraCFlags", settings.extra_cflags);
    cJSON_AddStringToObject(run, "extraCxxFlags", settings.extra_cxxflags);
    cJSON_AddStringToObject(run, "linkLibs", settings.link_libs);
    cJSON_AddStringToObject(run, "runArgs", settings.run_args);
    cJSON_AddStringToObject(run, "runCwd", settings.run_cwd);
    cJSON_AddStringToObject(run, "runEnv", settings.run_env);
    cJSON *ag = cJSON_AddObjectToObject(root, "agent");
    cJSON *models = cJSON_AddArrayToObject(ag, "models");
    for (int i = 0; i < settings.model_count; i++) {
        const fc_model *m = &settings.models[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "name", m->name);
        cJSON_AddStringToObject(item, "provider", ui_provider_names[m->provider - 1]);
        cJSON_AddStringToObject(item, "baseUrl", m->base_url);
        cJSON_AddStringToObject(item, "apiKey", m->api_key);
        cJSON_AddStringToObject(item, "model", m->model);
        cJSON_AddNumberToObject(item, "contextWindow", m->context_window);
        cJSON_AddItemToArray(models, item);
    }
    cJSON_AddNumberToObject(ag, "defaultModel",
                            settings.model_count ? settings.default_model : -1);
    cJSON *recent = cJSON_AddArrayToObject(root, "recentFolders");
    for (int i = 0; i < settings.recent_count; i++)
        cJSON_AddItemToArray(recent, cJSON_CreateString(settings.recent_folders[i]));
    cJSON *dv = cJSON_AddObjectToObject(root, "developer");
    cJSON_AddBoolToObject(dv, "devMode", settings.dev_mode);
    cJSON_AddStringToObject(dv, "logLevel", ui_log_level_names[settings.log_level]);

    char *text = cJSON_Print(root);
    cJSON_Delete(root);
    if (!text) return 0;

    char temp[FC_PATH_CAP], bak[FC_PATH_CAP];
    memcpy(temp, path, length);
    memcpy(temp + length, ".tmp", 5);
    memcpy(bak, path, length);
    memcpy(bak + length, ".bak", 5);
    /* 目录可能在运行期被外部删除（如用户手工清理安装目录）；保存前自愈重建。 */
    char dir[FC_PATH_CAP];
    snprintf(dir, sizeof dir, "%s", path);
    char *ds = strrchr(dir, '/'), *db = strrchr(dir, '\\');
    if (db && (!ds || db > ds)) ds = db;
    if (ds) *ds = 0; else { cJSON_free(text); return 0; }
    if (!ensure_dir(dir)) { cJSON_free(text); return 0; }
    FILE *f = open_settings_file(temp, UI_WRITE_MODE);
    if (!f) { cJSON_free(text); return 0; }
    size_t tl = strlen(text);
    int ok = fwrite(text, 1, tl, f) == tl;
    if (fclose(f)) ok = 0;
    cJSON_free(text);
    if (!ok) { remove_settings_file(temp); return 0; }
    /* Keep the previous JSON one rename away; restore it if the swap fails. */
    int moved_old = file_exists(path) && rename_settings_file(path, bak);
    if (!rename_settings_file(temp, path)) {
        if (moved_old) rename_settings_file(bak, path);
        remove_settings_file(temp);
        return 0;
    }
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
    n = snprintf(out, cap, "%s\\ui-settings.json", dir);
#else
    n = snprintf(out, cap, "%s/ui-settings.json", dir);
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

/* The pre-JSON sibling path: config/ui-settings.json -> config/ui-settings.txt. */
static int sibling_txt_path(const char *json_path, char *out, size_t cap) {
    size_t len = strlen(json_path);
    if (len < 6 || strcmp(json_path + len - 5, ".json") != 0) return 0;
    if (len + 1 > cap) return 0;
    memcpy(out, json_path, len - 5);
    memcpy(out + len - 5, ".txt", 5);
    return 1;
}

/* Load order: JSON here, then the legacy txt sibling (upgraded and renamed to
   .bak), then the pre-install-dir location. */
int ui_load_settings_migrating(const char *path, ui_settings *out) {
    if (!path || !out) return 0;
    if (ui_load_settings(path, out)) return 1;
    char txt[FC_PATH_CAP];
    if (sibling_txt_path(path, txt, sizeof txt) && ui_load_settings(txt, out)) {
        if (ui_save_settings(path, *out)) {
            char bak[FC_PATH_CAP];
            size_t len = strlen(txt);
            memcpy(bak, txt, len);
            memcpy(bak + len, ".bak", 5);
            rename_settings_file(txt, bak);   /* best effort; JSON wins anyway */
            FC_LOGI("cfg", "upgraded config/ui-settings.txt to json");
        } else {
            FC_LOGW("cfg", "saving json after txt upgrade failed");
        }
        return 1;
    }
    char legacy[FC_PATH_CAP];
    if (!legacy_settings_path(legacy, sizeof legacy)) return 0;
    if (!ui_load_settings(legacy, out)) return 0;
    if (!ui_save_settings(path, *out))
        FC_LOGW("cfg", "migrating home settings failed to save");
    else
        FC_LOGI("cfg", "migrated settings from home location");
    return 1;
}
