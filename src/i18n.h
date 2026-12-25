#ifndef FANGCUN_I18N_H
#define FANGCUN_I18N_H

#include "single_file.h"

/* 内置语言。取值即 fc_bundle_builtin() 的下标，与 config 中
   ui_lang_names 的 "zh-CN" / "en" 一一对应（P3 起放宽为任意 locale code）。 */
typedef enum { UI_ZH_CN = 0, UI_EN = 1 } ui_language;

/* 界面文案键。唯一来源是 i18n_keys.inl，只追加不插入。 */
typedef enum {
#define X(id, zh_text) id,
#include "i18n_keys.inl"
#undef X
    UI_TEXT_COUNT
} ui_text_key;

/* 一种语言的文案表。table 长 UI_TEXT_COUNT，NULL 项表示未译，
   fc_text 沿回退链落到 base（英语）表。dynamic 预留给语言包层。 */
typedef struct {
    const char *code;
    const char *native_name;
    const char *const *table;
    int dynamic;
} fc_bundle;

const fc_bundle *fc_bundle_builtin(int index);      /* 越界返回 NULL */
void fc_bundle_activate(const fc_bundle *bundle);   /* NULL 保持当前活动语言 */
const fc_bundle *fc_bundle_active(void);

/* 注册表遍历（当前为内置两语言，P4 语言包并入后可见）。 */
int fc_bundle_count(void);
const fc_bundle *fc_bundle_at(int index);
/* 按 locale code 找包：先不区分大小写精确匹配（'-' 与 '_' 等价），
   再按主语言子标签前缀匹配（"en-US"→en，"zh_CN"→zh-CN）。找不到返回 NULL。 */
const fc_bundle *fc_bundle_find(const char *code);
/* 侦测系统界面语言，写入 out（如 "zh-CN"／"en"／"ja_JP"），
   无法判定时 out 为空串。返回 out，参数非法返回 NULL。 */
const char *fc_locale_default_code(char *out, size_t cap);

const char *fc_text(ui_text_key key);               /* 活动语言 → en → "" */
/* 占位格式化：取 fc_text(key) 模板填充参数到 out，返回 out。
   模板语法：{N} 取第 N 个参数（字符串），{N:d} 取整数（十进制）。
   参数为变长列表，按模板中索引首次出现顺序、自 0 连续升序给出；
   同一索引可重复使用。非法占位符（越界、乱序首现、缺右括号）按
   原文输出，绝不解释为 printf 转换——语言包文本因此不可注入格式串。
   模板作者（含未来语言包）不得改动某索引的参数类型。 */
const char *fc_format(char *out, size_t cap, ui_text_key key, ...);
const char *fc_result_text(fc_result result);
const char *fc_brand_title(void);                   /* 品牌文字，不参与翻译 */

/* 兼容入口：按内置语言直接查表（既有测试与个别调用点使用）。 */
const char *ui_text(ui_language language, ui_text_key key);
const char *ui_result_text(ui_language language, fc_result result);

#endif
