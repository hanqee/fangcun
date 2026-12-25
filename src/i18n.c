#include "i18n.h"
#include <stddef.h>
#include <string.h>

extern const char *const fc_i18n_zh[UI_TEXT_COUNT];
extern const char *const fc_i18n_en[UI_TEXT_COUNT];

/* 内置语言注册表。首项为出厂默认语言。 */
static const fc_bundle builtin[2] = {
    { "zh-CN", "简体中文", fc_i18n_zh, 0 },
    { "en", "English", fc_i18n_en, 0 },
};

static const fc_bundle *active_bundle = &builtin[UI_ZH_CN];

const fc_bundle *fc_bundle_builtin(int index) {
    return (unsigned)index < sizeof builtin / sizeof builtin[0] ?
        &builtin[index] : NULL;
}

void fc_bundle_activate(const fc_bundle *bundle) {
    if (bundle && bundle->table) active_bundle = bundle;
}

const fc_bundle *fc_bundle_active(void) { return active_bundle; }

const char *fc_text(ui_text_key key) {
    if ((unsigned)key >= UI_TEXT_COUNT) return "";
    const char *s = active_bundle->table[key];
    if (s) return s;
    s = fc_i18n_en[key];          /* 回退链：活动语言 → base（英语） */
    return s ? s : "";
}

/* fc_result 按下标映射（single_file.h 约定：只追加）。 */
static ui_text_key result_key(fc_result result) {
    static const ui_text_key keys[] = {
        UI_RESULT_OK, UI_RESULT_INVALID, UI_RESULT_IO, UI_RESULT_CONFLICT,
        UI_RESULT_TOO_LARGE, UI_RESULT_TOOL_MISSING, UI_RESULT_COMPILE_FAILED,
        UI_RESULT_RUN_FAILED, UI_RESULT_TIMED_OUT, UI_RESULT_CMAKE_MISSING,
        UI_RESULT_UNSUPPORTED, UI_RESULT_CANCELLED,
    };
    return (unsigned)result < sizeof keys / sizeof keys[0] ?
        keys[result] : UI_RESULT_UNKNOWN;
}

const char *fc_result_text(fc_result result) { return fc_text(result_key(result)); }

const char *fc_brand_title(void) {
    return strncmp(active_bundle->code, "zh", 2) == 0 ?
        "方寸C/C++" : "Fangcun C/C++";
}

const char *ui_text(ui_language language, ui_text_key key) {
    const fc_bundle *b = fc_bundle_builtin(language);
    if (!b || (unsigned)key >= UI_TEXT_COUNT) return "";
    return b->table[key];
}

const char *ui_result_text(ui_language language, fc_result result) {
    return ui_text(language, result_key(result));
}
