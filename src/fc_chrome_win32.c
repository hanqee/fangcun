/* 0130（0010 阶段2a）：Windows 自绘标题条。
 * 流式首元素：draw_frame 首调绘制，下方工具条/主布局/状态栏自然顺延，
 * main.c 布局零改动。命中区每帧上报给 CUI（WM_NCHITTEST 判 HTCLIENT/HTCAPTION）。
 * 折叠菜单为 IDEA 式单一合并浮层（cui_menu_begin 弹层内按顶层菜单分组）。 */
#include "fc_chrome.h"
#include <windows.h>

#define FC_CAPTION_H  32.0f   /* 标题条高度（客户区像素） */
#define FC_BTN        28.0f   /* ≡ 钮边长 */
#define FC_SYS_W      36.0f   /* 窗口控制钮宽 */

static void fc_sys_button(cui_ctx *ui, cui_app *app, const char *glyph, UINT syscmd,
                          bool toggle_max, cui_rect *out) {
    bool clicked = cui_button_ex(ui, glyph, &(cui_button_opts){
        .variant = CUI_BUTTON_SECONDARY, .size = CUI_SIZE_SM });
    if (out) *out = cui_last_rect(ui);
    if (!clicked) return;
    HWND hwnd = (HWND)cui_app_native_window(app);
    if (!hwnd) return;
    if (toggle_max && syscmd == SC_MAXIMIZE && IsZoomed(hwnd)) syscmd = SC_RESTORE;
    PostMessageW(hwnd, WM_SYSCOMMAND, (WPARAM)syscmd, 0);
}

void fc_chrome_win32_draw_title_bar(cui_ctx *ui, void *app_v,
                                    const fc_chrome_host *host,
                                    const fc_menu_def *menus, int count,
                                    const char *title) {
    cui_app *app = app_v;

    cui_row(ui, .id = "fc-caption", .width = CUI_FILL, .height = CUI_PX(FC_CAPTION_H),
            .align = CUI_ALIGN_CENTER) {
        /* 0133：左端品牌区——LOGO 占位（主题强调色图标，正式 LOGO 资源接入后仅替换
           这一处绘制）＋品牌文字（中文"方寸C/C++"／英文"Fangcun C/C++"，随语言即时切换）。
           两者不可点击，落在标题拖动带内。 */
        cui_icon(ui, CUI_ICON_CODE, 16.0f, CUI_COLOR_ACCENT);
        cui_gap(ui, 6);
        cui_text_ex(ui, fc_brand_title(), &(cui_text_opts){ .font = CUI_FONT_MEDIUM,
            .size = 13.0f, .color = CUI_COLOR_TEXT_SECONDARY });
        cui_gap(ui, 8);
        /* ≡ 折叠菜单：按钮即弹层锚点；展开后在弹层内渲染七菜单合并内容 */
        cui_menu_opts mo = { .icon = CUI_ICON_MENU, .icon_only = true };
        bool folded = cui_menu_begin(ui, "fc-folded", &mo);
        cui_rect menu_r = cui_last_rect(ui);
        if (folded) {
            for (int m = 0; m < count; m++) {
                cui_menu_label(ui, fc_text(menus[m].title_key));
                for (int i = 0; i < menus[m].count; i++) {
                    const fc_menu_item_def *it = &menus[m].items[i];
                    if (it->visible && !it->visible(host->app)) continue;
                    if (it->separator_before) cui_menu_separator(ui);
                    if (it->kind == FC_MENU_SPECIAL) { host->special(ui, host->app, it); continue; }
                    const char *label = fc_text(it->label_key);
                    if (it->label_key_alt && it->alt_pred && it->alt_pred(host->app))
                        label = fc_text(it->label_key_alt);
                    if (cui_menu_item_ex(ui, label, &(cui_menu_item_opts){
                        .shortcut = it->shortcut,
                        .disabled = it->disabled && it->disabled(host->app),
                        .checked = it->checked && it->checked(host->app) }))
                        host->activate(ui, host->app, it->action);
                }
            }
            cui_menu_end(ui);
        }
        if (title && title[0])
            cui_text_ex(ui, title, &(cui_text_opts){ .color = CUI_COLOR_TEXT_SECONDARY,
                                                      .size = 13.0f, .align = CUI_TEXT_LEFT });
        cui_row(ui, .width = CUI_FILL, .height = CUI_FILL,
                .justify = CUI_JUSTIFY_END) {
            /* 0132：右端先画宿主工具组（← →、面板开关、分隔线、齿轮），
               再跟窗口控制钮；可点击区整体并入 sys_buttons 上报命中。 */
            float tools_x = 0;
            if (host->caption_tools) {
                cui_row(ui, .gap = 4, .align = CUI_ALIGN_CENTER)
                    host->caption_tools(ui, host->app, &tools_x);
                cui_gap(ui, 8);
            }
            fc_sys_button(ui, app, "\xe2\x80\x94", SC_MINIMIZE, false, NULL);        /* — */
            fc_sys_button(ui, app, "\xe2\x96\xa1", SC_MAXIMIZE, true, NULL);        /* □ */
            cui_rect close_r;
            /* 0132：关闭钮字形修正为 U+2715 ✕（原 \xe2\x9d\xaf 是右尖括号 ❯） */
            fc_sys_button(ui, app, "\xe2\x9c\x95", SC_CLOSE, false, &close_r);      /* ✕ */
            /* 上报命中区：≡ 钮与右侧按钮带（工具组＋三钮并集，含其间分隔与间隙） */
            float left = tools_x > 0 ? tools_x : close_r.x - 2 * FC_SYS_W;
            float right = close_r.x + close_r.w;
            cui_caption_regions cap = {
                .height = (int)FC_CAPTION_H,
                .menu_btn = menu_r,
                .sys_buttons = (cui_rect){ left, 0, right - left, FC_CAPTION_H } };
            cui_app_set_caption_regions(app, &cap);
        }
    }
}
