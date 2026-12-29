#include "../src/shortcuts.h"
#include <assert.h>
#include <stdio.h>

typedef struct { cui_key key; int mods; fc_action action; } case_item;

static fc_action press(cui_ctx *ui, fc_shortcut_state *state, cui_key key, int mods, bool modal) {
    cui_begin_frame(ui, 1.0f / 60.0f);
    cui_input_key(ui, key, true, mods);
    fc_action action = fc_shortcut_poll(state, modal);
    cui_end_frame(ui);
    return action;
}
static void release(cui_ctx *ui, fc_shortcut_state *state, cui_key key, int mods) {
    cui_begin_frame(ui, 1.0f / 60.0f);
    cui_input_key(ui, key, false, mods);
    assert(fc_shortcut_poll(state, false) == FC_ACTION_NONE);
    cui_end_frame(ui);
}

int main(void) {
    cui_ctx *ui = cui_create(NULL);
    assert(ui);
    cui_set_viewport(ui, 800, 600, 1);
    fc_shortcut_state state = {0};
    fc_shortcut_attach(ui, &state);
    const case_item cases[] = {
        { CUI_KEY_N, CUI_MOD_PRIMARY, FC_ACTION_NEW_C },
        { CUI_KEY_N, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, FC_ACTION_NEW_CPP },
        { CUI_KEY_O, CUI_MOD_PRIMARY, FC_ACTION_OPEN_FILE },
        { CUI_KEY_O, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, FC_ACTION_OPEN_FOLDER },
        { CUI_KEY_S, CUI_MOD_PRIMARY, FC_ACTION_SAVE },
        { CUI_KEY_W, CUI_MOD_PRIMARY, FC_ACTION_CLOSE_TAB },
        { CUI_KEY_F9, 0, FC_ACTION_COMPILE },
        { CUI_KEY_F5, 0, FC_ACTION_BUILD_RUN },
        { CUI_KEY_J, CUI_MOD_PRIMARY, FC_ACTION_TOGGLE_OUTPUT },
        { CUI_KEY_EQUAL, CUI_MOD_PRIMARY, FC_ACTION_ZOOM_IN },
        { CUI_KEY_EQUAL, CUI_MOD_PRIMARY | CUI_MOD_SHIFT, FC_ACTION_ZOOM_IN },
        { CUI_KEY_MINUS, CUI_MOD_PRIMARY, FC_ACTION_ZOOM_OUT },
        { CUI_KEY_0, CUI_MOD_PRIMARY, FC_ACTION_ZOOM_RESET },
        { CUI_KEY_TAB, CUI_MOD_CTRL, FC_ACTION_TAB_NEXT },
        { CUI_KEY_TAB, CUI_MOD_CTRL | CUI_MOD_SHIFT, FC_ACTION_TAB_PREV },
        /* 0083 S3：翻页组合跟随平台主修饰键 */
        { CUI_KEY_PAGE_DOWN, CUI_MOD_PRIMARY, FC_ACTION_TAB_NEXT },
        { CUI_KEY_PAGE_UP, CUI_MOD_PRIMARY, FC_ACTION_TAB_PREV }
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        assert(press(ui, &state, cases[i].key, cases[i].mods, false) == cases[i].action);
        assert(press(ui, &state, cases[i].key, cases[i].mods, false) == FC_ACTION_NONE);
        release(ui, &state, cases[i].key, 0);
    }
    assert(press(ui, &state, CUI_KEY_N, 0, false) == FC_ACTION_NONE);
    release(ui, &state, CUI_KEY_N, 0);
    assert(press(ui, &state, CUI_KEY_F, CUI_MOD_PRIMARY, false) == FC_ACTION_NONE);
    release(ui, &state, CUI_KEY_F, 0);
    assert(press(ui, &state, CUI_KEY_N, CUI_MOD_PRIMARY, true) == FC_ACTION_NONE);
    release(ui, &state, CUI_KEY_N, 0);
    assert(press(ui, &state, CUI_KEY_N, CUI_MOD_PRIMARY, false) == FC_ACTION_NEW_C);
    release(ui, &state, CUI_KEY_N, 0);
    /* A keyup lost by the window losing focus must not block the key. */
    assert(press(ui, &state, CUI_KEY_N, CUI_MOD_PRIMARY, false) == FC_ACTION_NEW_C);
    cui_input_focus(ui, false);
    assert(press(ui, &state, CUI_KEY_N, CUI_MOD_PRIMARY, false) == FC_ACTION_NEW_C);
    release(ui, &state, CUI_KEY_N, 0);
    /* macOS can swallow the keyup of an equivalent-consumed key; the synthetic
     * modifier-transition event must release it. */
    assert(press(ui, &state, CUI_KEY_S, CUI_MOD_PRIMARY, false) == FC_ACTION_SAVE);
    cui_begin_frame(ui, 1.0f / 60.0f);
    cui_input_key(ui, CUI_KEY_NONE, false, CUI_MOD_SUPER);
    cui_end_frame(ui);
    assert(press(ui, &state, CUI_KEY_S, CUI_MOD_PRIMARY, false) == FC_ACTION_SAVE);
    release(ui, &state, CUI_KEY_S, 0);
    /* Holding a key still blocks auto-repeat when no modifier event intervenes. */
    assert(press(ui, &state, CUI_KEY_J, CUI_MOD_PRIMARY, false) == FC_ACTION_TOGGLE_OUTPUT);
    assert(press(ui, &state, CUI_KEY_J, CUI_MOD_PRIMARY, false) == FC_ACTION_NONE);
    release(ui, &state, CUI_KEY_J, 0);
    /* Chord held steady, key tapped again next frame: the macOS layer synthesizes
     * the release AppKit swallowed, so the second tap is fresh. */
    cui_begin_frame(ui, 1.0f / 60.0f);
    cui_input_key(ui, CUI_KEY_EQUAL, true, CUI_MOD_PRIMARY);
    assert(fc_shortcut_poll(&state, false) == FC_ACTION_ZOOM_IN);
    cui_end_frame(ui);
    cui_begin_frame(ui, 1.0f / 60.0f);
    cui_input_key(ui, CUI_KEY_EQUAL, false, CUI_MOD_PRIMARY);
    cui_input_key(ui, CUI_KEY_EQUAL, true, CUI_MOD_PRIMARY);
    assert(fc_shortcut_poll(&state, false) == FC_ACTION_ZOOM_IN);
    cui_end_frame(ui);
    /* A complete press/release before the next frame must not be lost. */
    cui_begin_frame(ui, 1.0f / 60.0f);
    cui_input_key(ui, CUI_KEY_S, true, CUI_MOD_PRIMARY);
    cui_input_key(ui, CUI_KEY_S, false, 0);
    assert(fc_shortcut_poll(&state, false) == FC_ACTION_SAVE);
    cui_end_frame(ui);
    cui_destroy(ui);
    puts("PASS: shortcut map, quick taps, repeats, modal guard, editor-reserved and release/repress");
    return 0;
}
