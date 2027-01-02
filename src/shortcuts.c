#include "shortcuts.h"

typedef struct { fc_action action; int mods; cui_key key; } binding;
#define P CUI_MOD_PRIMARY
static const binding bindings[] = {
    { FC_ACTION_NEW_C, P, CUI_KEY_N },
    { FC_ACTION_NEW_CPP, P | CUI_MOD_SHIFT, CUI_KEY_N },
    { FC_ACTION_OPEN_FILE, P, CUI_KEY_O },
    { FC_ACTION_OPEN_FOLDER, P | CUI_MOD_SHIFT, CUI_KEY_O },
    { FC_ACTION_SAVE, P, CUI_KEY_S },
    { FC_ACTION_CLOSE_TAB, P, CUI_KEY_W },
    /* F9 compile matches RedPanda C++; F5 stays build-and-run (VSCode family). */
    { FC_ACTION_COMPILE, 0, CUI_KEY_F9 },
    { FC_ACTION_BUILD_RUN, 0, CUI_KEY_F5 },
    { FC_ACTION_TOGGLE_OUTPUT, P, CUI_KEY_J },
    { FC_ACTION_ZOOM_IN, P, CUI_KEY_EQUAL },
    { FC_ACTION_ZOOM_IN, P | CUI_MOD_SHIFT, CUI_KEY_EQUAL },
    { FC_ACTION_ZOOM_OUT, P, CUI_KEY_MINUS },
    { FC_ACTION_ZOOM_RESET, P, CUI_KEY_0 },
    /* Ctrl rather than the platform primary: Cmd+Tab is the system switcher. */
    { FC_ACTION_TAB_NEXT, CUI_MOD_CTRL, CUI_KEY_TAB },
    { FC_ACTION_TAB_PREV, CUI_MOD_CTRL | CUI_MOD_SHIFT, CUI_KEY_TAB },
    /* 0083 S3：翻页组合无系统冲突，跟随平台主修饰键（文案同走 Cmd/Ctrl 分支）。 */
    { FC_ACTION_TAB_NEXT, P, CUI_KEY_PAGE_DOWN },
    { FC_ACTION_TAB_PREV, P, CUI_KEY_PAGE_UP },
    /* 0103 R4：调试键位（无启动快捷键：启动需要先有产物）。 */
    { FC_ACTION_DEBUG_CONTINUE, 0, CUI_KEY_F8 },
    { FC_ACTION_DEBUG_STEP_OVER, 0, CUI_KEY_F10 },
    { FC_ACTION_DEBUG_STEP_INTO, 0, CUI_KEY_F11 },
    { FC_ACTION_DEBUG_STOP, CUI_MOD_SHIFT, CUI_KEY_F5 },
    { FC_ACTION_TERM, CUI_MOD_ALT, CUI_KEY_T }
};
#undef P

static bool shortcut_input(cui_ctx *ui, const cui_input_event *event, void *user) {
    (void)ui;
    fc_shortcut_state *state = user;
    if (!state) return false;
    /* a keyup lost by the window losing focus must not mark the key held forever */
    if (event->kind == CUI_INPUT_FOCUS && !event->focused) {
        for (int k = 0; k < CUI_KEY_COUNT; k++) state->held[k] = false;
        return false;
    }
    if (event->kind != CUI_INPUT_KEY) return false;
    if (event->key == CUI_KEY_NONE) {
        /* macOS swallows the keyup of keys consumed via performKeyEquivalent, so a
         * released combo would stay "held" forever; the synthetic modifier-transition
         * event always gets through and is a safe release signal (real key auto-repeat
         * emits no key=0 event, so it stays blocked). */
        for (int k = 0; k < CUI_KEY_COUNT; k++) state->held[k] = false;
        return false;
    }
    if (event->key <= CUI_KEY_NONE || event->key >= CUI_KEY_COUNT)
        return false;
    cui_key key = event->key;
    bool fresh = event->down && !state->held[key];
    state->held[key] = event->down;
    if (!fresh || state->pending != FC_ACTION_NONE) return false;
    const int relevant = CUI_MOD_SHIFT | CUI_MOD_CTRL | CUI_MOD_ALT | CUI_MOD_SUPER;
    for (unsigned i = 0; i < sizeof bindings / sizeof bindings[0]; i++) {
        const binding *b = &bindings[i];
        if (key == b->key && (event->mods & relevant) == b->mods) {
            state->pending = b->action;
            break;
        }
    }
    return false; /* preserve editor keys and native CUI behavior */
}

void fc_shortcut_attach(cui_ctx *ui, fc_shortcut_state *state) {
    if (ui && state) {
        state->pending = FC_ACTION_NONE;
        for (int k = 0; k < CUI_KEY_COUNT; k++) state->held[k] = false;
        cui_set_input_hook(ui, shortcut_input, state);
    }
}

bool fc_shortcut_key_for(fc_action action, int *mods, cui_key *key) {
    for (unsigned i = 0; i < sizeof bindings / sizeof bindings[0]; i++) {
        if (bindings[i].action == action) {
            if (mods) *mods = bindings[i].mods;
            if (key) *key = bindings[i].key;
            return true;
        }
    }
    return false;
}

fc_action fc_shortcut_poll(fc_shortcut_state *state, bool modal) {
    if (!state) return FC_ACTION_NONE;
    fc_action action = state->pending;
    state->pending = FC_ACTION_NONE;
    return modal ? FC_ACTION_NONE : action;
}
