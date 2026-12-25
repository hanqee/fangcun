/* 简体中文基准表。文案与键清单同源：字面量全部来自 i18n_keys.inl，
   改中文只改清单，这里不需要动。 */
#include "i18n.h"

const char *const fc_i18n_zh[UI_TEXT_COUNT] = {
#define X(id, zh_text) [id] = zh_text,
#include "i18n_keys.inl"
#undef X
};
