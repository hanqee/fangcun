#ifndef FANGCUN_FONT_SUPPORT_H
#define FANGCUN_FONT_SUPPORT_H

#include "cui.h"
#include "single_file.h"

typedef enum { FC_FONT_BUNDLED = 1, FC_FONT_MISSING = 3 } fc_font_source;
/* Uses only the font distributed beside the executable. No system-font fallback. */
fc_font_source fc_font_setup(cui_ctx *ui);

#endif
