#ifndef FANGCUN_SHORTCUTS_H
#define FANGCUN_SHORTCUTS_H

#include "cui.h"
#include <stdbool.h>

typedef enum {
    FC_ACTION_NONE = 0,
    FC_ACTION_NEW_C, FC_ACTION_NEW_CPP, FC_ACTION_OPEN_FILE, FC_ACTION_OPEN_FOLDER,
    FC_ACTION_SAVE, FC_ACTION_CLOSE_TAB, FC_ACTION_COMPILE, FC_ACTION_BUILD_RUN,
    FC_ACTION_TOGGLE_OUTPUT,
    FC_ACTION_ZOOM_IN, FC_ACTION_ZOOM_OUT, FC_ACTION_ZOOM_RESET,
    FC_ACTION_TAB_NEXT, FC_ACTION_TAB_PREV
} fc_action;

typedef struct {
    bool held[CUI_KEY_COUNT];
    fc_action pending;
} fc_shortcut_state;
/* Attach to the CUI input stream before frames. The hook observes events but
   leaves editor/system input handling intact. Reattach after window recreation. */
void fc_shortcut_attach(cui_ctx *ui, fc_shortcut_state *state);
/* Call once per frame before building the menu/editor. Modal frames discard
   the pending action; release tracking continues in the input hook. */
fc_action fc_shortcut_poll(fc_shortcut_state *state, bool modal);

#endif
