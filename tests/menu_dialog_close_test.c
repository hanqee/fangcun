/* Headless reproduction: does a menu item that opens a dialog close the menu?
   Drives real clicks through CUI's input injection; CUI_NO_APP keeps cui.c pure C. */
#define CUI_NO_APP
#include "../third_party/cui/cui.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static cui_ctx *ui;
static bool dialog_open;

static void build_frame(void) {
    cui_menu_bar(ui, "menubar") {
        cui_menu_bar_menu(ui, "File") {
            if (cui_menu_item(ui, "New...", .shortcut = "Ctrl N")) dialog_open = true;
            cui_menu_item(ui, "Open...");
        }
        cui_menu_bar_menu(ui, "Help") { cui_menu_item(ui, "About"); }
    }
    /* Unconditional, like main.c: CUI manages open/close via the bool, and a
       skipped dialog body leaves cui__modal_state.was_open stuck. */
    cui_dialog(ui, "New Page", &dialog_open, .width = 400, .persistent = true) {
        cui_label(ui, "body");
        cui_dialog_footer(ui) { if (cui_button(ui, "Cancel")) dialog_open = false; }
    }
}

/* Find any node whose text matches; returns its rect center (layout is final
   after cui_end_frame). NULL when the widget is not built this frame. */
static bool text_center(const char *needle, float *x, float *y) {
    for (int i = 0; i < ui->node_count; i++) {
        cui_node *n = &ui->nodes[i];
        if (n->text && !strncmp(n->text, needle, strlen(needle))) {
            *x = n->rect.x + n->rect.w / 2;
            *y = n->rect.y + n->rect.h / 2;
            return true;
        }
    }
    return false;
}

static void pump(void) {
    cui_begin_frame(ui, 1.0f / 60);
    build_frame();
    cui_end_frame(ui);
}

static void click(const char *target) {
    float x, y;
    assert(text_center(target, &x, &y));
    cui_input_mouse_move(ui, x, y);
    pump();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    pump();
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    pump();
}

static int open_popups(void) {
    int n = 0;
    for (int i = 0; i < ui->popup_count; i++) if (ui->popups[i].open) n++;
    return n;
}

int main(void) {
    cui_ctx_desc desc;
    memset(&desc, 0, sizeof desc);
    ui = cui_create(&desc);
    assert(ui);

    pump(); pump();
    assert(!dialog_open && open_popups() == 0);

    click("File");                 /* the menu opens */
    assert(open_popups() == 1);

    /* Realistic mouse: hover drifts in, the press and release land one pixel
       apart (a hand always moves a little). */
    {
        float x, y;
        assert(text_center("New...", &x, &y));
        cui_input_mouse_move(ui, x - 3, y);  pump();
        cui_input_mouse_move(ui, x, y - 2);  pump();
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);  pump();
        cui_input_mouse_move(ui, x + 1, y);   /* tiny move during the press */
        pump();
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false); pump();
    }
    assert(dialog_open);
    pump(); pump();
    printf("popups open after realistic click: %d\n", open_popups());
    int realistic = open_popups();

    /* Cancel the dialog, then open the menu and fire the item's shortcut while
       the menu is up: does the menu stay open over the dialog? */
    click("Cancel");
    assert(!dialog_open);
    for (int i = 0; i < 12; i++) pump();  /* let the dialog's exit animation finish */
    click("File");
    assert(open_popups() == 1);
    {
        cui_begin_frame(ui, 1.0f / 60);
        cui_input_key(ui, CUI_KEY_N, true, CUI_MOD_SUPER);
        build_frame();
        cui_end_frame(ui);
        cui_begin_frame(ui, 1.0f / 60);
        cui_input_key(ui, CUI_KEY_N, false, 0);
        build_frame();
        cui_end_frame(ui);
    }
    /* The test app's item sets the flag directly; simulate the shortcut side
       effect to mimic fc_shortcut firing while the menu is open. */
    dialog_open = true;
    for (int i = 0; i < 4; i++) {
        pump();
        printf("frame %llu after dialog_open: popups open=%d\n",
               (unsigned long long)ui->frame, open_popups());
    }
    int shortcut = open_popups();

    cui_destroy(ui);
    bool ok = realistic == 0 && shortcut == 0;
    printf("realistic click closes menu: %s; shortcut path closes menu: %s\n",
           realistic == 0 ? "yes" : "NO", shortcut == 0 ? "yes" : "NO");
    if (!ok) { puts("FAIL: menu popup stayed open over the dialog"); return 1; }
    puts("PASS: menu closes when its item opens a dialog (headless injection)");
    return 0;
}
