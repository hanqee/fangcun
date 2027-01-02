/* 本测试会向「可执行文件所在目录/config/ui-settings.json」写夹具值：
   二进制必须编到独立子目录运行，严禁与 build/fangcun 共用目录，
   否则会污染真实应用的配置（含 git_path 等，导致侧栏 Git 图标消失）。 */
#include "../src/ui_settings.h"
#include "../src/toolchain.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <mach-o/dyld.h>
#include <sys/stat.h>
#endif

static void write_bytes(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(text, 1, strlen(text), f) == strlen(text));
    assert(!fclose(f));
}

static const char *read_all(const char *path) {
    static char buf[65536];
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

/* Independent derivation of the install directory (not via fc_install_dir). */
static void test_install_dir(char *out, size_t cap) {
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    DWORD n = GetModuleFileNameW(NULL, wide, FC_PATH_CAP);
    assert(n && n < FC_PATH_CAP);
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)cap, NULL, NULL);
    assert(size);
#else
    char path[FC_PATH_CAP];
    uint32_t n = sizeof path;
    assert(!_NSGetExecutablePath(path, &n) && strlen(path) < cap);
    memcpy(out, path, strlen(path) + 1);
#endif
    char *slash = strrchr(out, '/'), *back = strrchr(out, '\\');
    if (back && (!slash || back > slash)) slash = back;
    assert(slash);
    slash[1] = 0;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char install[FC_PATH_CAP];
    test_install_dir(install, sizeof install);
    char path[FC_PATH_CAP];
    char expected[FC_PATH_CAP];
#ifdef _WIN32
    assert(snprintf(expected, sizeof expected, "%sconfig\\ui-settings.json", install) < (int)sizeof expected);
#else
    assert(snprintf(expected, sizeof expected, "%sconfig/ui-settings.json", install) < (int)sizeof expected);
#endif
    /* ui_settings_path resolves from the install directory and creates config/. */
    char resolved[FC_PATH_CAP];
    assert(ui_settings_path(resolved, sizeof resolved) && !strcmp(resolved, expected));
    assert(snprintf(path, sizeof path, "%s", expected) < (int)sizeof path);
    /* A legacy file under HOME upgrades into the install-dir config file. */
    {
        char legacy[FC_PATH_CAP], legacy_dir[FC_PATH_CAP];
        char sib[FC_PATH_CAP], sib_bak[FC_PATH_CAP];
        assert(snprintf(sib, sizeof sib, "%sconfig/ui-settings.txt", install) < (int)sizeof sib);
        assert(snprintf(sib_bak, sizeof sib_bak, "%s.bak", sib) < (int)sizeof sib_bak);
        remove(sib);
        remove(sib_bak);
        assert(snprintf(legacy_dir, sizeof legacy_dir, "%s/.fangcun", argv[1]) < (int)sizeof legacy_dir);
#ifdef _WIN32
        wchar_t wdir[FC_PATH_CAP];
        assert(MultiByteToWideChar(CP_UTF8, 0, legacy_dir, -1, wdir, FC_PATH_CAP));
        assert(!_wmkdir(wdir) || errno == EEXIST);
#else
        assert(!mkdir(legacy_dir, 0700) || errno == EEXIST);
#endif
        assert(snprintf(legacy, sizeof legacy, "%s/.fangcun/ui-settings.txt", argv[1]) < (int)sizeof legacy);
        ui_settings legacy_s = ui_default_settings();
        snprintf(legacy_s.lang_code, sizeof legacy_s.lang_code, "%s", "en");
        snprintf(legacy_s.cc_path, sizeof legacy_s.cc_path, "%s", "/legacy/gcc");
        assert(ui_save_settings(legacy, legacy_s));
        remove(path);
        ui_settings s0 = ui_default_settings();
        assert(ui_load_settings_migrating(path, &s0));
        assert(!strcmp(s0.lang_code, "en") && !strcmp(s0.cc_path, "/legacy/gcc"));
        assert(ui_load_settings(path, &s0) && !strcmp(s0.cc_path, "/legacy/gcc"));
    }
    ui_settings s = ui_default_settings();
    assert(!s.lang_code[0] && s.theme == UI_THEME_SYSTEM && s.text_zoom == 0);
    assert(!s.cc_path[0] && !s.cxx_path[0] && !s.cmake_path[0] && !s.generator[0]);
    assert(!ui_load_settings("/nonexistent-fangcun-dir/ui-settings.json", &s) && !s.lang_code[0]);
    for (int key = 0; key < UI_TEXT_COUNT; key++) {
        assert(*ui_text(UI_ZH_CN, (ui_text_key)key));
        assert(*ui_text(UI_EN, (ui_text_key)key));
    }
    assert(!strcmp(ui_text(UI_ZH_CN, UI_FILE), "文件"));
    assert(!strcmp(ui_text(UI_EN, UI_FILE), "File"));
    assert(!strcmp(ui_result_text(UI_ZH_CN, FC_COMPILE_FAILED), "编译或链接失败，未运行程序"));
    assert(!strcmp(ui_result_text(UI_EN, FC_COMPILE_FAILED), "Compilation or linking failed; program not run"));
    assert(!strcmp(ui_result_text(UI_ZH_CN, FC_CMAKE_MISSING), "未找到 CMake；请在 工具 → 选项 中配置路径"));
    assert(!strcmp(ui_result_text(UI_EN, FC_CMAKE_MISSING), "CMake missing; configure its path in Tools > Options"));
    assert(!strcmp(ui_text(UI_ZH_CN, UI_RUN_MENU), "运行"));
    assert(!strcmp(ui_text(UI_EN, UI_TOOLS_MENU), "Tools"));
    assert(!strcmp(ui_text(UI_ZH_CN, UI_COMPILE), "编译"));
    assert(!strcmp(ui_text(UI_EN, UI_CLOSE_ALL_MENU), "Close All Tabs"));

    /* v4 roundtrip with spaces in every tool field and a non-default zoom. */
    ui_settings saved = ui_default_settings();
    snprintf(saved.lang_code, sizeof saved.lang_code, "%s", "en"); saved.theme = UI_THEME_DARK; saved.text_zoom = -2;
    snprintf(saved.cc_path, sizeof saved.cc_path, "%s", "/opt/my tools/clang");
    snprintf(saved.cxx_path, sizeof saved.cxx_path, "%s", "/opt/my tools/clang++");
    snprintf(saved.cmake_path, sizeof saved.cmake_path, "%s", "/Program Files/CMake/bin/cmake");
    snprintf(saved.generator, sizeof saved.generator, "%s", "MinGW Makefiles");
    assert(ui_save_settings(path, saved));
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.lang_code, "en") && s.theme == UI_THEME_DARK && s.text_zoom == -2);
    assert(!strcmp(s.cc_path, saved.cc_path) && !strcmp(s.cxx_path, saved.cxx_path));
    assert(!strcmp(s.cmake_path, saved.cmake_path));
    assert(!strcmp(s.generator, saved.generator));
    assert(ui_save_settings(path, ui_default_settings()));
    assert(ui_load_settings(path, &s) && !s.lang_code[0] && s.theme == UI_THEME_SYSTEM);
    assert(!s.generator[0] && s.text_zoom == 0);

    /* The developer block round-trips; JSON without the key keeps defaults. */
    ui_settings dev = ui_default_settings();
    dev.dev_mode = 1; dev.log_level = 3;
    assert(ui_save_settings(path, dev));
    assert(ui_load_settings(path, &s) && s.dev_mode == 1 && s.log_level == 3);
    write_bytes(path, "{\"version\":1,\"language\":\"zh-CN\",\"theme\":\"system\"}");
    assert(ui_load_settings(path, &s) && !s.dev_mode && s.log_level == 2);
    dev.log_level = 4;
    assert(!ui_save_settings(path, dev));

    /* 0105 R1：圆角三字段默认 10/14/18，往返无损；缺键回落默认；越界拒载拒存。 */
    ui_settings rad = ui_default_settings();
    assert(rad.radius_control == 10 && rad.radius_panel == 14 && rad.radius_surface == 18);
    rad.radius_control = 0; rad.radius_panel = 6; rad.radius_surface = 24;
    assert(ui_save_settings(path, rad));
    assert(ui_load_settings(path, &s));
    assert(s.radius_control == 0 && s.radius_panel == 6 && s.radius_surface == 24);
    write_bytes(path, "{\"version\":4,\"language\":\"zh-CN\",\"theme\":\"system\"}");
    assert(ui_load_settings(path, &s) && s.radius_control == 10 && s.radius_surface == 18);
    write_bytes(path, "{\"version\":4,\"language\":\"zh-CN\",\"theme\":\"system\",\"radius\":{\"control\":17,\"panel\":0,\"surface\":0}}");
    assert(!ui_load_settings(path, &s));
    {
        ui_settings rbad = ui_default_settings();
        rbad.radius_panel = 21;
        assert(!ui_validate_settings(&rbad));
        assert(!ui_save_settings(path, rbad));
    }

    /* 0124：面板间距默认 6，往返无损；缺块回落默认；越界拒载拒存。 */
    ui_settings gap = ui_default_settings();
    assert(gap.panel_gap == 6);
    gap.panel_gap = 12;
    assert(ui_save_settings(path, gap));
    assert(ui_load_settings(path, &s) && s.panel_gap == 12);
    write_bytes(path, "{\"version\":4,\"language\":\"zh-CN\",\"theme\":\"system\"}");
    assert(ui_load_settings(path, &s) && s.panel_gap == 6);
    write_bytes(path, "{\"version\":4,\"language\":\"zh-CN\",\"theme\":\"system\","
                      "\"layout\":{\"panelGap\":17}}");
    assert(!ui_load_settings(path, &s));
    {
        ui_settings gbad = ui_default_settings();
        gbad.panel_gap = -1;
        assert(!ui_validate_settings(&gbad));
        assert(!ui_save_settings(path, gbad));
    }

    /* v2 (single line) still upgrades with empty cmake/generator. */
    write_bytes(path, "fangcun-ui-v2 1 2 /usr/local/bin/gcc /usr/local/bin/g++\n");
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.lang_code, "en") && s.theme == UI_THEME_DARK);
    assert(!strcmp(s.cc_path, "/usr/local/bin/gcc") && !strcmp(s.cxx_path, "/usr/local/bin/g++"));
    assert(!s.cmake_path[0] && !s.generator[0]);

    /* v3 line format upgrades with the default zoom (0). */
    write_bytes(path, "fangcun-ui-v3\n0 1\nc\nc++\ncmake\nNinja\n");
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.lang_code, "zh-CN") && s.theme == UI_THEME_LIGHT && s.text_zoom == 0);
    assert(!strcmp(s.cc_path, "c") && !strcmp(s.cxx_path, "c++"));
    assert(!strcmp(s.cmake_path, "cmake") && !strcmp(s.generator, "Ninja"));
    /* Empty lines are valid values (use the default tool discovery). */
    write_bytes(path, "fangcun-ui-v3\n0 0\n\n\n\n\n");
    assert(ui_load_settings(path, &s) && !s.cc_path[0] && !s.generator[0]);
    /* Truncated files fall back to defaults. */
    write_bytes(path, "fangcun-ui-v3\n0 0\ncc\n");
    assert(!ui_load_settings(path, &s) && !s.lang_code[0]);
    write_bytes(path, "fangcun-ui-v3\n9 0\n\n\n\n\n");
    assert(!ui_load_settings(path, &s));

    /* v1 and unknown versions are rejected. */
    write_bytes(path, "fangcun-ui-v1 1 2");
    assert(!ui_load_settings(path, &s) && !s.lang_code[0] && s.theme == UI_THEME_SYSTEM);
    /* v4 loads its zoom; values outside -3..11 or malformed zoom fail. */
    write_bytes(path, "fangcun-ui-v4\n1 2 3\nc\ncxx\ncmake\nNinja\n");
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.lang_code, "en") && s.theme == UI_THEME_DARK && s.text_zoom == 3);
    write_bytes(path, "fangcun-ui-v4\n0 0 12\n\n\n\n\n");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "fangcun-ui-v4\n0 0 -4\n\n\n\n\n");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "fangcun-ui-v4\n0 x 1\n\n\n\n\n");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "fangcun-ui-v4\n0 0\n\n\n\n\n");
    assert(!ui_load_settings(path, &s));
    {
        ui_settings zoom_bad = ui_default_settings();
        zoom_bad.text_zoom = 12;
        assert(!ui_save_settings(path, zoom_bad));
    }
    assert(!ui_save_settings(path, (ui_settings){ .theme = (ui_theme)9 }));
    /* 0083 S1：范围预检独立可测，与 ui_save_settings 的拒绝口径一致。 */
    ui_settings valid = ui_default_settings();
    assert(ui_validate_settings(&valid));
    {
        ui_settings tab_bad = ui_default_settings();
        tab_bad.tab_size = 0;
        assert(!ui_validate_settings(&tab_bad));
        ui_settings model_bad = ui_default_settings();
        model_bad.model_count = 1;
        model_bad.default_model = 0;
        assert(!ui_validate_settings(&model_bad)); /* provider=NONE 非法 */
        model_bad.models[0].provider = FC_AGENT_OPENAI;
        assert(ui_validate_settings(&model_bad));
        model_bad.default_model = 1;
        assert(!ui_validate_settings(&model_bad)); /* 默认项越出列表 */
    }
    /* JSON escapes newlines, so they round-trip instead of being refused. */
    ui_settings evil = ui_default_settings();
    snprintf(evil.generator, sizeof evil.generator, "Ninja\n0 0");
    assert(ui_save_settings(path, evil));
    assert(ui_load_settings(path, &s) && !strcmp(s.generator, "Ninja\n0 0"));
    /* v5 roundtrip carries the toolchain search folders (save writes 8 lines). */
    ui_settings v5 = ui_default_settings();
    snprintf(v5.lang_code, sizeof v5.lang_code, "%s", "en"); v5.theme = UI_THEME_LIGHT; v5.text_zoom = 1;
    snprintf(v5.cc_path, sizeof v5.cc_path, "/tools/llvm-mingw/bin/clang");
    snprintf(v5.toolchain_dirs[0], sizeof v5.toolchain_dirs[0], "/Users/x/toolchain");
    snprintf(v5.toolchain_dirs[1], sizeof v5.toolchain_dirs[1], "/opt cross/tools");
    assert(ui_save_settings(path, v5));
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.lang_code, "en") && s.theme == UI_THEME_LIGHT && s.text_zoom == 1);
    assert(!strcmp(s.cc_path, v5.cc_path));
    assert(!strcmp(s.toolchain_dirs[0], "/Users/x/toolchain"));
    assert(!strcmp(s.toolchain_dirs[1], "/opt cross/tools"));
    assert(!s.toolchain_dirs[2][0] && !s.toolchain_dirs[7][0]);
    /* compilerRoot round-trips; JSON without the key keeps it empty. */
    ui_settings cr = ui_default_settings();
    snprintf(cr.compiler_root, sizeof cr.compiler_root, "C:\\mingw64");
    assert(ui_save_settings(path, cr));
    assert(ui_load_settings(path, &s) && !strcmp(s.compiler_root, "C:\\mingw64"));
    write_bytes(path, "{\"version\":1,\"toolchain\":{\"cc\":\"\",\"cxx\":\"\",\"cmake\":\"\","
                      "\"git\":\"\",\"generator\":\"\"}}");
    assert(ui_load_settings(path, &s) && !s.compiler_root[0]);
    /* v15: kitId round-trips; v2 files (no kitId key) keep it empty. */
    ui_settings kt = ui_default_settings();
    snprintf(kt.kit_id, sizeof kt.kit_id, "%s", "GCC|x86_64-w64-mingw32|14.2.0");
    assert(ui_save_settings(path, kt));
    assert(ui_load_settings(path, &s) && !strcmp(s.kit_id, "GCC|x86_64-w64-mingw32|14.2.0"));
    write_bytes(path, "{\"version\":2,\"toolchain\":{\"cc\":\"x\",\"kitId\":\"GCC|host|1\"}}");
    assert(ui_load_settings(path, &s) && !strcmp(s.kit_id, "GCC|host|1") && !strcmp(s.cc_path, "x"));
    /* A v4 file upgrades with empty folders; a v5 file picks up partial lines. */
    write_bytes(path, "fangcun-ui-v4\n0 1 0\nc\nc++\ncmake\nNinja\n");
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.lang_code, "zh-CN") && s.theme == UI_THEME_LIGHT && s.text_zoom == 0);
    assert(!s.toolchain_dirs[0][0] && !s.toolchain_dirs[7][0]);
    write_bytes(path, "fangcun-ui-v5\n0 1 0\nc\nc++\ncmake\nNinja\nd1\nd2\n");
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.toolchain_dirs[0], "d1") && !strcmp(s.toolchain_dirs[1], "d2"));
    assert(!s.toolchain_dirs[2][0]);
    write_bytes(path, "fangcun-ui-v5\n0 1\nc\n\n\n\n\n\n\n\n\n\n");
    assert(!ui_load_settings(path, &s));
    /* A newline inside a folder path survives the JSON roundtrip. */
    ui_settings evil_dir = ui_default_settings();
    snprintf(evil_dir.toolchain_dirs[3], sizeof evil_dir.toolchain_dirs[3], "a\nb");
    assert(ui_save_settings(path, evil_dir));
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.toolchain_dirs[0], "a\nb") && !s.toolchain_dirs[1][0]);
    /* v7 roundtrip carries the git path and recent folders (most recent first). */
    ui_settings v7 = ui_default_settings();
    snprintf(v7.lang_code, sizeof v7.lang_code, "%s", "en"); v7.theme = UI_THEME_DARK; v7.text_zoom = 2;
    snprintf(v7.git_path, sizeof v7.git_path, "/opt/tools/bin/git");
    ui_note_recent_folder(&v7, "/work/alpha");
    ui_note_recent_folder(&v7, "/work/beta");
    ui_note_recent_folder(&v7, "/work/alpha"); /* moves to front, no duplicate */
    assert(v7.recent_count == 2);
    assert(!strcmp(v7.recent_folders[0], "/work/alpha"));
    assert(!strcmp(v7.recent_folders[1], "/work/beta"));
    assert(ui_save_settings(path, v7));
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.git_path, "/opt/tools/bin/git"));
    assert(s.recent_count == 2 && !strcmp(s.recent_folders[0], "/work/alpha"));
    assert(!strcmp(s.recent_folders[1], "/work/beta"));
    /* A v6 file (git line, no recent lines) upgrades with an empty recent list. */
    write_bytes(path, "fangcun-ui-v6\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\nd1\n");
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.git_path, "/bin/git") && !strcmp(s.toolchain_dirs[0], "d1"));
    assert(s.recent_count == 0 && !s.recent_folders[0][0]);
    /* Recent folders cap at FC_RECENT_MAX, evicting the oldest; newest first. */
    ui_settings cap = ui_default_settings();
    for (int i = 0; i < FC_RECENT_MAX; i++) {
        char buf[32];
        snprintf(buf, sizeof buf, "/work/p%02d", i);
        ui_note_recent_folder(&cap, buf);
    }
    assert(cap.recent_count == FC_RECENT_MAX);
    assert(!strcmp(cap.recent_folders[0], "/work/p07"));
    assert(!strcmp(cap.recent_folders[FC_RECENT_MAX - 1], "/work/p00"));
    ui_note_recent_folder(&cap, "/work/new");
    assert(cap.recent_count == FC_RECENT_MAX);
    assert(!strcmp(cap.recent_folders[0], "/work/new"));
    assert(!strcmp(cap.recent_folders[1], "/work/p07"));
    assert(!strcmp(cap.recent_folders[FC_RECENT_MAX - 1], "/work/p01"));
    assert(!strcmp(cap.recent_folders[2], "/work/p06"));
    /* v8 roundtrip carries the editor behavior line; defaults are on/on. */
    ui_settings v8 = ui_default_settings();
    assert(v8.open_last_project == 1 && v8.show_line_numbers == 1 &&
           v8.default_encoding == 0 && v8.default_eol == 0);
    v8.open_last_project = 0; v8.default_encoding = 1;
    v8.default_eol = 1; v8.show_line_numbers = 0;
    assert(ui_save_settings(path, v8));
    assert(ui_load_settings(path, &s));
    assert(!s.open_last_project && s.default_encoding == 1 &&
           s.default_eol == 1 && !s.show_line_numbers);
    /* A v7 file upgrades with editor defaults intact. */
    write_bytes(path, "fangcun-ui-v7\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n\n\n\n\n\n\n\n\n/work/alpha\n");
    assert(ui_load_settings(path, &s));
    assert(s.open_last_project == 1 && s.default_encoding == 0 &&
           s.default_eol == 0 && s.show_line_numbers == 1 &&
           s.recent_count == 1 && !strcmp(s.recent_folders[0], "/work/alpha"));
    /* An out-of-range editor value is refused. */
    write_bytes(path, "fangcun-ui-v8\n0 0 0\nc\nc++\n\n\n\n0 5 0 0\n");
    assert(!ui_load_settings(path, &s));
    /* v9 editor fields: defaults, roundtrip with a spaced family, upgrade, rejects. */
    ui_settings v9 = ui_default_settings();
    assert(v9.font_size == 13 && v9.tab_size == 4 && !v9.use_tabs &&
           v9.soft_wrap == 1 && v9.auto_close_brackets == 1 && !v9.font_family[0]);
    v9.font_size = 16; v9.tab_size = 2; v9.use_tabs = 1; v9.soft_wrap = 0;
    v9.auto_close_brackets = 0;
    snprintf(v9.font_family, sizeof v9.font_family, "%s", "Cascadia Mono");
    assert(ui_save_settings(path, v9));
    assert(ui_load_settings(path, &s));
    assert(s.font_size == 16 && s.tab_size == 2 && s.use_tabs && !s.soft_wrap &&
           !s.auto_close_brackets && !strcmp(s.font_family, "Cascadia Mono") &&
           s.open_last_project && s.default_encoding == 0 &&
           s.default_eol == 0 && s.show_line_numbers);
    snprintf(v9.font_family, sizeof v9.font_family, "%s", "Menlo");
    assert(ui_save_settings(path, v9));
    assert(ui_load_settings(path, &s));
    assert(!strcmp(s.font_family, "Menlo"));
    /* A v8 file (four-token editor line, no family) upgrades with v9 defaults. */
    write_bytes(path, "fangcun-ui-v8\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1\n\n\n\n\n\n\n\n\n");
    assert(ui_load_settings(path, &s));
    assert(s.font_size == 13 && s.tab_size == 4 && !s.use_tabs && s.soft_wrap == 1 &&
           s.auto_close_brackets == 1 && !s.font_family[0] && s.default_eol == 1);
    /* v9 refuses an out-of-range font size and a truncated editor line. */
    write_bytes(path, "fangcun-ui-v9\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 73 4 0 1 1\n\n");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "fangcun-ui-v9\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0\n");
    assert(!ui_load_settings(path, &s));
    /* Saving refuses out-of-range editor fields. */
    v9 = ui_default_settings();
    v9.tab_size = 17;
    assert(!ui_save_settings(path, v9));
    v9 = ui_default_settings();
    v9.font_size = 5;
    assert(!ui_save_settings(path, v9));

    /* v12: the model list round-trips; defaults start empty with no default. */
    assert(s.model_count == 0 && s.default_model == -1);
    v9 = ui_default_settings();
    v9.model_count = 2;
    v9.default_model = 1;
    snprintf(v9.models[0].name, sizeof v9.models[0].name, "%s", "本地快速");
    v9.models[0].provider = FC_AGENT_OPENAI;
    snprintf(v9.models[0].base_url, sizeof v9.models[0].base_url, "%s", "https://api.openai.com/v1");
    snprintf(v9.models[0].api_key, sizeof v9.models[0].api_key, "%s", "sk-a");
    snprintf(v9.models[0].model, sizeof v9.models[0].model, "%s", "gpt-4o-mini");
    v9.models[0].context_window = 128000;
    snprintf(v9.models[1].name, sizeof v9.models[1].name, "%s", "深度");
    v9.models[1].provider = FC_AGENT_ANTHROPIC;
    v9.models[1].base_url[0] = 0;
    snprintf(v9.models[1].api_key, sizeof v9.models[1].api_key, "%s", "sk-ant-a");
    snprintf(v9.models[1].model, sizeof v9.models[1].model, "%s", "claude-sonnet-4");
    v9.models[1].context_window = 200000;
    assert(ui_save_settings(path, v9));
    assert(ui_load_settings(path, &s));
    assert(s.model_count == 2 && s.default_model == 1 &&
           !strcmp(s.models[0].name, "本地快速") && !strcmp(s.models[0].api_key, "sk-a") &&
           s.models[0].context_window == 128000 &&
           s.models[1].provider == FC_AGENT_ANTHROPIC && !s.models[1].base_url[0] &&
           !strcmp(s.models[1].model, "claude-sonnet-4"));
    /* v11 single-Agent config migrates into one default model. */
    write_bytes(path, "fangcun-ui-v11\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0 1 1\nSarasa\n3\nhttps://api.deepseek.com/v1\nsk-old\ndeepseek-chat\n128000\n");
    assert(ui_load_settings(path, &s));
    assert(s.model_count == 1 && s.default_model == 0 &&
           s.models[0].provider == FC_AGENT_CUSTOM &&
           !strcmp(s.models[0].base_url, "https://api.deepseek.com/v1") &&
           !strcmp(s.models[0].api_key, "sk-old") &&
           !strcmp(s.models[0].model, "deepseek-chat") &&
           s.models[0].context_window == 128000 &&
           !strcmp(s.models[0].name, "deepseek-chat"));
    /* v10 upgrades the same way with the default context window; provider 0
       simply yields an empty list. */
    write_bytes(path, "fangcun-ui-v10\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0 1 1\nSarasa\n2\nhttps://x\nsk\nm\n");
    assert(ui_load_settings(path, &s));
    assert(s.model_count == 1 && s.models[0].context_window == 0);
    write_bytes(path, "fangcun-ui-v10\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0 1 1\nSarasa\n0\n\n\n\n");
    assert(ui_load_settings(path, &s));
    assert(s.model_count == 0 && s.default_model == -1 && !strcmp(s.font_family, "Sarasa"));
    /* v9 keeps every old field and gains an empty model list. */
    write_bytes(path, "fangcun-ui-v9\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0 1 1\nSarasa\n");
    assert(ui_load_settings(path, &s));
    assert(s.model_count == 0 && !strcmp(s.font_family, "Sarasa"));
    /* v12 refuses a bad count/default pair, a bad provider and a short block. */
    write_bytes(path, "fangcun-ui-v12\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0 1 1\nSarasa\n2 5\n");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "fangcun-ui-v12\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0 1 1\nSarasa\n1 0\nn\n9\nu\nk\nm\n1000\n");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "fangcun-ui-v12\n0 1 0\nc\nc++\ncmake\n/bin/git\nNinja\n1 0 1 1 13 4 0 1 1\nSarasa\n1 0\nn\n2\nu\nk\nm\n");
    assert(!ui_load_settings(path, &s));
    /* Saving refuses an out-of-range model list and a bad default index. */
    v9 = ui_default_settings();
    v9.model_count = FC_MODEL_MAX + 1;
    assert(!ui_save_settings(path, v9));
    v9 = ui_default_settings();
    v9.model_count = 1;
    v9.default_model = 3;
    assert(!ui_save_settings(path, v9));
    v9 = ui_default_settings();
    v9.model_count = 1;
    v9.default_model = 0;
    v9.models[0].context_window = 100000001;
    assert(!ui_save_settings(path, v9));
    /* JSON output: saving writes a versioned object, not the line format. */
    {
        ui_settings j = ui_default_settings();
        assert(ui_save_settings(path, j));
        const char *text = read_all(path);
        assert(text && text[0] == '{');
        const char *vpos = text ? strstr(text, "\"version\":") : NULL;
        assert(vpos && atoi(vpos + strlen("\"version\":")) == 4);
    }
    /* JSON roundtrip keeps unicode, spaces and newlines in every field. */
    {
        ui_settings full = ui_default_settings();
        snprintf(full.lang_code, sizeof full.lang_code, "%s", "en"); full.theme = UI_THEME_DARK; full.text_zoom = -1;
        snprintf(full.cc_path, sizeof full.cc_path, "%s", "/opt/方寸 tools/clang");
        ui_note_recent_folder(&full, "/tmp/we ird\npath");
        full.model_count = 1; full.default_model = 0;
        snprintf(full.models[0].name, sizeof full.models[0].name, "%s", "本地 快速");
        full.models[0].provider = FC_AGENT_OPENAI;
        snprintf(full.models[0].api_key, sizeof full.models[0].api_key, "%s", "sk-\nkey");
        assert(ui_save_settings(path, full));
        assert(ui_load_settings(path, &s));
        assert(!strcmp(s.cc_path, full.cc_path));
        assert(s.recent_count == 1 && !strcmp(s.recent_folders[0], "/tmp/we ird\npath"));
        assert(!strcmp(s.models[0].name, "本地 快速") &&
               !strcmp(s.models[0].api_key, "sk-\nkey"));
    }
    /* JSON roundtrip keeps the v13 run block (flags, libs, args, cwd, env). */
    {
        ui_settings full = ui_default_settings();
        snprintf(full.extra_cflags, sizeof full.extra_cflags, "%s", "-O2 -Wall");
        snprintf(full.extra_cxxflags, sizeof full.extra_cxxflags, "%s", "-O3");
        snprintf(full.link_libs, sizeof full.link_libs, "%s", "-lm -lpthread");
        snprintf(full.run_args, sizeof full.run_args, "%s", "hello world");
        snprintf(full.run_cwd, sizeof full.run_cwd, "%s", "/tmp");
        snprintf(full.run_env, sizeof full.run_env, "%s", "FC_TEST_VAR=1;FC_OTHER=two");
        assert(ui_save_settings(path, full));
        assert(ui_load_settings(path, &s));
        assert(!strcmp(s.extra_cflags, "-O2 -Wall") && !strcmp(s.extra_cxxflags, "-O3") &&
               !strcmp(s.link_libs, "-lm -lpthread") && !strcmp(s.run_args, "hello world") &&
               !strcmp(s.run_cwd, "/tmp") && !strcmp(s.run_env, "FC_TEST_VAR=1;FC_OTHER=two"));
    }
    /* A config without a run block loads with empty run fields. */
    {
        ui_settings minimal = ui_default_settings();
        assert(ui_save_settings(path, minimal));
        assert(ui_load_settings(path, &s));
        assert(!s.extra_cflags[0] && !s.extra_cxxflags[0] && !s.link_libs[0] &&
               !s.run_args[0] && !s.run_cwd[0] && !s.run_env[0]);
    }
    /* JSON tolerance: minimal file, unknown fields, and rejections. */
    write_bytes(path, "{\"version\":1}");
    assert(ui_load_settings(path, &s) && !s.lang_code[0] &&
           s.model_count == 0 && s.default_model == -1);
    write_bytes(path, "{\"version\":1,\"future\":{\"a\":1},\"x\":\"y\"}");
    assert(ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":5}");   /* 未来版本仍被拒 */
    assert(!ui_load_settings(path, &s));
    /* P3：未知语言 code 保留原值（语言包卸载后重装即恢复），不再判坏档 */
    write_bytes(path, "{\"version\":2,\"language\":\"fr\"}");
    assert(ui_load_settings(path, &s) && !strcmp(s.lang_code, "fr"));
    write_bytes(path, "{\"version\":1,\"textZoom\":12}");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,\"editor\":{\"fontSize\":5}}");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,\"editor\":{\"softWrap\":\"yes\"}}");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,\"toolchain\":{\"searchDirs\":[\"a\",\"b\",\"c\",\"d\",\"e\",\"f\",\"g\",\"h\",\"i\"]}}");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,\"recentFolders\":[\"\",\"/x\"]}");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,\"agent\":{\"models\":[{\"name\":\"m\"}]}}");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,\"agent\":{\"models\":[],\"defaultModel\":0}}");
    assert(!ui_load_settings(path, &s));
    write_bytes(path, "{\"version\":1,\"agent\":{\"models\":[{\"provider\":\"custom\",\"name\":\"n\"}]}}");
    assert(ui_load_settings(path, &s) && s.model_count == 1 &&
           s.default_model == 0 && s.models[0].provider == FC_AGENT_CUSTOM);
    /* The legacy txt sibling upgrades into JSON and is renamed to .bak. */
    {
        char txt[FC_PATH_CAP], bak[FC_PATH_CAP];
        assert(snprintf(txt, sizeof txt, "%sconfig/ui-settings.txt", install) < (int)sizeof txt);
        assert(snprintf(bak, sizeof bak, "%s.bak", txt) < (int)sizeof bak);
        remove(bak);
        write_bytes(txt, "fangcun-ui-v12\n1 2 3\n/cc\n/cxx\n/cmake\n/git\nMinGW Makefiles\n"
                         "1 1 1 0 16 2 1 0 1\nMy Font\n1 0\nTest\n2\nhttps://x.example/v1\n"
                         "sk-1\nm-1\n64000\nd0\nd1\n\n\n\n\n\n\n/work/one\n");
        remove(path);
        ui_settings m = ui_default_settings();
        assert(ui_load_settings_migrating(path, &m));
        assert(!strcmp(m.lang_code, "en") && m.theme == UI_THEME_DARK && m.text_zoom == 3);
        assert(!strcmp(m.git_path, "/git") && !strcmp(m.generator, "MinGW Makefiles"));
        assert(!strcmp(m.font_family, "My Font") && m.font_size == 16 &&
               m.tab_size == 2 && m.use_tabs && !m.soft_wrap);
        assert(m.model_count == 1 && m.default_model == 0 &&
               m.models[0].provider == FC_AGENT_OPENAI &&
               !strcmp(m.models[0].name, "Test") &&
               m.models[0].context_window == 64000);
        assert(!strcmp(m.toolchain_dirs[0], "d0") && !strcmp(m.toolchain_dirs[1], "d1"));
        assert(m.recent_count == 1 && !strcmp(m.recent_folders[0], "/work/one"));
        const char *text = read_all(path);
        assert(text && text[0] == '{');
        text = read_all(bak);
        assert(text && !strncmp(text, "fangcun-ui-v12", 14));
        /* A corrupt txt sibling never outranks the JSON file. */
        write_bytes(txt, "garbage-not-a-format");
        ui_settings m2 = ui_default_settings();
        assert(ui_load_settings_migrating(path, &m2));
        assert(!strcmp(m2.lang_code, "en") && m2.model_count == 1);
        remove(txt);
        remove(bak);
    }
    puts("PASS: install-dir json path, legacy migration, zh/en text catalog, results, defaults, v5 folders, v4/v3/v2 upgrades, v8 editor line, v9 editor fields, v10/v11 agent migration, v12 model list, json roundtrip/tolerance, txt sibling upgrade");
    return 0;
}
