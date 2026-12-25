#include "i18n.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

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

#define FC_BUILTIN_COUNT ((int)(sizeof builtin / sizeof builtin[0]))

int fc_bundle_count(void) { return FC_BUILTIN_COUNT; }

const fc_bundle *fc_bundle_at(int index) {
    return (unsigned)index < (unsigned)FC_BUILTIN_COUNT ? &builtin[index] : NULL;
}

/* locale code 比较：不区分大小写，'-' 与 '_' 等价，遇界符停止。 */
static int code_char(char c) {
    if (c == '_' || c == '.') return '-';
    if (c >= 'A' && c <= 'Z') return (char)(c + 32);
    return c;
}

static int code_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if ((char)code_char(*a) != (char)code_char(*b)) return 0;
    return *a == *b;
}

/* 主语言子标签（首段）不区分大小写比较。 */
static int primary_eq(const char *a, const char *b) {
    for (;; a++, b++) {
        char x = *a, y = *b;
        if (x == '-' || x == '_' || x == '.') x = 0;
        if (y == '-' || y == '_' || y == '.') y = 0;
        if (!x || !y) return x == y;
        x = (char)code_char(x); y = (char)code_char(y);
        if (x != y) return 0;
    }
}

const fc_bundle *fc_bundle_find(const char *code) {
    if (!code || !*code) return NULL;
    for (int i = 0; i < FC_BUILTIN_COUNT; i++)
        if (code_eq(builtin[i].code, code)) return &builtin[i];
    for (int i = 0; i < FC_BUILTIN_COUNT; i++)
        if (primary_eq(builtin[i].code, code)) return &builtin[i];
    return NULL;
}

const char *fc_locale_default_code(char *out, size_t cap) {
    if (!out || !cap) return NULL;
    out[0] = 0;
#if defined(_WIN32)
    LANGID lid = GetUserDefaultUILanguage();
    snprintf(out, cap, PRIMARYLANGID(lid) == LANG_CHINESE ? "zh-CN" : "en");
#elif defined(__APPLE__)
    CFLocaleRef loc = CFLocaleCopyCurrent();
    if (loc) {
        CFStringRef id = CFLocaleGetIdentifier(loc);
        char buf[64];
        if (id && CFStringGetCString(id, buf, sizeof buf, kCFStringEncodingUTF8))
            snprintf(out, cap, "%s", buf);
        CFRelease(loc);
    }
#else
    const char *e = getenv("LC_ALL");
    if (!e || !*e) e = getenv("LC_MESSAGES");
    if (!e || !*e) e = getenv("LANG");
    if (e) snprintf(out, cap, "%s", e);   /* 形如 "zh_CN.UTF-8"，交由 find 归一 */
#endif
    return out;
}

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

#define FC_FORMAT_MAX_ARGS 8

const char *fc_format(char *out, size_t cap, ui_text_key key, ...) {
    if (!out || !cap) return out ? out : "";
    out[0] = 0;
    const char *tpl = fc_text(key);
    struct { int is_int; const char *s; int i; } slot[FC_FORMAT_MAX_ARGS];
    unsigned char seen[FC_FORMAT_MAX_ARGS] = { 0 };
    int next_expected = 0;
    size_t o = 0;
    va_list ap;
    va_start(ap, key);
    for (const char *p = tpl; *p;) {
        const char *end = NULL;
        int idx = -1, want_int = 0;
        if (*p == '{' && p[1] >= '0' && p[1] < '0' + FC_FORMAT_MAX_ARGS) {
            idx = p[1] - '0';
            if (p[2] == '}') end = p + 3;
            else if (p[2] == ':' && p[3] == 'd' && p[4] == '}') {
                want_int = 1; end = p + 5;
            }
        }
        if (!end || (!seen[idx] && idx > next_expected) ||
            (seen[idx] && slot[idx].is_int != want_int)) {
            if (o + 1 < cap) out[o++] = *p;   /* 非法或类型冲突：原样输出 */
            p++;
            continue;
        }
        if (!seen[idx]) {
            seen[idx] = 1;
            next_expected++;
            slot[idx].is_int = want_int;
            if (want_int) slot[idx].i = va_arg(ap, int);
            else slot[idx].s = va_arg(ap, const char *);
        }
        char num[16];
        const char *ins;
        if (slot[idx].is_int) {
            snprintf(num, sizeof num, "%d", slot[idx].i);
            ins = num;
        } else {
            ins = slot[idx].s ? slot[idx].s : "";
        }
        for (; *ins && o + 1 < cap; ins++) out[o++] = *ins;
        p = end;
    }
    va_end(ap);
    /* 截断可能停在 UTF-8 序列中间：回找序列首字节，整段丢弃残缺序列。 */
    if (o > 0) {
        size_t i = o;
        while (i > 0 && ((unsigned char)out[i - 1] & 0xC0) == 0x80) i--;
        if (i > 0 && (unsigned char)out[i - 1] >= 0xC0) {
            unsigned char lead = (unsigned char)out[i - 1];
            size_t want = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
            if (o - (i - 1) < want) o = i - 1;
        }
    }
    out[o] = 0;
    return out;
}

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
