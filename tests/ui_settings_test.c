#include "../src/ui_settings.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void write_bytes(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(text, 1, strlen(text), f) == strlen(text));
    assert(!fclose(f));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char path[FC_PATH_CAP];
    char expected[FC_PATH_CAP];
    assert(snprintf(expected, sizeof expected, "%s/.fangcun/ui-settings.txt", argv[1]) < (int)sizeof expected);
    /* ui_settings_path resolves from HOME; tested in a fresh subprocess environment. */
    char resolved[FC_PATH_CAP];
    assert(ui_settings_path(resolved, sizeof resolved) && !strcmp(resolved, expected));
    assert(snprintf(path, sizeof path, "%s/ui-settings.txt", argv[1]) < (int)sizeof path);
    ui_settings s = ui_default_settings();
    assert(s.language == UI_ZH_CN && s.theme == UI_THEME_SYSTEM);
    assert(!ui_load_settings(path, &s) && s.language == UI_ZH_CN);
    for (int key = 0; key < UI_TEXT_COUNT; key++) {
        assert(*ui_text(UI_ZH_CN, (ui_text_key)key));
        assert(*ui_text(UI_EN, (ui_text_key)key));
    }
    assert(!strcmp(ui_text(UI_ZH_CN, UI_FILE), "文件"));
    assert(!strcmp(ui_text(UI_EN, UI_FILE), "File"));
    assert(!strcmp(ui_result_text(UI_ZH_CN, FC_COMPILE_FAILED), "编译或链接失败，未运行程序"));
    assert(!strcmp(ui_result_text(UI_EN, FC_COMPILE_FAILED), "Compilation or linking failed; program not run"));
    assert(ui_save_settings(path, (ui_settings){ UI_EN, UI_THEME_DARK }));
    assert(ui_load_settings(path, &s) && s.language == UI_EN && s.theme == UI_THEME_DARK);
    assert(ui_save_settings(path, (ui_settings){ UI_ZH_CN, UI_THEME_LIGHT }));
    assert(ui_load_settings(path, &s) && s.language == UI_ZH_CN && s.theme == UI_THEME_LIGHT);
    assert(ui_save_settings(path, ui_default_settings()));
    assert(ui_load_settings(path, &s) && s.language == UI_ZH_CN && s.theme == UI_THEME_SYSTEM);
    write_bytes(path, "fangcun-ui-v1 2 2\n");
    assert(!ui_load_settings(path, &s) && s.language == UI_ZH_CN && s.theme == UI_THEME_SYSTEM);
    write_bytes(path, "fangcun-ui-v1 1 2 trailing\n");
    assert(!ui_load_settings(path, &s) && s.language == UI_ZH_CN);
    write_bytes(path, "fangcun-ui-v1 1 2");
    assert(ui_load_settings(path, &s) && s.language == UI_EN && s.theme == UI_THEME_DARK);
    write_bytes(path, "fangcun-ui-v1 1 2 extra");
    assert(!ui_load_settings(path, &s));
    assert(!ui_save_settings(path, (ui_settings){ (ui_language)2, UI_THEME_DARK }));
    puts("PASS: complete zh/en text catalog, results, defaults, theme modes, persistence and invalid fallback");
    return 0;
}
