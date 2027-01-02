#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "ui_settings.h"
#include "toolchain.h"
#include "log.h"
#include "path_utils.h"
#include "cJSON.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#else
#include <direct.h>
#include <windows.h>
#include <wincrypt.h>
#include <wchar.h>
#endif

ui_settings ui_default_settings(void) {
    ui_settings s;
    memset(&s, 0, sizeof s);
    s.theme = UI_THEME_SYSTEM;
    s.open_last_project = 1;
    s.show_line_numbers = 1;
    s.font_size = 13;
    s.tab_size = 4;
    s.soft_wrap = 1;
    s.auto_close_brackets = 1;
    s.default_model = -1;
    s.log_level = 2; /* FC_LOG_INFO */
    s.radius_control = 10;
    s.radius_panel = 14;
    s.radius_surface = 18;
    s.panel_gap = 6;
    return s;
}

#ifdef _WIN32
static int wide_path(const char *path, wchar_t *out, int cap) {
    return path && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, cap) > 0;
}
static FILE *open_settings_file(const char *path, const wchar_t *mode) {
    wchar_t wide[FC_PATH_CAP];
    return wide_path(path, wide, FC_PATH_CAP) ? _wfopen(wide, mode) : NULL;
}
static int rename_settings_file(const char *temp, const char *path) {
    wchar_t from[FC_PATH_CAP], to[FC_PATH_CAP];
    return wide_path(temp, from, FC_PATH_CAP) && wide_path(path, to, FC_PATH_CAP) &&
        MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
static void remove_settings_file(const char *path) {
    wchar_t wide[FC_PATH_CAP];
    if (wide_path(path, wide, FC_PATH_CAP)) _wremove(wide);
}
#else
static FILE *open_settings_file(const char *path, const char *mode) { return fopen(path, mode); }
static int rename_settings_file(const char *temp, const char *path) { return rename(temp, path) == 0; }
static void remove_settings_file(const char *path) { remove(path); }
#endif

#ifdef _WIN32
#define UI_READ_MODE L"rb"
#define UI_WRITE_MODE L"wb"
#else
#define UI_READ_MODE "rb"
#define UI_WRITE_MODE "wb"
#endif

/* Line-based cursor for the v3 file format; strips a trailing CR. */
static char *next_line(char **cursor) {
    char *start = *cursor;
    if (!start || !*start) return NULL;
    char *nl = strchr(start, '\n');
    if (nl) { *nl = 0; *cursor = nl + 1; }
    else *cursor = start + strlen(start);
    size_t len = strlen(start);
    if (len && start[len - 1] == '\r') start[len - 1] = 0;
    return start;
}

/* JSON enum catalogs; index order matches the enums in ui_settings.h. */
static const char *const ui_lang_names[2] = { "zh-CN", "en" };
static const char *const ui_theme_names[3] = { "system", "light", "dark" };
static const char *const ui_provider_names[3] = { "anthropic", "openai", "custom" };
static const char *const ui_encoding_names[2] = { "utf8", "gbk" };
static const char *const ui_eol_names[2] = { "lf", "crlf" };
static const char *const ui_log_level_names[4] = { "error", "warn", "info", "debug" };

/* Whole-file read into a malloc'd NUL-terminated buffer; NULL on missing,
   I/O error or oversize. The caller frees. */
static char *read_settings_text(const char *path) {
    FILE *f = open_settings_file(path, UI_READ_MODE);
    if (!f) return NULL;
    enum { UI_FILE_MAX = 262144 };
    char *data = malloc(UI_FILE_MAX + 1);
    if (!data) { fclose(f); return NULL; }
    size_t n = fread(data, 1, UI_FILE_MAX, f);
    int bad = ferror(f) || n >= (size_t)UI_FILE_MAX;
    if (fclose(f)) bad = 1;
    if (bad) { free(data); return NULL; }
    data[n] = 0;
    return data;
}

/* Legacy line format, headers v2..v12. Kept for one-time migration. */
static int ui_load_txt_text(char *data, ui_settings *out) {
    /* v4: values..generator. v5: + toolchain dirs. v6: + git line and dirs.
       v7: + trailing recent-folder lines. v8: + editor behavior line.
       v9: + font family line. v10: + four Agent configuration lines.
       v11: + Agent context window line. v12: Agent lines become a model list
       ("count default" line plus six lines per model); v10/v11 upgrade by
       migrating the single Agent config into one model entry. */
    char *cursor = data;
    char *header = next_line(&cursor);
    int ver = 0;
    if (header && !strcmp(header, "fangcun-ui-v4")) ver = 4;
    else if (header && !strcmp(header, "fangcun-ui-v5")) ver = 5;
    else if (header && (!strcmp(header, "fangcun-ui-v6") || !strcmp(header, "fangcun-ui-v7")))
        ver = 6;
    else if (header && !strcmp(header, "fangcun-ui-v8")) ver = 7;
    else if (header && !strcmp(header, "fangcun-ui-v9")) ver = 8;
    else if (header && !strcmp(header, "fangcun-ui-v10")) ver = 9;
    else if (header && !strcmp(header, "fangcun-ui-v11")) ver = 10;
    else if (header && !strcmp(header, "fangcun-ui-v12")) ver = 11;
    if (ver) {
        char *values = next_line(&cursor);
        char *cc = next_line(&cursor);
        char *cxx = next_line(&cursor);
        char *cmake = next_line(&cursor);
        char *git = "";
        if (ver >= 6) {
            git = next_line(&cursor);
            if (!git) return 0;
        }
        char *generator = next_line(&cursor);
        if (!values || !cc || !cxx || !cmake || !generator) return 0;
        int language, theme, zoom;
        if (sscanf(values, "%d %d %d", &language, &theme, &zoom) != 3 ||
            (language != UI_ZH_CN && language != UI_EN) ||
            (theme < UI_THEME_SYSTEM || theme > UI_THEME_DARK) ||
            zoom < -3 || zoom > 11) return 0;
        if (strlen(cc) >= FC_PATH_CAP || strlen(cxx) >= FC_PATH_CAP ||
            strlen(cmake) >= FC_PATH_CAP || strlen(git) >= FC_PATH_CAP ||
            strlen(generator) >= UI_GENERATOR_MAX) return 0;
        snprintf(out->lang_code, sizeof out->lang_code, "%s", ui_lang_names[language]);
        out->theme = (ui_theme)theme;
        out->text_zoom = zoom;
        snprintf(out->cc_path, sizeof out->cc_path, "%s", cc);
        snprintf(out->cxx_path, sizeof out->cxx_path, "%s", cxx);
        snprintf(out->cmake_path, sizeof out->cmake_path, "%s", cmake);
        snprintf(out->git_path, sizeof out->git_path, "%s", git);
        snprintf(out->generator, sizeof out->generator, "%s", generator);
        if (ver >= 7) {
            char *editor = next_line(&cursor);
            int open_last, enc, eol, linen, fsize = 13, tabw = 4, utab = 0, wrap = 1, autoc = 1;
            if (!editor) return 0;
            int got = sscanf(editor, "%d %d %d %d %d %d %d %d %d", &open_last, &enc, &eol, &linen,
                             &fsize, &tabw, &utab, &wrap, &autoc);
            if (got < 4 || got == 5 || got == 6 || got == 7 || got == 8 ||
                open_last < 0 || open_last > 1 || enc < 0 || enc > 1 ||
                eol < 0 || eol > 1 || linen < 0 || linen > 1) return 0;
            if (got == 9 && (fsize < 6 || fsize > 72 || tabw < 1 || tabw > 16 ||
                utab < 0 || utab > 1 || wrap < 0 || wrap > 1 || autoc < 0 || autoc > 1)) return 0;
            out->open_last_project = open_last;
            out->default_encoding = enc;
            out->default_eol = eol;
            out->show_line_numbers = linen;
            if (got == 9) {
                out->font_size = fsize;
                out->tab_size = tabw;
                out->use_tabs = utab;
                out->soft_wrap = wrap;
                out->auto_close_brackets = autoc;
            }
            if (ver >= 8) {
                char *family = next_line(&cursor);
                if (!family || strlen(family) >= sizeof out->font_family) return 0;
                snprintf(out->font_family, sizeof out->font_family, "%s", family);
            }
            if (ver == 9 || ver == 10) {
                /* v10/v11 single-Agent config: migrate into one model entry. */
                char *provider_line = next_line(&cursor);
                char *base = next_line(&cursor);
                char *key = next_line(&cursor);
                char *model = next_line(&cursor);
                int cw = 0;
                if (!provider_line || !base || !key || !model) return 0;
                int provider;
                if (sscanf(provider_line, "%d", &provider) != 1 ||
                    provider < FC_AGENT_NONE || provider > FC_AGENT_CUSTOM) return 0;
                if (strlen(base) >= sizeof out->models[0].base_url ||
                    strlen(key) >= sizeof out->models[0].api_key ||
                    strlen(model) >= sizeof out->models[0].model) return 0;
                if (ver >= 10) {
                    char *ctx = next_line(&cursor);
                    if (!ctx || sscanf(ctx, "%d", &cw) != 1 ||
                        cw < 0 || cw > 100000000) return 0;
                }
                if (provider != FC_AGENT_NONE) {
                    fc_model *m = &out->models[0];
                    memset(m, 0, sizeof *m);
                    snprintf(m->name, sizeof m->name, "%s", model[0] ? model : "Agent");
                    m->provider = (fc_agent_provider)provider;
                    snprintf(m->base_url, sizeof m->base_url, "%s", base);
                    snprintf(m->api_key, sizeof m->api_key, "%s", key);
                    snprintf(m->model, sizeof m->model, "%s", model);
                    m->context_window = cw;
                    out->model_count = 1;
                    out->default_model = 0;
                }
            } else if (ver >= 11) {
                /* v12: "count default" line, then six lines per model. */
                char *counts = next_line(&cursor);
                int count = 0, def = -1;
                if (!counts || sscanf(counts, "%d %d", &count, &def) != 2 ||
                    count < 0 || count > FC_MODEL_MAX ||
                    (count == 0 && def != -1) ||
                    (count > 0 && (def < 0 || def >= count))) return 0;
                for (int i = 0; i < count; i++) {
                    char *name = next_line(&cursor);
                    char *pl = next_line(&cursor);
                    char *base = next_line(&cursor);
                    char *key = next_line(&cursor);
                    char *model = next_line(&cursor);
                    char *ctxl = next_line(&cursor);
                    int provider = 0, cw = 0;
                    if (!name || !pl || !base || !key || !model || !ctxl ||
                        sscanf(pl, "%d", &provider) != 1 ||
                        sscanf(ctxl, "%d", &cw) != 1 ||
                        provider < FC_AGENT_ANTHROPIC || provider > FC_AGENT_CUSTOM ||
                        cw < 0 || cw > 100000000 ||
                        strlen(name) >= sizeof out->models[0].name ||
                        strlen(base) >= sizeof out->models[0].base_url ||
                        strlen(key) >= sizeof out->models[0].api_key ||
                        strlen(model) >= sizeof out->models[0].model) return 0;
                    fc_model *m = &out->models[i];
                    memset(m, 0, sizeof *m);
                    snprintf(m->name, sizeof m->name, "%s", name);
                    m->provider = (fc_agent_provider)provider;
                    snprintf(m->base_url, sizeof m->base_url, "%s", base);
                    snprintf(m->api_key, sizeof m->api_key, "%s", key);
                    snprintf(m->model, sizeof m->model, "%s", model);
                    m->context_window = cw;
                }
                out->model_count = count;
                out->default_model = count ? def : -1;
            }
        }
        if (ver >= 5) {
            for (int i = 0; i < FC_TOOLCHAIN_DIRS_MAX; i++) {
                char *folder = next_line(&cursor);
                if (!folder) break;
                if (strlen(folder) >= FC_PATH_CAP) return 0;
                snprintf(out->toolchain_dirs[i], sizeof out->toolchain_dirs[i], "%s", folder);
            }
        }
        /* Trailing recent-folder lines (v7); older files simply have none. */
        for (int i = 0; i < FC_RECENT_MAX; i++) {
            char *folder = next_line(&cursor);
            if (!folder || !*folder) break;
            if (strlen(folder) >= FC_PATH_CAP) return 0;
            snprintf(out->recent_folders[i], sizeof out->recent_folders[i], "%s", folder);
            out->recent_count = i + 1;
        }
        return 1;
    }

    /* v3 (no zoom field) upgrades with the default 0. */
    if (header && !strcmp(header, "fangcun-ui-v3")) {
        char *values = next_line(&cursor);
        char *cc = next_line(&cursor);
        char *cxx = next_line(&cursor);
        char *cmake = next_line(&cursor);
        char *generator = next_line(&cursor);
        if (!values || !cc || !cxx || !cmake || !generator) return 0;
        int language, theme;
        if (sscanf(values, "%d %d", &language, &theme) != 2 ||
            (language != UI_ZH_CN && language != UI_EN) ||
            (theme < UI_THEME_SYSTEM || theme > UI_THEME_DARK)) return 0;
        if (strlen(cc) >= FC_PATH_CAP || strlen(cxx) >= FC_PATH_CAP ||
            strlen(cmake) >= FC_PATH_CAP || strlen(generator) >= UI_GENERATOR_MAX) return 0;
        snprintf(out->lang_code, sizeof out->lang_code, "%s", ui_lang_names[language]);
        out->theme = (ui_theme)theme;
        snprintf(out->cc_path, sizeof out->cc_path, "%s", cc);
        snprintf(out->cxx_path, sizeof out->cxx_path, "%s", cxx);
        snprintf(out->cmake_path, sizeof out->cmake_path, "%s", cmake);
        snprintf(out->generator, sizeof out->generator, "%s", generator);
        return 1;
    }

    /* v2 (single line, no cmake/generator) upgrades with empty new fields. */
    int language, theme, used = 0;
    char cc[FC_PATH_CAP], cxx[FC_PATH_CAP];
    cc[0] = cxx[0] = 0;
    if (sscanf(data, "fangcun-ui-v2 %d %d %4095s %4095s%n", &language, &theme, cc, cxx, &used) != 4 ||
        !used || data[used] ||
        (language != UI_ZH_CN && language != UI_EN) ||
        (theme < UI_THEME_SYSTEM || theme > UI_THEME_DARK)) return 0;
    snprintf(out->lang_code, sizeof out->lang_code, "%s", ui_lang_names[language]);
    out->theme = (ui_theme)theme;
    snprintf(out->cc_path, sizeof out->cc_path, "%s", cc);
    snprintf(out->cxx_path, sizeof out->cxx_path, "%s", cxx);
    return 1;
}

/* Field readers: absent keys keep the default already in *out; a present key
   must match the expected type and range or the whole file is rejected. */
static int json_string(const cJSON *obj, const char *key, char *out, size_t cap) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it) return 1;
    if (!cJSON_IsString(it) || strlen(it->valuestring) >= cap) return 0;
    memcpy(out, it->valuestring, strlen(it->valuestring) + 1);
    return 1;
}

static int json_int(const cJSON *obj, const char *key, int lo, int hi,
                    int *out_val, int *found) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    *found = it != NULL;
    if (!it) return 1;
    if (!cJSON_IsNumber(it)) return 0;
    double d = it->valuedouble;
    if (d != (double)(int)d || d < lo || d > hi) return 0;
    *out_val = (int)d;
    return 1;
}

static int json_bool(const cJSON *obj, const char *key, int *out_val) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it) return 1;
    if (!cJSON_IsBool(it)) return 0;
    *out_val = cJSON_IsTrue(it) ? 1 : 0;
    return 1;
}

static int json_enum(const cJSON *obj, const char *key, const char *const *names,
                     int count, int *out_val) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!it) return 1;
    if (!cJSON_IsString(it)) return 0;
    for (int i = 0; i < count; i++)
        if (!strcmp(it->valuestring, names[i])) { *out_val = i; return 1; }
    return 0;
}

/* Array of strings into a fixed 2-D char buffer; empty entries rejected. */
static int json_string_array(const cJSON *arr, char (*out)[FC_PATH_CAP],
                             int max, int *count, int reject_empty) {
    if (!cJSON_IsArray(arr)) return 0;
    if (cJSON_GetArraySize(arr) > max) return 0;
    int n = 0;
    cJSON *it = NULL;
    cJSON_ArrayForEach(it, arr) {
        if (!cJSON_IsString(it) || strlen(it->valuestring) >= FC_PATH_CAP) return 0;
        if (reject_empty && !it->valuestring[0]) return 0;
        snprintf(out[n], FC_PATH_CAP, "%s", it->valuestring);
        n++;
    }
    *count = n;
    return 1;
}

/* ---- 0118（批次 E）：apiKey 落盘加密边界 ----
   fc_model.api_key 在内存恒为明文，加密只发生在存储边界。
   Windows：用户域 DPAPI 存 "fcenc:<base64>"；POSIX：明文直存（文件 chmod 0600
   在 save 侧收紧），不自造对称加密——无密钥管理基础设施，伪加密是伪安全。 */
#ifdef _WIN32

static const char kFcenc[] = "fcenc:";

static void b64_encode(const unsigned char *in, size_t n, char *out) {
    static const char tab[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)in[i] << 16;
        if (i + 1 < n) v |= (unsigned)in[i + 1] << 8;
        if (i + 2 < n) v |= (unsigned)in[i + 2];
        out[o++] = tab[(v >> 18) & 63];
        out[o++] = tab[(v >> 12) & 63];
        out[o++] = (i + 1 < n) ? tab[(v >> 6) & 63] : '=';
        out[o++] = (i + 2 < n) ? tab[v & 63] : '=';
    }
    out[o] = 0;
}

static int b64_value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static size_t b64_decode(const char *in, size_t n, unsigned char *out, size_t cap) {
    if (!n || n % 4) return 0;
    size_t groups = n / 4, o = 0;
    for (size_t g = 0; g < groups; g++) {
        const char *q = in + g * 4;
        int pad = 0;
        if (q[3] == '=') pad = 1;
        if (q[2] == '=' && pad) pad = 2;
        if (pad && g + 1 != groups) return 0;      /* '=' 只允许出现在末组 */
        for (int k = 4 - pad; k < 4; k++)
            if (q[k] != '=') return 0;
        unsigned v = 0;
        for (int k = 0; k < 4 - pad; k++) {
            int six = b64_value(q[k]);
            if (six < 0) return 0;
            v = (v << 6) | (unsigned)six;
        }
        v <<= 6 * (unsigned)pad;
        if (o + (size_t)(3 - pad) > cap) return 0;
        out[o++] = (unsigned char)(v >> 16);
        if (pad < 2) out[o++] = (unsigned char)(v >> 8);
        if (pad < 1) out[o++] = (unsigned char)v;
    }
    return o;
}

/* 加密落盘串：malloc 返回（调用方 free）；加密失败回退明文并留痕——丢了
   key 比存一次明文更伤用户。 */
static char *secret_store(const char *plain) {
    if (!plain) return NULL;
    if (!plain[0]) { char *e = malloc(1); if (e) e[0] = 0; return e; }
    DATA_BLOB in, out;
    in.cbData = (DWORD)strlen(plain);
    in.pbData = (BYTE *)plain;               /* CryptProtectData 只读输入 */
    if (!CryptProtectData(&in, L"fangcun-ui-api-key", NULL, NULL, NULL, 0, &out)) {
        FC_LOGW("cfg", "CryptProtectData failed; api key stays plaintext");
        char *dup = malloc(strlen(plain) + 1);
        if (dup) strcpy(dup, plain);
        return dup;
    }
    size_t b64_len = ((out.cbData + 2) / 3) * 4 + 1;
    char *stored = malloc(6 + b64_len);
    if (!stored) { LocalFree(out.pbData); return NULL; }
    memcpy(stored, kFcenc, 6);
    b64_encode(out.pbData, out.cbData, stored + 6);
    LocalFree(out.pbData);
    return stored;
}

/* 与 json_string 同一返回语义（1＝字段可用，0＝拒绝整个文件）。
   解密坏 → key 置空＋留痕，仍返回 1：坏密文不应牵连该模型的其它字段。 */
static int secret_parse(const char *stored, char *out, size_t cap, int *raw_seen) {
    if (!strncmp(stored, kFcenc, 6)) {
        const char *b64 = stored + 6;
        size_t b64n = strlen(b64);
        unsigned char *blob = malloc(b64n / 4 * 3 + 3);
        if (!blob) { out[0] = 0; return 1; }
        size_t n = b64_decode(b64, b64n, blob, b64n / 4 * 3 + 3);
        DATA_BLOB in, dec;
        BOOL ok = n > 0;
        if (ok) {
            in.cbData = (DWORD)n;
            in.pbData = blob;
            ok = CryptUnprotectData(&in, NULL, NULL, NULL, NULL, 0, &dec);
        }
        free(blob);
        if (!ok || dec.cbData >= cap) {
            if (ok) LocalFree(dec.pbData);
            out[0] = 0;
            FC_LOGW("cfg", "api key decrypt failed (other user or machine?); key cleared");
            return 1;
        }
        memcpy(out, dec.pbData, dec.cbData);
        out[dec.cbData] = 0;
        LocalFree(dec.pbData);
        return 1;
    }
    /* 旧式明文存储：兼容读入，标记待加密迁移。 */
    if (raw_seen && stored[0]) *raw_seen = 1;
    if (strlen(stored) >= cap) return 0;
    strcpy(out, stored);
    return 1;
}

#else /* POSIX：明文直存＋0600 文件权限，无迁移语义 */

static char *secret_store(const char *plain) {
    if (!plain) return NULL;
    char *dup = malloc(strlen(plain) + 1);
    if (dup) strcpy(dup, plain);
    return dup;
}

static int secret_parse(const char *stored, char *out, size_t cap, int *raw_seen) {
    (void)raw_seen;
    if (strlen(stored) >= cap) return 0;
    strcpy(out, stored);
    return 1;
}

#endif

/* 模型对象里的 "apiKey" 字段读取；存储串恶性膨胀（>1024）直接拒绝文件。 */
static int secret_read(const cJSON *obj, const char *key_name, char *out,
                       size_t cap, int *raw_seen) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key_name);
    if (!it) return 1;                    /* 缺键保持调用方默认（空 key） */
    if (!cJSON_IsString(it)) return 0;
    if (strlen(it->valuestring) > 1024) return 0;
    return secret_parse(it->valuestring, out, cap, raw_seen);
}

static int json_model(const cJSON *item, fc_model *m, int *raw_seen) {
    if (!cJSON_IsObject(item)) return 0;
    int provider = 0, cw = 0, found = 0;
    char name[sizeof m->name], base[sizeof m->base_url], key[sizeof m->api_key],
         model[sizeof m->model];
    name[0] = base[0] = key[0] = model[0] = 0;
    if (!json_string(item, "name", name, sizeof name) ||
        !json_string(item, "baseUrl", base, sizeof base) ||
        !secret_read(item, "apiKey", key, sizeof key, raw_seen) ||
        !json_string(item, "model", model, sizeof model) ||
        !json_int(item, "contextWindow", 0, 100000000, &cw, &found)) return 0;
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(item, "provider");
    if (!p || !cJSON_IsString(p)) return 0;
    for (int i = 0; i < 3; i++)
        if (!strcmp(p->valuestring, ui_provider_names[i])) provider = i + 1;
    if (!provider) return 0;
    memset(m, 0, sizeof *m);
    snprintf(m->name, sizeof m->name, "%s", name);
    snprintf(m->base_url, sizeof m->base_url, "%s", base);
    snprintf(m->api_key, sizeof m->api_key, "%s", key);
    snprintf(m->model, sizeof m->model, "%s", model);
    m->provider = (fc_agent_provider)provider;
    m->context_window = cw;
    /* 0083 S6：旧文件无此键＝false，向后兼容 */
    m->unverified = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item, "unverified"));
    return 1;
}

static int ui_load_json_text(const char *text, ui_settings *out) {
    cJSON *root = cJSON_Parse(text);
    if (!root) return 0;
    int ok = 0, v = 0, found = 0;
    if (!cJSON_IsObject(root)) { cJSON_Delete(root); return 0; }
    do {
        if (!json_int(root, "version", 1, 4, &v, &found) || !found) break;
        if (!json_string(root, "language", out->lang_code, sizeof out->lang_code)) break;
        v = (int)out->theme;
        if (!json_enum(root, "theme", ui_theme_names, 3, &v)) break;
        out->theme = (ui_theme)v;
        if (!json_int(root, "textZoom", -3, 11, &out->text_zoom, &found)) break;
        const cJSON *tc = cJSON_GetObjectItemCaseSensitive(root, "toolchain");
        if (tc) {
            if (!cJSON_IsObject(tc)) break;
            if (!json_string(tc, "cc", out->cc_path, sizeof out->cc_path) ||
                !json_string(tc, "cxx", out->cxx_path, sizeof out->cxx_path) ||
                !json_string(tc, "cmake", out->cmake_path, sizeof out->cmake_path) ||
                !json_string(tc, "git", out->git_path, sizeof out->git_path) ||
                !json_string(tc, "generator", out->generator, sizeof out->generator) ||
                !json_string(tc, "compilerRoot", out->compiler_root,
                             sizeof out->compiler_root) ||
                !json_string(tc, "kitId", out->kit_id, sizeof out->kit_id)) break;
            const cJSON *dirs = cJSON_GetObjectItemCaseSensitive(tc, "searchDirs");
            if (dirs) {
                int n = 0;
                if (!json_string_array(dirs, out->toolchain_dirs,
                                       FC_TOOLCHAIN_DIRS_MAX, &n, 0)) break;
            }
        }
        const cJSON *ed = cJSON_GetObjectItemCaseSensitive(root, "editor");
        if (ed) {
            if (!cJSON_IsObject(ed)) break;
            if (!json_bool(ed, "openLastProject", &out->open_last_project)) break;
            v = out->default_encoding;
            if (!json_enum(ed, "encoding", ui_encoding_names, 2, &v)) break;
            out->default_encoding = v;
            v = out->default_eol;
            if (!json_enum(ed, "eol", ui_eol_names, 2, &v)) break;
            out->default_eol = v;
            if (!json_bool(ed, "showLineNumbers", &out->show_line_numbers) ||
                !json_string(ed, "fontFamily", out->font_family, sizeof out->font_family) ||
                !json_int(ed, "fontSize", 6, 72, &out->font_size, &found) ||
                !json_int(ed, "tabSize", 1, 16, &out->tab_size, &found) ||
                !json_bool(ed, "useTabs", &out->use_tabs) ||
                !json_bool(ed, "softWrap", &out->soft_wrap) ||
                !json_bool(ed, "autoCloseBrackets", &out->auto_close_brackets)) break;
        }
        const cJSON *run = cJSON_GetObjectItemCaseSensitive(root, "run");
        if (run) {
            if (!cJSON_IsObject(run)) break;
            if (!json_string(run, "extraCFlags", out->extra_cflags, sizeof out->extra_cflags) ||
                !json_string(run, "extraCxxFlags", out->extra_cxxflags, sizeof out->extra_cxxflags) ||
                !json_string(run, "linkLibs", out->link_libs, sizeof out->link_libs) ||
                !json_string(run, "runArgs", out->run_args, sizeof out->run_args) ||
                !json_string(run, "runCwd", out->run_cwd, sizeof out->run_cwd) ||
                !json_string(run, "runEnv", out->run_env, sizeof out->run_env) ||
                !json_bool(run, "debugBuild", &out->debug_build)) break;
        }
        const cJSON *rad = cJSON_GetObjectItemCaseSensitive(root, "radius");
        if (rad) {
            if (!cJSON_IsObject(rad)) break;
            if (!json_int(rad, "control", 0, 16, &out->radius_control, &found) ||
                !json_int(rad, "panel", 0, 20, &out->radius_panel, &found) ||
                !json_int(rad, "surface", 0, 24, &out->radius_surface, &found)) break;
        }
        /* 0124：面板间距。缺块回落默认，越界整档判无效。 */
        const cJSON *lay = cJSON_GetObjectItemCaseSensitive(root, "layout");
        if (lay) {
            if (!cJSON_IsObject(lay)) break;
            if (!json_int(lay, "panelGap", 0, 16, &out->panel_gap, &found)) break;
        }
        const cJSON *ag = cJSON_GetObjectItemCaseSensitive(root, "agent");
        if (ag) {
            if (!cJSON_IsObject(ag)) break;
            const cJSON *models = cJSON_GetObjectItemCaseSensitive(ag, "models");
            if (models) {
                if (!cJSON_IsArray(models) ||
                    cJSON_GetArraySize(models) > FC_MODEL_MAX) break;
                int i = 0;
                cJSON *it = NULL;
                int bad = 0;
                cJSON_ArrayForEach(it, models) {
                    if (!json_model(it, &out->models[i], &out->raw_key_seen)) { bad = 1; break; }
                    i++;
                }
                if (bad) break;
                out->model_count = i;
            }
            const cJSON *dm = cJSON_GetObjectItemCaseSensitive(ag, "defaultModel");
            if (dm) {
                if (!cJSON_IsNumber(dm)) break;
                double d = dm->valuedouble;
                if (d != (double)(int)d) break;
                int def = (int)d;
                if (out->model_count == 0) {
                    if (def != -1) break;
                } else if (def < 0 || def >= out->model_count) break;
                out->default_model = def;
            } else if (out->model_count > 0) {
                out->default_model = 0;
            }
        }
        const cJSON *recent = cJSON_GetObjectItemCaseSensitive(root, "recentFolders");
        if (recent) {
            int n = 0;
            if (!json_string_array(recent, out->recent_folders, FC_RECENT_MAX, &n, 1)) break;
            out->recent_count = n;
        }
        const cJSON *dv = cJSON_GetObjectItemCaseSensitive(root, "developer");
        if (dv) {
            if (!cJSON_IsObject(dv)) break;
            if (!json_bool(dv, "devMode", &out->dev_mode)) break;
            v = out->log_level;
            if (!json_enum(dv, "logLevel", ui_log_level_names, 4, &v)) break;
            out->log_level = v;
        }
        ok = 1;
    } while (0);
    cJSON_Delete(root);
    return ok;
}

/* Format is decided by content, not by file name: JSON starts with '{' after
   leading whitespace, everything else goes to the legacy line parser. */
int ui_load_settings(const char *path, ui_settings *out) {
    if (!path || !out) return 0;
    *out = ui_default_settings();
    char *data = read_settings_text(path);
    if (!data) return 0;
    char *p = data;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    int ok = *p == '{' ? ui_load_json_text(p, out) : ui_load_txt_text(data, out);
    free(data);
    return ok;
}

static int file_exists(const char *path) {
    FILE *f = open_settings_file(path, UI_READ_MODE);
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int ensure_dir(const char *dir);

/* 0083 S1：范围校验自 ui_save_settings 提出，供选项对话框"应用"前预检草稿。
   1＝全部字段合法，0＝任一越界（调用方保持开窗提示，不落盘）。 */
int ui_validate_settings(const ui_settings *s) {
    if (!s || s->theme < UI_THEME_SYSTEM || s->theme > UI_THEME_DARK ||
        s->text_zoom < -3 || s->text_zoom > 11 ||
        s->font_size < 6 || s->font_size > 72 ||
        s->tab_size < 1 || s->tab_size > 16 ||
        s->use_tabs < 0 || s->use_tabs > 1 ||
        s->soft_wrap < 0 || s->soft_wrap > 1 ||
        s->auto_close_brackets < 0 || s->auto_close_brackets > 1 ||
        s->debug_build < 0 || s->debug_build > 1 ||
        s->dev_mode < 0 || s->dev_mode > 1 ||
        s->log_level < 0 || s->log_level > 3 ||
        s->radius_control < 0 || s->radius_control > 16 ||
        s->radius_panel < 0 || s->radius_panel > 20 ||
        s->radius_surface < 0 || s->radius_surface > 24 ||
        s->panel_gap < 0 || s->panel_gap > 16 ||
        s->recent_count < 0 || s->recent_count > FC_RECENT_MAX) return 0;
    if (s->model_count < 0 || s->model_count > FC_MODEL_MAX ||
        s->default_model >= s->model_count ||
        s->default_model < (s->model_count ? 0 : -1)) return 0;
    for (int i = 0; i < s->model_count; i++) {
        const fc_model *m = &s->models[i];
        if (m->provider < FC_AGENT_ANTHROPIC || m->provider > FC_AGENT_CUSTOM) return 0;
        if (m->context_window < 0 || m->context_window > 100000000) return 0;
    }
    return 1;
}

int ui_save_settings(const char *path, ui_settings settings) {
    if (!path || !ui_validate_settings(&settings)) return 0;
    size_t length = strlen(path);
    if (length > FC_PATH_CAP - 5) return 0;

    cJSON *root = cJSON_CreateObject();
    if (!root) return 0;
    cJSON_AddNumberToObject(root, "version", 4);
    cJSON_AddStringToObject(root, "language", settings.lang_code);
    cJSON_AddStringToObject(root, "theme", ui_theme_names[settings.theme]);
    cJSON_AddNumberToObject(root, "textZoom", settings.text_zoom);
    cJSON *tc = cJSON_AddObjectToObject(root, "toolchain");
    cJSON_AddStringToObject(tc, "kitId", settings.kit_id);
    cJSON_AddStringToObject(tc, "cc", settings.cc_path);
    cJSON_AddStringToObject(tc, "cxx", settings.cxx_path);
    cJSON_AddStringToObject(tc, "cmake", settings.cmake_path);
    cJSON_AddStringToObject(tc, "git", settings.git_path);
    cJSON_AddStringToObject(tc, "generator", settings.generator);
    cJSON_AddStringToObject(tc, "compilerRoot", settings.compiler_root);
    cJSON *dirs = cJSON_AddArrayToObject(tc, "searchDirs");
    for (int i = 0; i < FC_TOOLCHAIN_DIRS_MAX; i++)
        if (settings.toolchain_dirs[i][0])
            cJSON_AddItemToArray(dirs, cJSON_CreateString(settings.toolchain_dirs[i]));
    cJSON *ed = cJSON_AddObjectToObject(root, "editor");
    cJSON_AddBoolToObject(ed, "openLastProject", settings.open_last_project);
    cJSON_AddStringToObject(ed, "encoding", ui_encoding_names[settings.default_encoding]);
    cJSON_AddStringToObject(ed, "eol", ui_eol_names[settings.default_eol]);
    cJSON_AddBoolToObject(ed, "showLineNumbers", settings.show_line_numbers);
    cJSON_AddStringToObject(ed, "fontFamily", settings.font_family);
    cJSON_AddNumberToObject(ed, "fontSize", settings.font_size);
    cJSON_AddNumberToObject(ed, "tabSize", settings.tab_size);
    cJSON_AddBoolToObject(ed, "useTabs", settings.use_tabs);
    cJSON_AddBoolToObject(ed, "softWrap", settings.soft_wrap);
    cJSON_AddBoolToObject(ed, "autoCloseBrackets", settings.auto_close_brackets);
    cJSON *run = cJSON_AddObjectToObject(root, "run");
    cJSON_AddStringToObject(run, "extraCFlags", settings.extra_cflags);
    cJSON_AddStringToObject(run, "extraCxxFlags", settings.extra_cxxflags);
    cJSON_AddStringToObject(run, "linkLibs", settings.link_libs);
    cJSON_AddStringToObject(run, "runArgs", settings.run_args);
    cJSON_AddStringToObject(run, "runCwd", settings.run_cwd);
    cJSON_AddStringToObject(run, "runEnv", settings.run_env);
    cJSON_AddBoolToObject(run, "debugBuild", settings.debug_build);
    cJSON *rad = cJSON_AddObjectToObject(root, "radius");
    cJSON_AddNumberToObject(rad, "control", settings.radius_control);
    cJSON_AddNumberToObject(rad, "panel", settings.radius_panel);
    cJSON_AddNumberToObject(rad, "surface", settings.radius_surface);
    cJSON *lay = cJSON_AddObjectToObject(root, "layout");
    cJSON_AddNumberToObject(lay, "panelGap", settings.panel_gap);
    cJSON *ag = cJSON_AddObjectToObject(root, "agent");
    cJSON *models = cJSON_AddArrayToObject(ag, "models");
    for (int i = 0; i < settings.model_count; i++) {
        const fc_model *m = &settings.models[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "name", m->name);
        cJSON_AddStringToObject(item, "provider", ui_provider_names[m->provider - 1]);
        cJSON_AddStringToObject(item, "baseUrl", m->base_url);
        {   /* 0118（批次 E）：落盘串经 secret 边界（Windows DPAPI），空串原样。 */
            char *stored = secret_store(m->api_key);
            cJSON_AddStringToObject(item, "apiKey", stored ? stored : m->api_key);
            free(stored);
        }
        cJSON_AddStringToObject(item, "model", m->model);
        cJSON_AddNumberToObject(item, "contextWindow", m->context_window);
        if (m->unverified) cJSON_AddBoolToObject(item, "unverified", true);
        cJSON_AddItemToArray(models, item);
    }
    cJSON_AddNumberToObject(ag, "defaultModel",
                            settings.model_count ? settings.default_model : -1);
    cJSON *recent = cJSON_AddArrayToObject(root, "recentFolders");
    for (int i = 0; i < settings.recent_count; i++)
        cJSON_AddItemToArray(recent, cJSON_CreateString(settings.recent_folders[i]));
    cJSON *dv = cJSON_AddObjectToObject(root, "developer");
    cJSON_AddBoolToObject(dv, "devMode", settings.dev_mode);
    cJSON_AddStringToObject(dv, "logLevel", ui_log_level_names[settings.log_level]);

    char *text = cJSON_Print(root);
    cJSON_Delete(root);
    if (!text) return 0;

    char temp[FC_PATH_CAP], bak[FC_PATH_CAP];
    memcpy(temp, path, length);
    memcpy(temp + length, ".tmp", 5);
    memcpy(bak, path, length);
    memcpy(bak + length, ".bak", 5);
    /* 目录可能在运行期被外部删除（如用户手工清理安装目录）；保存前自愈重建。 */
    char dir[FC_PATH_CAP];
    snprintf(dir, sizeof dir, "%s", path);
    char *ds = strrchr(dir, '/'), *db = strrchr(dir, '\\');
    if (db && (!ds || db > ds)) ds = db;
    if (ds) *ds = 0; else { cJSON_free(text); return 0; }
    if (!ensure_dir(dir)) { cJSON_free(text); return 0; }
    FILE *f = open_settings_file(temp, UI_WRITE_MODE);
    if (!f) { cJSON_free(text); return 0; }
    size_t tl = strlen(text);
    int ok = fwrite(text, 1, tl, f) == tl;
    if (fclose(f)) ok = 0;
    cJSON_free(text);
    if (!ok) { remove_settings_file(temp); return 0; }
    /* Keep the previous JSON one rename away; restore it if the swap fails. */
    int moved_old = file_exists(path) && rename_settings_file(path, bak);
    if (!rename_settings_file(temp, path)) {
        if (moved_old) rename_settings_file(bak, path);
        remove_settings_file(temp);
        return 0;
    }
#ifndef _WIN32
    /* 0118（批次 E）：POSIX 无 DPAPI 等价物，明文保留但文件收紧 0600；
       失败仅留痕（FAT/exFAT 等不支持权限的载体），保存本身仍算成功。 */
    if (chmod(path, 0600) != 0)
        FC_LOGW("cfg", "chmod 0600 on settings failed: %.128s", path);
#endif
    return 1;
}

void ui_note_recent_folder(ui_settings *s, const char *path) {
    if (!s || !path || !*path) return;
    int existing = -1;
    for (int i = 0; i < s->recent_count; i++)
        if (!strcmp(s->recent_folders[i], path)) { existing = i; break; }
    if (existing >= 0) {
        if (existing == 0) return;
        char tmp[FC_PATH_CAP];
        snprintf(tmp, sizeof tmp, "%s", s->recent_folders[existing]);
        for (int i = existing; i > 0; i--)
            snprintf(s->recent_folders[i], sizeof s->recent_folders[i], "%s", s->recent_folders[i - 1]);
        snprintf(s->recent_folders[0], FC_PATH_CAP, "%s", tmp);
        return;
    }
    if (s->recent_count >= FC_RECENT_MAX) {
        for (int i = FC_RECENT_MAX - 1; i > 0; i--)
            snprintf(s->recent_folders[i], sizeof s->recent_folders[i], "%s", s->recent_folders[i - 1]);
    } else {
        for (int i = s->recent_count; i > 0; i--)
            snprintf(s->recent_folders[i], sizeof s->recent_folders[i], "%s", s->recent_folders[i - 1]);
        s->recent_count++;
    }
    snprintf(s->recent_folders[0], FC_PATH_CAP, "%s", path);
}

static int ensure_dir(const char *dir) {
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    if (!wide_path(dir, wide, FC_PATH_CAP)) return 0;
    if (_wmkdir(wide) && errno != EEXIST) return 0;
    DWORD attr = GetFileAttributesW(wide);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    if (mkdir(dir, 0700) && errno != EEXIST) return 0;
    struct stat st;
    return !stat(dir, &st) && S_ISDIR(st.st_mode);
#endif
}

int ui_settings_path(char *out, size_t cap) {
    if (!out || !cap) return 0;
    char install[FC_PATH_CAP];
    if (!fc_install_dir(install, sizeof install)) return 0;
    char dir[FC_PATH_CAP];
    int n = snprintf(dir, sizeof dir, "%sconfig", install);
    if (n < 0 || n >= (int)sizeof dir) return 0;
    if (!ensure_dir(dir)) return 0;
    n = snprintf(out, cap, "%s%cui-settings.json", dir, fc_path_sep());
    return n > 0 && (size_t)n < cap;
}

/* Pre-install-dir location, used once to carry existing settings over. */
static int legacy_settings_path(char *out, size_t cap) {
#ifdef _WIN32
    wchar_t wide_home[FC_PATH_CAP];
    DWORD home_len = GetEnvironmentVariableW(L"APPDATA", wide_home, FC_PATH_CAP);
    if (!home_len || home_len >= FC_PATH_CAP) return 0;
    char home_utf8[FC_PATH_CAP];
    if (!WideCharToMultiByte(CP_UTF8, 0, wide_home, -1, home_utf8, FC_PATH_CAP, NULL, NULL)) return 0;
    int n = snprintf(out, cap, "%s%cfangcun%cui-settings.txt", home_utf8, fc_path_sep(), fc_path_sep());
#else
    const char *home = getenv("HOME");
    if (!home || !*home) return 0;
    int n = snprintf(out, cap, "%s%c.fangcun%cui-settings.txt", home, fc_path_sep(), fc_path_sep());
#endif
    return n > 0 && (size_t)n < cap;
}

/* The pre-JSON sibling path: config/ui-settings.json -> config/ui-settings.txt. */
static int sibling_txt_path(const char *json_path, char *out, size_t cap) {
    size_t len = strlen(json_path);
    if (len < 6 || strcmp(json_path + len - 5, ".json") != 0) return 0;
    if (len + 1 > cap) return 0;
    memcpy(out, json_path, len - 5);
    memcpy(out + len - 5, ".txt", 5);
    return 1;
}

/* Load order: JSON here, then the legacy txt sibling (upgraded and renamed to
   .bak), then the pre-install-dir location. */
int ui_load_settings_migrating(const char *path, ui_settings *out) {
    if (!path || !out) return 0;
    if (ui_load_settings(path, out)) {
        /* 0118（批次 E）：读到旧式明文存储的 key 时启动即重写落盘
           （Windows 迁入 DPAPI 密文）；失败不阻断启动，下次启动再试。 */
        if (out->raw_key_seen && !ui_save_settings(path, *out))
            FC_LOGW("cfg", "re-saving settings to encrypt api keys failed");
        return 1;
    }
    char txt[FC_PATH_CAP];
    if (sibling_txt_path(path, txt, sizeof txt) && ui_load_settings(txt, out)) {
        if (ui_save_settings(path, *out)) {
            char bak[FC_PATH_CAP];
            size_t len = strlen(txt);
            memcpy(bak, txt, len);
            memcpy(bak + len, ".bak", 5);
            rename_settings_file(txt, bak);   /* best effort; JSON wins anyway */
            FC_LOGI("cfg", "upgraded config/ui-settings.txt to json");
        } else {
            FC_LOGW("cfg", "saving json after txt upgrade failed");
        }
        return 1;
    }
    char legacy[FC_PATH_CAP];
    if (!legacy_settings_path(legacy, sizeof legacy)) return 0;
    if (!ui_load_settings(legacy, out)) return 0;
    if (!ui_save_settings(path, *out))
        FC_LOGW("cfg", "migrating home settings failed to save");
    else
        FC_LOGI("cfg", "migrated settings from home location");
    return 1;
}
