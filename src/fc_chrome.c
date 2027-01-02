#include "fc_chrome.h"
#include <stdio.h>
#include <string.h>

fc_chrome_mode fc_chrome_get_mode(void) {
#if defined(__APPLE__)
    return FC_CHROME_NATIVE_MENUBAR;
#elif defined(_WIN32)
    return FC_CHROME_SELF_DRAWN;
#else
    return FC_CHROME_NATIVE_DECOR;
#endif
}

void fc_chrome_draw_menu_bar(cui_ctx *ui, const fc_chrome_host *host,
                             const fc_menu_def *menus, int count) {
    const char *prim = CUI_MOD_PRIMARY == CUI_MOD_SUPER ? "Cmd" : "Ctrl";
    cui_menu_bar_begin(ui, "menubar", NULL);
    for (int m = 0; m < count; m++) {
        if (!cui_menu_bar_menu_begin(ui, fc_text(menus[m].title_key), NULL)) continue;
        for (int i = 0; i < menus[m].count; i++) {
            const fc_menu_item_def *it = &menus[m].items[i];
            if (it->visible && !it->visible(host->app)) continue;
            if (it->separator_before) cui_menu_separator(ui);
            if (it->kind == FC_MENU_SPECIAL) {
                host->special(ui, host->app, it);
                continue;
            }
            char hintbuf[32];
            const char *shortcut = it->shortcut;
            if (it->mod_hint) {
                snprintf(hintbuf, sizeof hintbuf, "%s %s", prim, it->mod_hint);
                shortcut = hintbuf;
            } else if (it->hint_slot != FC_HINT_NONE) {
                shortcut = host->hint(host->app, it->hint_slot);
            }
            const char *label = fc_text(it->label_key);
            if (it->label_key_alt && it->alt_pred && it->alt_pred(host->app))
                label = fc_text(it->label_key_alt);
            bool clicked = cui_menu_item(ui, label,
                                         .shortcut = shortcut,
                                         .disabled = it->disabled && it->disabled(host->app),
                                         .checked = it->checked && it->checked(host->app));
            if (clicked && it->action != FC_ACTION_NONE)
                host->activate(ui, host->app, it->action);
        }
        cui_menu_bar_menu_end(ui);
    }
    cui_menu_bar_end(ui);
}
