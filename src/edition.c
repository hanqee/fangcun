#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "edition.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define FC_EDITION_FILE "edition.json"
#define FC_EDITION_TEXT_MAX (256 * 1024)

/* install_dir 按 fc_install_dir 的约定带结尾分隔符。 */
static char *read_edition_text(const char *install_dir) {
    char path[FC_PATH_CAP];
    if (snprintf(path, sizeof path, "%s%s", install_dir, FC_EDITION_FILE) >= (int)sizeof path)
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
    char *data = malloc(FC_EDITION_TEXT_MAX + 1);
    if (!data) { fclose(f); return NULL; }
    size_t n = fread(data, 1, FC_EDITION_TEXT_MAX, f);
    int bad = ferror(f) || n >= (size_t)FC_EDITION_TEXT_MAX;
    if (fclose(f) || bad) { free(data); return NULL; }
    data[n] = 0;
    return data;
}

static int ed_string(const cJSON *obj, const char *key, char *out, size_t cap) {
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsString(it) || strlen(it->valuestring) >= cap) return 0;
    memcpy(out, it->valuestring, strlen(it->valuestring) + 1);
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
        const cJSON *bundle = cJSON_GetObjectItemCaseSensitive(root, "bundle");
        if (!cJSON_IsBool(bundle) || !cJSON_IsTrue(bundle)) break; /* 缺字段＝轻量 */
        out->bundle = 1;
        if (!ed_string(root, "minKernel", out->min_kernel, sizeof out->min_kernel)) break;
        if (!ed_string(root, "kitId", out->kit_id, sizeof out->kit_id)) break;
        if (!ed_string(root, "kitVersion", out->kit_version, sizeof out->kit_version)) break;
        const cJSON *abi = cJSON_GetObjectItemCaseSensitive(root, "abi");
        if (!cJSON_IsNumber(abi) || (abi->valueint != 32 && abi->valueint != 64)) break;
        out->abi = abi->valueint;
        if (!ed_string(root, "libcFlavor", out->libc_flavor, sizeof out->libc_flavor)) break;
        const cJSON *files = cJSON_GetObjectItemCaseSensitive(root, "files");
        if (!cJSON_IsArray(files) || cJSON_GetArraySize(files) < 1) break;
        out->file_count = cJSON_GetArraySize(files);
        out->present = 1;
        ok = 1;
    } while (0);
    cJSON_Delete(root);
    if (!ok) memset(out, 0, sizeof *out);
    return ok;
}
