#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "toolkit.h"
#include "path_utils.h"
#include "process.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#else
#include <windows.h>
#endif

static int file_present(const char *path) {
#ifdef _WIN32
    wchar_t *wide = fc_wide(path);
    if (!wide) return 0;
    DWORD attr = GetFileAttributesW(wide);
    free(wide);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode);
#endif
}

/* 位宽由横幅里的 target triple 决定而非宿主机：交叉 kit 在 arm64 宿主机上
   仍产出 64 位码。无 Target 行的本机 kit 按宿主指针宽度计。 */
static int abi_of_target(const char *target) {
    static const char *const wide[] = { "x86_64", "amd64", "aarch64", "arm64", "ppc64", "riscv64" };
    static const char *const thin[] = { "i386", "i486", "i586", "i686", "armv7", "mipsel" };
    if (!target || !*target) return (int)(sizeof(void *) * 8);
    for (size_t i = 0; i < sizeof wide / sizeof wide[0]; i++)
        if (strstr(target, wide[i])) return 64;
    for (size_t i = 0; i < sizeof thin / sizeof thin[0]; i++)
        if (strstr(target, thin[i])) return 32;
    return 0;
}

static int target_is_windows(const char *target) {
    return strstr(target, "mingw") || strstr(target, "w64") || strstr(target, "-windows");
}

/* msvcrt/ucrt 之分只存在于 MinGW-w64 kit，且直接决定 Win7 可用性，故属 kit
   身份（0005 §四）。证据取 sysroot 旁的导入库文件。 */
static void flavor_of(fc_kit *kit) {
    kit->libc_flavor[0] = 0;
    if (!kit->target[0] || !target_is_windows(kit->target)) {
        snprintf(kit->libc_flavor, sizeof kit->libc_flavor, "system");
        return;
    }
    if (!kit->root[0]) return; /* 扫描目录无法归位到 root 布局：未知 */
    char probe[FC_PATH_CAP];
    if (snprintf(probe, sizeof probe, "%s/%s/lib/libmsvcrt.a", kit->root, kit->target) < (int)sizeof probe &&
        file_present(probe)) {
        snprintf(kit->libc_flavor, sizeof kit->libc_flavor, "msvcrt");
        return;
    }
    if (snprintf(probe, sizeof probe, "%s/%s/lib/libucrt.a", kit->root, kit->target) < (int)sizeof probe &&
        file_present(probe)) {
        snprintf(kit->libc_flavor, sizeof kit->libc_flavor, "ucrt");
    }
}

/* id＝family|target|版本号：取横幅中第一段含点的数字串（跳过 Rev3 之类），
   同一 kit 两次扫描得到同一 id，配置里的 kitId 因此跨重启可找回。 */
static void id_summary(const fc_kit *kit, char *out, size_t cap) {
    char ver[24] = "";
    const char *p = kit->version;
    while (*p) {
        if ((*p < '0' || *p > '9') && *p != '.') { p++; continue; }
        const char *q = p;
        size_t v = 0;
        int dotted = 0;
        while ((*q >= '0' && *q <= '9') || *q == '.') {
            if (*q == '.') dotted = 1;
            if (v < sizeof ver - 1) ver[v++] = *q;
            q++;
        }
        while (v && ver[v - 1] == '.') v--;
        ver[v] = 0;
        if (v && dotted) break; /* 完整版本号 */
        ver[0] = 0;
        p = q;
    }
    snprintf(out, cap, "%s|%s|%s", kit->family, kit->target[0] ? kit->target : "host", ver);
}

void fc_kit_refresh(fc_kit *kit) {
    kit->has = 0;
    if (kit->cc[0]) kit->has |= FC_KIT_CC;
    if (kit->cxx[0]) kit->has |= FC_KIT_CXX;
    if (kit->make[0]) kit->has |= FC_KIT_MAKE;
    if (kit->ninja[0]) kit->has |= FC_KIT_NINJA;
    if (kit->gdb[0]) kit->has |= FC_KIT_GDB;
    kit->abi = abi_of_target(kit->target);
    flavor_of(kit);
}

void fc_kit_assign_ids(fc_kit *kits, int count) {
    for (int i = 0; i < count; i++) {
        char base[FC_KIT_ID_MAX];
        id_summary(&kits[i], base, sizeof base);
        size_t blen = strlen(base);
        int dup = 0;
        for (int k = 0; k < i; k++)
            if (!strncmp(kits[k].id, base, blen) &&
                (kits[k].id[blen] == 0 || kits[k].id[blen] == '#')) dup++;
        if (dup) snprintf(kits[i].id, FC_KIT_ID_MAX, "%s#%d", base, dup + 1);
        else snprintf(kits[i].id, FC_KIT_ID_MAX, "%s", base);
    }
}

const fc_kit *fc_kits_select(const fc_kit *kits, int count, const char *kit_id) {
    if (!kits || count <= 0) return NULL;
    if (kit_id && *kit_id) {
        for (int i = 0; i < count; i++)
            if (!strcmp(kits[i].id, kit_id)) return &kits[i];
        return NULL; /* 选中的 kit 已消失：调用方回退散字段/环境路径 */
    }
    return &kits[0];
}

const fc_kit *fc_kit_find_by_cc(const fc_kit *kits, int count, const char *cc_path) {
    if (!kits || !cc_path || !*cc_path) return NULL;
    for (int i = 0; i < count; i++)
        if (!strcmp(kits[i].cc, cc_path)) return &kits[i];
    return NULL;
}
