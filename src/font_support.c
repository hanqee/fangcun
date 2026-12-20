#include "font_support.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <limits.h>
#include <mach-o/dyld.h>
#endif

#define SARASA_NAME "SarasaFixedSC-Regular.ttf"

static int executable_dir(char *out, size_t cap) {
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    DWORD n = GetModuleFileNameW(NULL, wide, FC_PATH_CAP);
    if (!n || n >= FC_PATH_CAP) return 0;
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)cap, NULL, NULL);
    if (!size) return 0;
#else
    char path[FC_PATH_CAP];
    uint32_t n = sizeof path;
    if (_NSGetExecutablePath(path, &n) || strlen(path) >= cap) return 0;
    memcpy(out, path, strlen(path) + 1);
#endif
    char *slash = strrchr(out, '/'), *back = strrchr(out, '\\');
    if (back && (!slash || back > slash)) slash = back;
    if (!slash) return 0;
    slash[1] = 0;
    return 1;
}

/* CUI's file loader uses fopen; on Windows use a wide OS path to read UTF-8
   executable directories (including user names with Han characters). */
static cui_font load_font(cui_ctx *ui, const char *path) {
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, FC_PATH_CAP)) return -1;
    FILE *f = _wfopen(wide, L"rb");
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return -1; }
    long n = ftell(f);
    if (n < 12 || fseek(f, 0, SEEK_SET)) { fclose(f); return -1; }
    unsigned char *data = malloc((size_t)n);
    if (!data) { fclose(f); return -1; }
    int good = fread(data, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    cui_font font = good ? cui_font_load_memory(ui, data, (size_t)n, true) : -1;
    free(data);
    return font;
#else
    return cui_font_load_file(ui, path);
#endif
}

static cui_font load_relative(cui_ctx *ui, const char *dir, const char *relative) {
    char path[FC_PATH_CAP];
    int n = snprintf(path, sizeof path, "%s%s", dir, relative);
    return n > 0 && n < (int)sizeof path ? load_font(ui, path) : -1;
}

fc_font_source fc_font_setup(cui_ctx *ui) {
    char dir[FC_PATH_CAP];
    cui_font font = -1;
    if (executable_dir(dir, sizeof dir))
        font = load_relative(ui, dir, "assets/fonts/" SARASA_NAME);
    if (font < 0) return FC_FONT_MISSING;
    /* CUI's code editor uses MONO. Setting all four text roles also covers
       menu labels, toolbars and text fields without replacing icon glyphs. */
    cui_font_set_role(ui, CUI_FONT_BODY, font);
    cui_font_set_role(ui, CUI_FONT_MEDIUM, font);
    cui_font_set_role(ui, CUI_FONT_DISPLAY, font);
    cui_font_set_role(ui, CUI_FONT_MONO, font);
    return FC_FONT_BUNDLED;
}
