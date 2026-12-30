#ifndef FANGCUN_EDITION_H
#define FANGCUN_EDITION_H

#include "single_file.h"
#include "toolkit.h"

/* 0005 §五：edition.json 是完整版载荷清单（tools/package_win_full.sh 写入）。
   内核据此在选项页展示"载荷里有什么、哪个能用、哪个缺"；
   文件缺失、JSON 非法或非 full 形态 → 轻量，同一 exe 同一代码路径。 */

#define FC_EDITION_KERNEL_MAX 16
#define FC_EDITION_KITS_MAX 4
#define FC_EDITION_TOOLS_MAX 16
#define FC_EDITION_TOOL_MAX 32
#define FC_EDITION_ROOT_MAX 256
#define FC_EDITION_NOTE_MAX 512

typedef struct {
    char id[FC_KIT_ID_MAX];
    char root[FC_EDITION_ROOT_MAX];   /* 包内相对目录，如 compilers/<kit> */
    char version[FC_TOOL_VERSION_MAX];
    char libc_flavor[FC_KIT_FLAVOR_MAX];
    int abi;                          /* 32 / 64；0＝清单未给 */
    int gdb;                          /* 清单 gdb 位：1＝载荷含 gdb */
    char gdb_note[FC_EDITION_NOTE_MAX];
    char tools[FC_EDITION_TOOLS_MAX][FC_EDITION_TOOL_MAX]; /* has{} 键名原样 */
    int tool_ok[FC_EDITION_TOOLS_MAX];
    int tool_count;
} fc_edition_kit;

typedef struct {
    int present;                      /* 1 = 完整版清单可用 */
    char edition[16];
    char platform[16];
    char version[24];                 /* 发行版本串 */
    char kernel_min[FC_EDITION_KERNEL_MAX]; /* 兼容内核下限 */
    char built_at[32];
    int abi;
    fc_edition_kit kits[FC_EDITION_KITS_MAX];
    int kit_count;
} fc_edition;

/* 解析 <install_dir>edition.json。返回 1 表示完整版清单可用；
   文件缺失、JSON 非法、edition≠"full" 或 kits 空 → 返回 0 并清零 out。
   逐文件 sha256 校验不在本层（清单只带归档 zip 摘要）。 */
int fc_edition_probe(const char *install_dir, fc_edition *out);

/* 按扫描到的 kit 根目录匹配清单条目：两侧取路径末段（目录名）做
   ASCII 大小写不敏感比较。未命中返回 NULL。 */
const fc_edition_kit *fc_edition_match(const fc_edition *ed, const char *kit_root);

/* ---- 0112（0005 §五）：payload.sha256 逐文件核对 ---- */

typedef struct {
    int state;      /* 0＝不可校验（无清单/清单打不开），1＝通过，2＝有差异 */
    int checked;    /* 清单有效行数 */
    int missing;    /* 文件缺失数（fc_sha256_file 打不开/读失败） */
    int mismatched; /* 哈希不符数 */
    int bad_count;  /* 差异样例实数（≤3，按发现序） */
    char bad_sample[3][FC_PATH_CAP];
    int kit_bad[FC_EDITION_KITS_MAX]; /* 按清单 kit 序归因的差异数 */
} fc_edition_verify_out;

/* 读 <install_dir>payload.sha256 逐行核对 compilers 树（同步整数秒级，
   调用方须走后台线程，0005 §五约束 3）。返回 1＝已核对（结果看 out->state），
   0＝无清单或整份不可读（out 已清零，state=0：轻量版/旧包行为不变）。
   清单外多出的文件不计差异（清单是下限：机房用户可能往树里放东西）。 */
int fc_edition_verify(const char *install_dir, const fc_edition *ed,
                      fc_edition_verify_out *out);

/* 零 Python 哨兵（0005 §六）：解析 PE 导入表，检查是否含 libpython。
   返回 1＝导入 libpython，0＝干净，-1＝读不了或非 PE（视为未验证）。 */
int fc_pe_libpython_imports(const char *path);

#endif
