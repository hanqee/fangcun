#include "workspace_state.h"
#include "path_utils.h"

#include <cJSON.h>

#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#endif

/* 文件层写法与 ui_settings.c 同源：UTF-8 路径转宽字符，原子替换。 */
#ifdef _WIN32
static int ws_wide_path(const char *path, wchar_t *out, int cap) {
    return path && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, cap) > 0;
}
static FILE *ws_open(const char *path, const wchar_t *mode) {
    wchar_t wide[FC_PATH_CAP];
    return ws_wide_path(path, wide, FC_PATH_CAP) ? _wfopen(wide, mode) : NULL;
}
static int ws_rename(const char *temp, const char *path) {
    wchar_t from[FC_PATH_CAP], to[FC_PATH_CAP];
    return ws_wide_path(temp, from, FC_PATH_CAP) && ws_wide_path(path, to, FC_PATH_CAP) &&
        MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
static void ws_remove(const char *path) {
    wchar_t wide[FC_PATH_CAP];
    if (ws_wide_path(path, wide, FC_PATH_CAP)) _wremove(wide);
}
static int ws_mkdir(const char *dir) {
    wchar_t wide[FC_PATH_CAP];
    if (!ws_wide_path(dir, wide, FC_PATH_CAP)) return 0;
    if (_wmkdir(wide) && errno != EEXIST) return 0;
    DWORD attr = GetFileAttributesW(wide);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}
#else
static FILE *ws_open(const char *path, const char *mode) { return fopen(path, mode); }
static int ws_rename(const char *temp, const char *path) { return rename(temp, path) == 0; }
static void ws_remove(const char *path) { remove(path); }
static int ws_mkdir(const char *dir) {
    if (mkdir(dir, 0700) && errno != EEXIST) return 0;
    struct stat st;
    return !stat(dir, &st) && S_ISDIR(st.st_mode);
}
#endif

#ifdef _WIN32
#define WS_READ_MODE L"rb"
#define WS_WRITE_MODE L"wb"
#define WS_APPEND_MODE L"ab"
#else
#define WS_READ_MODE "rb"
#define WS_APPEND_MODE "ab"
#define WS_WRITE_MODE "wb"
#endif

#define WS_RATIO_MIN 0.05f
#define WS_RATIO_MAX 0.95f

static void ws_join(char *out, size_t cap, const char *root, const char *leaf) {
    size_t len = strlen(root);
    char sep[2] = { fc_path_sep(), 0 };
    if (len && (root[len - 1] == '/' || root[len - 1] == '\\')) sep[0] = 0;
    snprintf(out, cap, "%s%s%s", root, sep, leaf);
}

static bool ws_ratio_ok(double v) {
    return isfinite(v) && v >= WS_RATIO_MIN && v <= WS_RATIO_MAX;
}

void fc_ws_default(fc_ws_state *s) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->sidebar_ratio = 0.22f;
    s->bottom_ratio = 0.68f;
    s->agent_ratio = 0.70f;
    s->md_ratio = 0.5f;
    s->active = -1;
}

static char *ws_read_text(const char *path) {
    FILE *f = ws_open(path, WS_READ_MODE);
    if (!f) return NULL;
    enum { WS_FILE_MAX = 262144 };
    char *data = malloc(WS_FILE_MAX + 1);
    if (!data) { fclose(f); return NULL; }
    size_t n = fread(data, 1, WS_FILE_MAX, f);
    int bad = ferror(f) || n >= (size_t)WS_FILE_MAX;
    if (fclose(f)) bad = 1;
    if (bad) { free(data); return NULL; }
    data[n] = 0;
    return data;
}

bool fc_ws_save(const char *root, const fc_ws_state *s) {
    if (!root || !root[0] || !s) return false;
    char dir[FC_PATH_CAP], path[FC_PATH_CAP];
    ws_join(dir, sizeof dir, root, ".fangcun");
    if (!ws_mkdir(dir)) return false;
    ws_join(path, sizeof path, root, ".fangcun/workspace.json");
    if (strlen(path) > FC_PATH_CAP - 6) return false;

    cJSON *json = cJSON_CreateObject();
    if (!json) return false;
    cJSON_AddNumberToObject(json, "version", FC_WS_VERSION);
    cJSON *layout = cJSON_AddObjectToObject(json, "layout");
    cJSON_AddNumberToObject(layout, "sidebar", s->sidebar_ratio);
    cJSON_AddNumberToObject(layout, "bottom", s->bottom_ratio);
    cJSON_AddNumberToObject(layout, "agent", s->agent_ratio);
    cJSON_AddNumberToObject(layout, "md", s->md_ratio);
    cJSON *panels = cJSON_AddObjectToObject(json, "panels");
    cJSON_AddBoolToObject(panels, "bottomVisible", s->bottom_visible);
    cJSON_AddNumberToObject(panels, "bottomTab", s->bottom_tab);
    cJSON_AddBoolToObject(panels, "projectPanel", s->project_panel_visible);
    cJSON_AddBoolToObject(panels, "agentPanel", s->agent_panel_visible);
    cJSON_AddBoolToObject(json, "ignoreAsked", s->ignore_asked);
    cJSON *tabs = cJSON_AddArrayToObject(json, "tabs");
    for (int i = 0; i < s->tab_count && i < FC_WS_TAB_MAX; i++) {
        if (!s->tabs[i].path[0]) continue;
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "path", s->tabs[i].path);
        cJSON_AddBoolToObject(item, "mdPreview", s->tabs[i].md_preview);
        cJSON_AddItemToArray(tabs, item);
    }
    cJSON_AddNumberToObject(json, "active", s->active);
    cJSON *folders = cJSON_AddArrayToObject(json, "folders");
    for (int i = 0; i < s->folder_count && i < FC_WS_FOLDER_MAX; i++) {
        if (!s->folders[i].path[0]) continue;
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "path", s->folders[i].path);
        cJSON_AddBoolToObject(item, "open", s->folders[i].open);
        cJSON_AddItemToArray(folders, item);
    }

    char *text = cJSON_Print(json);
    cJSON_Delete(json);
    if (!text) return false;
    char temp[FC_PATH_CAP];
    snprintf(temp, sizeof temp, "%s.tmp", path);
    FILE *f = ws_open(temp, WS_WRITE_MODE);
    if (!f) { cJSON_free(text); return false; }
    size_t len = strlen(text);
    int ok = fwrite(text, 1, len, f) == len;
    if (fclose(f)) ok = 0;
    cJSON_free(text);
    if (!ok) { ws_remove(temp); return false; }
    if (!ws_rename(temp, path)) { ws_remove(temp); return false; }
    return true;
}

static void ws_load_string(const cJSON *item, char *out, size_t cap) {
    if (cJSON_IsString(item) && item->valuestring &&
        strlen(item->valuestring) < cap) {
        snprintf(out, cap, "%s", item->valuestring);
    }
}

/* 仅接受不含 ".." 段的相对路径；越界返回 false，调用方丢弃该条目。 */
static bool ws_rel_ok(const char *rel) {
    if (!rel || !rel[0]) return false;
    if (rel[0] == '/' || (rel[0] && rel[1] == ':')) return false; /* 存储约定：这里只允许相对 */
    const char *p = rel;
    while (*p) {
        const char *sep = strchr(p, '/');
        if (!sep) sep = p + strlen(p);
        size_t len = (size_t)(sep - p);
        if (len == 2 && p[0] == '.' && p[1] == '.') return false;
        if (!len) return false; /* 空段（// 或开头斜杠） */
        p = *sep ? sep + 1 : sep;
    }
    return true;
}

static void ws_load_tabs(const cJSON *arr, fc_ws_state *out) {
    if (!cJSON_IsArray(arr)) return;
    const cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        if (out->tab_count >= FC_WS_TAB_MAX) break;
        if (!cJSON_IsObject(item)) continue;
        const cJSON *path = cJSON_GetObjectItemCaseSensitive(item, "path");
        char raw[FC_PATH_CAP] = "";
        ws_load_string(path, raw, sizeof raw);
        if (!raw[0]) continue;
        bool absolute = raw[0] == '/' || (raw[0] && raw[1] == ':');
        if (!absolute && !ws_rel_ok(raw)) continue;
        fc_ws_tab *tab = &out->tabs[out->tab_count++];
        snprintf(tab->path, sizeof tab->path, "%s", raw);
        const cJSON *md = cJSON_GetObjectItemCaseSensitive(item, "mdPreview");
        tab->md_preview = cJSON_IsTrue(md);
    }
}

static void ws_load_folders(const cJSON *arr, fc_ws_state *out) {
    if (!cJSON_IsArray(arr)) return;
    const cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        if (out->folder_count >= FC_WS_FOLDER_MAX) break;
        if (!cJSON_IsObject(item)) continue;
        char raw[FC_PATH_CAP] = "";
        ws_load_string(cJSON_GetObjectItemCaseSensitive(item, "path"), raw, sizeof raw);
        if (!ws_rel_ok(raw)) continue;
        fc_ws_folder *folder = &out->folders[out->folder_count++];
        snprintf(folder->path, sizeof folder->path, "%s", raw);
        folder->open = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item, "open"));
    }
}

bool fc_ws_load(const char *root, fc_ws_state *out) {
    if (!root || !root[0] || !out) return false;
    fc_ws_default(out);
    char path[FC_PATH_CAP];
    ws_join(path, sizeof path, root, ".fangcun/workspace.json");
    char *data = ws_read_text(path);
    if (!data) return false;
    cJSON *json = cJSON_Parse(data);
    free(data);
    if (!json) return false;

    bool ok = false;
    cJSON *layout = cJSON_GetObjectItemCaseSensitive(json, "layout");
    if (cJSON_IsObject(layout)) {
        static const char *keys[4] = { "sidebar", "bottom", "agent", "md" };
        float *targets[4] = { &out->sidebar_ratio, &out->bottom_ratio,
                              &out->agent_ratio, &out->md_ratio };
        for (int i = 0; i < 4; i++) {
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(layout, keys[i]);
            if (cJSON_IsNumber(v) && ws_ratio_ok(v->valuedouble))
                *targets[i] = (float)v->valuedouble;
        }
        ok = true;
    }
    /* 仅 tabs 的骨架文件也算读到了项目状态。 */
    if (cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(json, "tabs"))) ok = true;
    cJSON *panels = cJSON_GetObjectItemCaseSensitive(json, "panels");
    if (cJSON_IsObject(panels)) {
        out->bottom_visible =
            cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(panels, "bottomVisible"));
        const cJSON *tab = cJSON_GetObjectItemCaseSensitive(panels, "bottomTab");
        if (cJSON_IsNumber(tab) && tab->valueint >= 0 && tab->valueint <= 2)
            out->bottom_tab = tab->valueint;
        out->project_panel_visible =
            cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(panels, "projectPanel"));
        out->agent_panel_visible =
            cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(panels, "agentPanel"));
    }
    out->ignore_asked =
        cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "ignoreAsked"));
    ws_load_tabs(cJSON_GetObjectItemCaseSensitive(json, "tabs"), out);
    ws_load_folders(cJSON_GetObjectItemCaseSensitive(json, "folders"), out);
    const cJSON *active = cJSON_GetObjectItemCaseSensitive(json, "active");
    if (cJSON_IsNumber(active) && active->valueint >= 0 &&
        active->valueint < out->tab_count)
        out->active = active->valueint;
    else
        out->active = out->tab_count ? out->tab_count - 1 : -1;
    if (!out->tab_count) out->active = -1;
    cJSON_Delete(json);
    return ok;
}

void fc_ws_rel(const char *root, const char *path, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!path || !path[0]) return;
    if (root && root[0]) {
        size_t rl = strlen(root);
        if (!strncmp(path, root, rl)) {
            char sep = path[rl];
            if (sep == '/' || sep == '\\') {
                const char *rel = path + rl + 1;
                if (*rel && strlen(rel) < cap) {
                    size_t i = 0;
                    for (; rel[i] && i + 1 < cap; i++)
                        out[i] = rel[i] == '\\' ? '/' : rel[i];
                    out[i] = 0;
                    return;
                }
            }
        }
    }
    if (strlen(path) < cap) snprintf(out, cap, "%s", path);
}

bool fc_ws_abs(const char *root, const char *path, char *out, size_t cap) {
    if (!path || !path[0] || !out || !cap) return false;
    bool absolute = path[0] == '/' || (path[0] && path[1] == ':');
    if (absolute) {
        if (strlen(path) >= cap) return false;
        snprintf(out, cap, "%s", path);
        return true;
    }
    if (!root || !root[0] || !ws_rel_ok(path)) return false;
    char joined[FC_PATH_CAP];
    ws_join(joined, sizeof joined, root, path);
    if (strlen(joined) >= cap) return false;
    snprintf(out, cap, "%s", joined);
    return true;
}

bool fc_ws_update_gitignore(const char *root) {
    if (!root || !root[0]) return false;
    char path[FC_PATH_CAP];
    ws_join(path, sizeof path, root, ".gitignore");
    /* 已有等价规则就不重复追加。 */
    char *data = ws_read_text(path);
    if (data) {
        bool found = false;
        char *line = data;
        while (line && *line) {
            char *nl = strchr(line, '\n');
            if (nl) *nl = 0;
            size_t len = strlen(line);
            while (len && (line[len - 1] == '\r' || line[len - 1] == ' ')) line[--len] = 0;
            const char *t = line;
            while (*t == ' ') t++;
            if (!strcmp(t, ".fangcun") || !strcmp(t, ".fangcun/")) found = true;
            line = nl ? nl + 1 : NULL;
        }
        free(data);
        if (found) return true;
    }
    FILE *f = ws_open(path, WS_APPEND_MODE);
    if (!f) return false;
    /* 原文件不以换行结束时先补一个，避免规则粘连。 */
    long size = ftell(f);
    if (size > 0) {
        if (fseek(f, -1, SEEK_END) == 0) {
            int last = fgetc(f);
            if (last != '\n' && last != '\r') fputs("\n", f);
        }
        fseek(f, 0, SEEK_END);
    }
    int ok = fputs("# 方寸C 工作区状态（本机布局与打开记录）\n.fangcun/\n", f) >= 0;
    if (fclose(f)) ok = 0;
    return ok != 0;
}
