/* i18n 核心层：内置表完整性、回退链、越界防护、品牌文字。
   纯查表逻辑，无 UI 依赖，直接编译三个 i18n 源文件运行。 */
#include "../src/i18n.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* 模拟一个只翻译了两条的语言包（dynamic 表形态，P4 的前身）。 */
static const char *const partial_ja[UI_TEXT_COUNT] = {
    [UI_FILE] = "ファイル",
    [UI_SAVE] = "保存",
};

/* 提取模板占位符全序列（含重复），如 "{0:d} 空格" → "0:d;"、
   "{0}{0}" → "0;0;"。zh 与 en 表同键序列必须一致。 */
static void placeholder_sig(const char *t, char *out, size_t cap) {
    size_t o = 0;
    out[0] = 0;
    for (const char *p = t; *p; p++) {
        int n = 0;
        char piece[8];
        if (p[0] == '{' && p[1] >= '0' && p[1] <= '7') {
            if (p[2] == '}') n = snprintf(piece, sizeof piece, "%c;", p[1]);
            else if (p[2] == ':' && p[3] == 'd' && p[4] == '}')
                n = snprintf(piece, sizeof piece, "%c:d;", p[1]);
            if (n > 0 && o + (size_t)n < cap) {
                memcpy(out + o, piece, (size_t)n);
                o += (size_t)n;
                out[o] = 0;
                p += (piece[1] == ':') ? 4 : 2;
            }
        }
    }
}

int main(void) {
    /* 1. 内置两语言全量：任何键不得为 NULL／空串 */
    for (int key = 0; key < UI_TEXT_COUNT; key++) {
        assert(ui_text(UI_ZH_CN, (ui_text_key)key) && *ui_text(UI_ZH_CN, (ui_text_key)key));
        assert(ui_text(UI_EN, (ui_text_key)key) && *ui_text(UI_EN, (ui_text_key)key));
    }

    /* 2. 迁移后语义与旧表一致（抽查原位置数组的对应值） */
    assert(!strcmp(ui_text(UI_ZH_CN, UI_FILE), "文件"));
    assert(!strcmp(ui_text(UI_EN, UI_FILE), "File"));
    assert(!strcmp(ui_text(UI_ZH_CN, UI_RUN_MENU), "运行"));
    assert(!strcmp(ui_text(UI_EN, UI_RUN_MENU), "Run"));
    assert(!strcmp(ui_text(UI_EN, UI_TOOLS_MENU), "Tools"));
    assert(!strcmp(ui_text(UI_ZH_CN, UI_COMPILER_DIR), "编译器目录"));
    assert(!strcmp(ui_text(UI_EN, UI_GIT_AUTO_HINT),
                    "Empty = auto (PATH → common install folders)"));
    assert(!strcmp(ui_result_text(UI_ZH_CN, FC_COMPILE_FAILED), "编译或链接失败，未运行程序"));
    assert(!strcmp(ui_result_text(UI_EN, FC_CMAKE_MISSING),
                    "CMake missing; configure its path in Tools > Options"));
    assert(!strcmp(ui_result_text(UI_EN, (fc_result)9999), "Unknown result"));

    /* 3. 默认活动语言为 zh-CN，fc_text 走活动表 */
    assert(!strcmp(fc_bundle_active()->code, "zh-CN"));
    assert(!strcmp(fc_text(UI_FILE), "文件"));

    /* 4. 回退链：活动表 NULL 项落英语 base；恢复后回中文 */
    const fc_bundle ja = { "ja", "日本語", partial_ja, 1 };
    fc_bundle_activate(&ja);
    assert(!strcmp(fc_text(UI_FILE), "ファイル"));
    assert(!strcmp(fc_text(UI_SAVE), "保存"));
    assert(!strcmp(fc_text(UI_BUILD_RUN), "Build & Run"));   /* 未译 → en */
    assert(!strcmp(fc_result_text(FC_TIMED_OUT), "Timed out"));
    fc_bundle_activate(fc_bundle_builtin(UI_ZH_CN));
    assert(!strcmp(fc_text(UI_BUILD_RUN), "构建并运行"));

    /* 5. 越界与空指针防护 */
    assert(fc_bundle_builtin(-1) == NULL && fc_bundle_builtin(2) == NULL);
    fc_bundle_activate(NULL);                                /* 保持当前 */
    assert(!strcmp(fc_bundle_active()->code, "zh-CN"));
    assert(!strcmp(fc_text((ui_text_key)UI_TEXT_COUNT), ""));
    assert(!strcmp(ui_text(UI_EN, (ui_text_key)UI_TEXT_COUNT), ""));

    /* 6. 品牌文字：zh 前缀语言用中文品牌，其余用英文品牌 */
    assert(!strcmp(fc_brand_title(), "方寸C/C++"));
    fc_bundle_activate(fc_bundle_builtin(UI_EN));
    assert(!strcmp(fc_brand_title(), "Fangcun C/C++"));
    fc_bundle_activate(&ja);
    assert(!strcmp(fc_brand_title(), "Fangcun C/C++"));
    fc_bundle_activate(fc_bundle_builtin(UI_ZH_CN));

    /* 7. 两表占位符序列一致，且表内不得残留 printf 转换符 */
    for (int key = 0; key < UI_TEXT_COUNT; key++) {
        const char *z = ui_text(UI_ZH_CN, (ui_text_key)key);
        const char *e = ui_text(UI_EN, (ui_text_key)key);
        char sz[64], se[64];
        placeholder_sig(z, sz, sizeof sz);
        placeholder_sig(e, se, sizeof se);
        assert(!strcmp(sz, se));
        assert(!strstr(z, "%d") && !strstr(z, "%s"));
        assert(!strstr(e, "%d") && !strstr(e, "%s"));
    }

    /* 8. fc_format：整数、字符串、双参数、复用与非法占位符 */
    char buf[64];
    assert(fc_format(buf, sizeof buf, UI_TOO_MANY_TABS, 12) == buf);
    assert(!strcmp(buf, "打开的标签页过多（最多 12 个）"));
    assert(!strcmp(fc_format(buf, sizeof buf, UI_CURSOR_POS, 3, 47), "行 3, 列 47"));
    assert(!strcmp(fc_format(buf, sizeof buf, UI_PROJECT_CREATED, "demo"),
                   "已创建项目 demo"));
    fc_bundle_activate(fc_bundle_builtin(UI_EN));
    assert(!strcmp(fc_format(buf, sizeof buf, UI_INDENT_SPACES, 4), "4 spaces"));
    fc_bundle_activate(fc_bundle_builtin(UI_ZH_CN));

    /* 动态包验证复用与非法序列（{1} 先于 {0} 乱序 → 原样输出） */
    static const char *const fmt_ja[UI_TEXT_COUNT] = {
        [UI_FILE] = "ファイル{0}と{0}",           /* 复用同一字符串参数 */
        [UI_SAVE] = "順不同{1}",                 /* 乱序首现 → 原样 */
        [UI_BUILD_RUN] = "型不一致{0}{0:d}",     /* 复用改型 → 原样 */
        [UI_HELP] = "数字{0:d}と{1}",            /* int 后接 string */
    };
    const fc_bundle fmtja = { "ja", "日本語", fmt_ja, 1 };
    fc_bundle_activate(&fmtja);
    assert(!strcmp(fc_format(buf, sizeof buf, UI_FILE, "X"), "ファイルXとX"));
    assert(!strcmp(fc_format(buf, sizeof buf, UI_SAVE, "X"), "順不同{1}"));
    assert(!strcmp(fc_format(buf, sizeof buf, UI_BUILD_RUN, "Y"), "型不一致Y{0:d}"));
    assert(!strcmp(fc_format(buf, sizeof buf, UI_HELP, 5, "z"), "数字5とz"));

    /* 9. 截断：停在 UTF-8 序列中间时整段丢弃；cap=0 不写不崩 */
    char tiny[6];
    fc_format(tiny, sizeof tiny, UI_FILE, "很长的名字.c");
    assert(!strcmp(tiny, "フ"));       /* 第 2 假名只剩 2/3 字节 → 整段丢弃 */
    fc_format(tiny, sizeof tiny, UI_FILE, (const char *)NULL);
    assert(!strcmp(tiny, "フ"));
    fc_bundle_activate(fc_bundle_builtin(UI_EN));   /* "Project {0} created" */
    fc_format(tiny, sizeof tiny, UI_PROJECT_CREATED, "demo_long_name");
    assert(!strcmp(tiny, "Proje"));    /* 纯 ASCII 截到 5 字节 */
    assert(fc_format(tiny, 0, UI_FILE, "x") == tiny);
    fc_bundle_activate(fc_bundle_builtin(UI_ZH_CN));

    /* 10. P3 注册表遍历、code 查找与 OS locale 侦测 */
    assert(fc_bundle_count() == 2);
    assert(fc_bundle_at(0) == fc_bundle_builtin(UI_ZH_CN));
    assert(fc_bundle_at(1) == fc_bundle_builtin(UI_EN));
    assert(fc_bundle_at(-1) == NULL && fc_bundle_at(2) == NULL);
    assert(fc_bundle_find("zh-CN") == fc_bundle_builtin(UI_ZH_CN));
    assert(fc_bundle_find("en") == fc_bundle_builtin(UI_EN));
    assert(fc_bundle_find("EN") == fc_bundle_builtin(UI_EN));       /* 大小写 */
    assert(fc_bundle_find("zh_CN") == fc_bundle_builtin(UI_ZH_CN)); /* '_' 等价 */
    assert(fc_bundle_find("en-US") == fc_bundle_builtin(UI_EN));    /* 主子标签 */
    assert(fc_bundle_find("zh-TW") == fc_bundle_builtin(UI_ZH_CN));
    assert(fc_bundle_find("zh-Hans-CN") == fc_bundle_builtin(UI_ZH_CN));
    assert(fc_bundle_find("") == NULL && fc_bundle_find(NULL) == NULL);
    assert(fc_bundle_find("fr") == NULL);
    assert(fc_bundle_find("C") == NULL && fc_bundle_find("POSIX") == NULL);
    {   /* 侦测结果可能为空（无法判定），但必须落在缓冲区且可安全进 find */
        char os_code[32];
        assert(fc_locale_default_code(os_code, sizeof os_code) == os_code);
        (void)fc_bundle_find(os_code);   /* 任何侦测结果进查找链都不崩溃 */
        assert(fc_locale_default_code(NULL, 8) == NULL);
    }

    printf("PASS: i18n core (%d keys, completeness + fallback + brand + format + registry)\n",
           UI_TEXT_COUNT);
    return 0;
}
