#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "edition.h"
#include "cJSON.h"
#include "sha256.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define FC_EDITION_FILE "edition.json"
#define FC_EDITION_TEXT_MAX (256 * 1024)
#define FC_PAYLOAD_FILE "payload.sha256"
#define FC_PAYLOAD_TEXT_MAX (4 * 1024 * 1024)

/* install_dir 按 fc_install_dir 的约定带结尾分隔符。 */
static char *read_text_at(const char *install_dir, const char *name, size_t cap) {
    char path[FC_PATH_CAP];
    if (snprintf(path, sizeof path, "%s%s", install_dir, name) >= (int)sizeof path)
        return NULL;
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, FC_PATH_CAP))
        return NULL;
    FILE *f = _wfopen(wide, L"rb");
#else
    FILE *f = fopen(path, "rb");
#endif
    if (!f) return NULL;
    char *data = malloc(cap + 1);
    if (!data) { fclose(f); return NULL; }
    size_t n = fread(data, 1, cap, f);
    int bad = ferror(f) || n >= cap;
    if (fclose(f) || bad) { free(data); return NULL; }
    data[n] = 0;
    return data;
}

static char *read_edition_text(const char *install_dir) {
    return read_text_at(install_dir, FC_EDITION_FILE, FC_EDITION_TEXT_MAX);
}

static int ed_string(const cJSON *obj, const char *key, char *out, size_t cap) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsString(it) || strlen(it->valuestring) >= cap) return 0;
    memcpy(out, it->valuestring, strlen(it->valuestring) + 1);
    return 1;
}

/* 可选字符串：缺失或超长不视为坏清单，留空即可。 */
static void ed_opt_string(const cJSON *obj, const char *key, char *out, size_t cap) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(it) && strlen(it->valuestring) < cap)
        memcpy(out, it->valuestring, strlen(it->valuestring) + 1);
}

static int ed_abi(const cJSON *obj) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, "abi");
    if (!cJSON_IsNumber(it) || (it->valueint != 32 && it->valueint != 64)) return 0;
    return it->valueint;
}

/* 解析清单的单个 kit 条目；必填坏（id/root）返回 0。 */
static int parse_edition_kit(const cJSON *k, fc_edition_kit *out) {
    memset(out, 0, sizeof *out);
    if (!ed_string(k, "id", out->id, sizeof out->id)) return 0;
    if (!ed_string(k, "root", out->root, sizeof out->root)) return 0;
    ed_opt_string(k, "version", out->version, sizeof out->version);
    ed_opt_string(k, "libc_flavor", out->libc_flavor, sizeof out->libc_flavor);
    ed_opt_string(k, "gdb_note", out->gdb_note, sizeof out->gdb_note);
    out->abi = ed_abi(k);
    const cJSON *gdb = cJSON_GetObjectItemCaseSensitive(k, "gdb");
    out->gdb = cJSON_IsBool(gdb) && cJSON_IsTrue(gdb);
    const cJSON *has = cJSON_GetObjectItemCaseSensitive(k, "has");
    if (cJSON_IsObject(has)) {
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, has) {
            if (!it->string || !cJSON_IsBool(it) || out->tool_count >= FC_EDITION_TOOLS_MAX)
                continue;
            if (strlen(it->string) >= FC_EDITION_TOOL_MAX) continue;
            snprintf(out->tools[out->tool_count], FC_EDITION_TOOL_MAX, "%s", it->string);
            out->tool_ok[out->tool_count] = cJSON_IsTrue(it);
            out->tool_count++;
        }
    }
    return 1;
}

int fc_edition_probe(const char *install_dir, fc_edition *out) {
    if (!install_dir || !out) return 0;
    memset(out, 0, sizeof *out);
    char *text = read_edition_text(install_dir);
    if (!text) return 0;
    cJSON *root = cJSON_Parse(text);
    free(text);
    if (!root) return 0;
    int ok = 0;
    do {
        if (!cJSON_IsObject(root)) break;
        char edition[16];
        if (!ed_string(root, "edition", edition, sizeof edition) ||
            strcmp(edition, "full") != 0)
            break;   /* 缺字段或非 full＝轻量形态 */
        snprintf(out->edition, sizeof out->edition, "%s", edition);
        out->abi = ed_abi(root);
        ed_opt_string(root, "platform", out->platform, sizeof out->platform);
        ed_opt_string(root, "version", out->version, sizeof out->version);
        ed_opt_string(root, "kernel_min", out->kernel_min, sizeof out->kernel_min);
        ed_opt_string(root, "built_at", out->built_at, sizeof out->built_at);
        const cJSON *kits = cJSON_GetObjectItemCaseSensitive(root, "kits");
        if (!cJSON_IsArray(kits) || cJSON_GetArraySize(kits) < 1) break;
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, kits) {
            if (!cJSON_IsObject(it) || out->kit_count >= FC_EDITION_KITS_MAX) continue;
            if (!parse_edition_kit(it, &out->kits[out->kit_count])) continue;
            out->kit_count++;
        }
        if (!out->kit_count) break;
        if (!out->abi) out->abi = out->kits[0].abi;   /* 顶层缺 abi 时回落首个 kit */
        out->present = 1;
        ok = 1;
    } while (0);
    cJSON_Delete(root);
    if (!ok) memset(out, 0, sizeof *out);
    return ok;
}

/* 路径末段（目录名），兼容 / 与 \ 分隔，忽略结尾分隔符。 */
static const char *path_basename(const char *p) {
    const char *base = p;
    for (const char *q = p; *q; q++)
        if (*q == '/' || *q == '\\') base = q + 1;
    while (base[0] && (base[0] == '/' || base[0] == '\\')) base++;
    return base;
}

static int ascii_iequal(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

const fc_edition_kit *fc_edition_match(const fc_edition *ed, const char *kit_root) {
    if (!ed || !ed->present || !kit_root || !kit_root[0]) return NULL;
    const char *want = path_basename(kit_root);
    if (!want[0]) return NULL;
    for (int i = 0; i < ed->kit_count; i++)
        if (ascii_iequal(want, path_basename(ed->kits[i].root)))
            return &ed->kits[i];
    return NULL;
}

/* ---- 0112（0005 §五）：payload.sha256 逐文件核对 ---- */

/* 清单行属哪个 kit：root 段（如 compilers/<kit>）整体前缀命中才算。
   返回 kit 序号，归因不到返回 -1（仍参与计数，只是不进 kit_bad）。 */
static int line_kit_index(const fc_edition *ed, const char *rel) {
    for (int i = 0; i < ed->kit_count; i++) {
        size_t rlen = strlen(ed->kits[i].root);
        if (!rlen) continue;
        if (strncmp(rel, ed->kits[i].root, rlen) != 0) continue;
        if (rel[rlen] == '/' || rel[rlen] == '\\') return i;
    }
    return -1;
}

static void record_bad(fc_edition_verify_out *o, const char *rel) {
    if (o->bad_count < 3)
        snprintf(o->bad_sample[o->bad_count], FC_PATH_CAP, "%s", rel);
    o->bad_count++;
}

int fc_edition_verify(const char *install_dir, const fc_edition *ed,
                      fc_edition_verify_out *out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (!install_dir || !ed || !ed->present) return 0;
    char *text = read_text_at(install_dir, FC_PAYLOAD_FILE, FC_PAYLOAD_TEXT_MAX);
    if (!text) return 0;   /* 无清单：不可校验，state=0，轻量版/旧包行为不变 */

    char *cursor = text;
    while (cursor && *cursor) {
        char *nl = strchr(cursor, '\n');
        size_t len = nl ? (size_t)(nl - cursor) : strlen(cursor);
        /* 行内就地封口（缓冲区所有者），下轮从 nl+1 起步 */
        cursor[len] = 0;
        char *next = nl ? nl + 1 : NULL;
        while (len && cursor[len - 1] == '\r') cursor[--len] = 0;

        if (len >= 67 && cursor[64] == ' ' &&
            (cursor[65] == ' ' || cursor[65] == '*') &&
            !strchr(cursor, '"')) {   /* 引号形态（转义名）不支持 */
            int hex_ok = 1;
            for (int i = 0; i < 64; i++)
                if (!isxdigit((unsigned char)cursor[i])) { hex_ok = 0; break; }
            if (hex_ok) {
                const char *rel = cursor + 66;
                int kit = line_kit_index(ed, rel);
                char path[FC_PATH_CAP];
                if (snprintf(path, sizeof path, "%s%s", install_dir, rel) < (int)sizeof path) {
                    char want[FC_SHA256_HEX], got[FC_SHA256_HEX];
                    memcpy(want, cursor, 64); want[64] = 0;
                    out->checked++;
                    if (!fc_sha256_file(path, got)) {
                        out->missing++;
                        record_bad(out, rel);
                        if (kit >= 0) out->kit_bad[kit]++;
                    } else if (strcasecmp(got, want) != 0) {
                        out->mismatched++;
                        record_bad(out, rel);
                        if (kit >= 0) out->kit_bad[kit]++;
                    }
                }
            }
        }
        cursor = next;
    }
    free(text);
    if (out->checked == 0) return 0;  /* 整份清单无有效行：当作不可校验 */
    out->state = (out->missing || out->mismatched) ? 2 : 1;
    return 1;
}

/* ---- 零 Python 哨兵：PE 导入表扫描 ---- */

static unsigned pe_u16(const unsigned char *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static unsigned pe_u32(const unsigned char *p) {
    return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) |
           ((unsigned)p[3] << 24);
}

static int read_at(FILE *f, long off, void *buf, size_t len) {
    if (off < 0 || fseek(f, off, SEEK_SET) != 0) return 0;
    return fread(buf, 1, len, f) == len;
}

/* RVA → 文件偏移：在节表里找包含该 RVA 的节。找不到返回 -1。 */
static long rva_to_offset(FILE *f, long sections_off, int section_count, unsigned rva) {
    for (int i = 0; i < section_count; i++) {
        unsigned char sh[40];
        if (!read_at(f, sections_off + (long)i * 40, sh, sizeof sh)) return -1;
        unsigned va = pe_u32(sh + 12), vsize = pe_u32(sh + 8), raw = pe_u32(sh + 16),
                 praw = pe_u32(sh + 20);
        unsigned span = vsize > raw ? vsize : raw;
        if (rva >= va && rva < va + span) return (long)rva - va + (long)praw;
    }
    return -1;
}

static int name_imports_libpython(FILE *f, long off) {
    if (off < 0) return 0;
    char name[FC_EDITION_TOOL_MAX * 2];
    size_t n = 0;
    for (; n < sizeof name - 1; n++) {
        char c;
        if (fseek(f, off + (long)n, SEEK_SET) != 0 || fread(&c, 1, 1, f) != 1) break;
        if (!c) break;
        name[n] = c;
    }
    name[n] = 0;
    for (size_t i = 0; i + 9 <= n; i++)
        if (!strncasecmp(name + i, "libpython", 9)) return 1;
    return 0;
}

int fc_pe_libpython_imports(const char *path) {
    if (!path || !path[0]) return -1;
#ifdef _WIN32
    wchar_t wide[FC_PATH_CAP];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, FC_PATH_CAP))
        return -1;
    FILE *f = _wfopen(wide, L"rb");
#else
    FILE *f = fopen(path, "rb");
#endif
    if (!f) return -1;
    int result = -1;
    unsigned char head[4];
    unsigned char nt[24 + 248];   /* COFF 文件头 + 两代可选头（含数据目录前缀） */
    do {
        if (!read_at(f, 0, head, 4) || memcmp(head, "MZ", 2)) break;
        unsigned char lf[4];
        if (!read_at(f, 0x3C, lf, 4)) break;
        long pe_off = (long)pe_u32(lf);
        if (pe_off < 0 || !read_at(f, pe_off, nt, sizeof nt)) break;
        if (memcmp(nt, "PE\0\0", 4)) break;
        int sections = (int)pe_u16(nt + 6);
        int opt_size = (int)pe_u16(nt + 20);
        if (sections <= 0 || sections > 96 || opt_size < 224) break;
        const unsigned char *opt = nt + 24;
        unsigned magic = pe_u16(opt);
        int pe32plus = magic == 0x20b;
        if (magic != 0x10b && !pe32plus) break;
        /* 数据目录起点：PE32＝可选头 +96，PE32+＝+112；导入表是第 2 项。 */
        unsigned dirs = pe32plus ? 112u : 96u;
        if ((int)(dirs + 2 * 8) > opt_size) break;
        if (pe_u32(opt + dirs - 4) < 2) break;   /* NumberOfRvaAndSizes */
        unsigned import_rva = pe_u32(opt + dirs + 8), import_size = pe_u32(opt + dirs + 12);
        if (!import_rva || !import_size) break;
        long sections_off = pe_off + 24 + opt_size;
        long import_off = rva_to_offset(f, sections_off, sections, import_rva);
        if (import_off < 0) break;
        size_t entries = import_size / 20;
        if (entries > 512) entries = 512;
        result = 0;
        for (size_t i = 0; i < entries; i++) {
            unsigned char desc[20];
            if (!read_at(f, import_off + (long)i * 20, desc, sizeof desc)) { result = -1; break; }
            unsigned name_rva = pe_u32(desc + 12);
            if (!name_rva && !pe_u32(desc) && !pe_u32(desc + 16)) break;  /* 终止空项 */
            if (!name_rva) continue;
            long name_off = rva_to_offset(f, sections_off, sections, name_rva);
            if (name_off < 0) continue;
            if (name_imports_libpython(f, name_off)) { result = 1; break; }
        }
    } while (0);
    fclose(f);
    return result;
}
