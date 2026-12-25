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

int main(void) {
    /* 1. 内置两语言全量：任何键不得为 NULL／空串 */
    for (int key = 0; key < UI_TEXT_COUNT; key++) {
        assert(ui_text(UI_ZH_CN, (ui_text_key)key) && *ui_text(UI_ZH_CN, (ui_text_key)key));
        assert(ui_text(UI_EN, (ui_text_key)key) && *ui_text(UI_EN, (ui_text_key)key));
    }

    /* 2. 迁移后语义与旧表一致（抽查原位置数组的对应值） */
    assert(!strcmp(ui_text(UI_ZH_CN, UI_FILE), "文件"));
    assert(!strcmp(ui_text(UI_EN, UI_FILE), "File"));
    assert(!strcmp(ui_text(UI_ZH_CN, UI_EXECUTE_MENU), "执行"));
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

    printf("PASS: i18n core (%d keys, completeness + fallback + brand)\n", UI_TEXT_COUNT);
    return 0;
}
