#ifndef FANGCUN_FONT_SUPPORT_H
#define FANGCUN_FONT_SUPPORT_H

#include "cui.h"
#include "single_file.h"

typedef enum { FC_FONT_BUNDLED = 1, FC_FONT_MISSING = 3 } fc_font_source;
/* Uses only the font distributed beside the executable. No system-font fallback. */
fc_font_source fc_font_setup(cui_ctx *ui);

/* Monospaced families installed on this machine, for the editor font setting.
   Copies up to `cap` entries and returns the count written. */
typedef struct { char name[64]; char path[FC_PATH_CAP]; } fc_mono_font;
int fc_mono_fonts(fc_mono_font *out, int cap);

/* Points the editor's CUI_FONT_MONO at `family` ("" keeps the bundled Sarasa)
   and registers Sarasa as the glyph fallback for CJK. Returns 1 when the
   family was applied, 0 when it was unknown or failed to load. */
int fc_editor_font_apply(cui_ctx *ui, const char *family);

#endif
