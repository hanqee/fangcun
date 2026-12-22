#include "font_support.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <limits.h>
#include <mach-o/dyld.h>
#endif

#define SARASA_NAME "SarasaFixedSC-Regular.ttf"
static cui_font sarasa_font = -1;   /* set by fc_font_setup; CJK fallback for MONO */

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
    sarasa_font = font;
    /* CUI's code editor uses MONO. Setting all four text roles also covers
       menu labels, toolbars and text fields without replacing icon glyphs. */
    cui_font_set_role(ui, CUI_FONT_BODY, font);
    cui_font_set_role(ui, CUI_FONT_MEDIUM, font);
    cui_font_set_role(ui, CUI_FONT_DISPLAY, font);
    cui_font_set_role(ui, CUI_FONT_MONO, font);
    return FC_FONT_BUNDLED;
}

/* Curated monospaced families worth offering for code: present by file name in
   the system font directory. CUI loads .ttc collections as their first face. */
static const struct { const char *name, *win, *mac; } mono_table[] = {
#ifdef _WIN32
    { "Sarasa Fixed SC", NULL, NULL },   /* filled from the executable dir below */
    { "Consolas", "consola.ttf", NULL },
    { "Cascadia Mono", "CascadiaMono.ttf", NULL },
    { "Courier New", "cour.ttf", NULL },
#else
    { "Sarasa Fixed SC", NULL, NULL },
    { "Menlo", NULL, "/System/Library/Fonts/Menlo.ttc" },
    { "Monaco", NULL, "/System/Library/Fonts/Monaco.ttf" },
    { "Courier New", NULL, "/System/Library/Fonts/Supplemental/Courier New.ttf" },
#endif
};

static int font_file_exists(const char *path) {
    struct stat st;
    return path && stat(path, &st) == 0 && st.st_size > 12;
}

int fc_mono_fonts(fc_mono_font *out, int cap) {
    if (!out || cap <= 0) return 0;
    char winroot[FC_PATH_CAP] = "";
    char sarasa[FC_PATH_CAP] = "";
#ifdef _WIN32
    const char *w = getenv("WINDIR");
    snprintf(winroot, sizeof winroot, "%s\\Fonts\\", w && *w ? w : "C:\\Windows");
#endif
    if (executable_dir(sarasa, sizeof sarasa)) {
        size_t n = strlen(sarasa);
        if (n + strlen("/assets/fonts/" SARASA_NAME) < sizeof sarasa) {
            memcpy(sarasa + n, "assets/fonts/" SARASA_NAME, strlen("assets/fonts/" SARASA_NAME) + 1);
#ifdef _WIN32
            for (char *q = sarasa; *q; q++) if (*q == '/') *q = '\\';
#endif
        } else sarasa[0] = 0;
    }
    int wrote = 0;
    for (size_t i = 0; i < sizeof mono_table / sizeof mono_table[0] && wrote < cap; i++) {
        char path[FC_PATH_CAP] = "";
        if (i == 0) {
            snprintf(path, sizeof path, "%s", sarasa);
        } else {
#ifdef _WIN32
            if (mono_table[i].win) snprintf(path, sizeof path, "%s%s", winroot, mono_table[i].win);
#else
            if (mono_table[i].mac) snprintf(path, sizeof path, "%s", mono_table[i].mac);
#endif
        }
        if (!font_file_exists(path)) continue;
        snprintf(out[wrote].name, sizeof out[wrote].name, "%s", mono_table[i].name);
        snprintf(out[wrote].path, sizeof out[wrote].path, "%s", path);
        wrote++;
    }
    return wrote;
}

int fc_editor_font_apply(cui_ctx *ui, const char *family) {
    if (!family || !*family) {   /* bundled Sarasa already plays MONO */
        if (sarasa_font >= 0) cui_font_set_role(ui, CUI_FONT_MONO, sarasa_font);
        return 0;
    }
    fc_mono_font fonts[8];
    int n = fc_mono_fonts(fonts, 8);
    for (int i = 0; i < n; i++) {
        if (strcmp(fonts[i].name, family)) continue;
        cui_font font = load_font(ui, fonts[i].path);
        if (font < 0) return 0;
        if (sarasa_font >= 0 && font != sarasa_font)
            cui_font_add_fallback(ui, font, sarasa_font);
        cui_font_set_role(ui, CUI_FONT_MONO, font);
        return 1;
    }
    return 0;
}
