#ifndef FANGCUN_TOOLKIT_H
#define FANGCUN_TOOLKIT_H

#include "single_file.h"

/* 0005 §四：kit 是解析与选择的最小单位（编译器 + make + ninja + gdb）。
   cmake 与 git 与编译器无 DWARF 耦合，不属于 kit，保持独立槽位。
   版本横幅与目标三元组的容量原属 toolchain.h，kit 模型落地后在此定义。 */
#define FC_TOOL_VERSION_MAX 96
#define FC_TOOL_TARGET_MAX 32

#define FC_KIT_ID_MAX 64
#define FC_KIT_FLAVOR_MAX 8

typedef enum { FC_KIT_PINNED = 0, FC_KIT_BUNDLED = 1, FC_KIT_SYSTEM = 2 } fc_kit_origin;

/* 能力位：has 的组成位，扫描后由成员路径非空推导。 */
#define FC_KIT_CC    (1u << 0)
#define FC_KIT_CXX   (1u << 1)
#define FC_KIT_MAKE  (1u << 2)
#define FC_KIT_NINJA (1u << 3)
#define FC_KIT_GDB   (1u << 4)

enum { FC_KIT_PROBE_UNPROBED = 0, FC_KIT_PROBE_OK = 1, FC_KIT_PROBE_FAILED = 2 };

typedef struct {
    char root[FC_PATH_CAP];          /* 工具集根；扫描目录以 bin 结尾时取其父目录 */
    fc_kit_origin origin;            /* 钉住 > 内置 > 系统 PATH，决定徽标与优先级 */
    int abi;                         /* 32 / 64：调试器位宽必须与被调试程序一致 */
    char cc[FC_PATH_CAP], cxx[FC_PATH_CAP];
    char make[FC_PATH_CAP], ninja[FC_PATH_CAP], gdb[FC_PATH_CAP];
    unsigned has;                    /* 槽位位图，构成能力位 */
    char libc_flavor[FC_KIT_FLAVOR_MAX]; /* "msvcrt"/"ucrt"/"system"；空＝Windows  kit 未定 */
    char id[FC_KIT_ID_MAX];          /* family|target|版本号摘要，跨扫描稳定 */
    char family[8];                  /* "GCC" or "Clang" */
    char version[FC_TOOL_VERSION_MAX];
    char target[FC_TOOL_TARGET_MAX];
    int probe_state;                 /* FC_KIT_PROBE_*：cc --version 探活结果 */
} fc_kit;

/* 由成员路径与 target 重算 has/abi/libc_flavor/id 摘要前缀之外的字段；
   扫描层在填完路径后调用一次。id 冲突去重由 fc_kit_assign_ids 处理。 */
void fc_kit_refresh(fc_kit *kit);

/* 列表级 id 去重：同 family|target|version 的多套 kit 追加 "#2"、"#3"… */
void fc_kit_assign_ids(fc_kit *kits, int count);

/* 按 kit_id 选择；id 为空或未命中时回退第一套（现状"suites[0] 即自动"）；
   空列表返回 NULL。 */
const fc_kit *fc_kits_select(const fc_kit *kits, int count, const char *kit_id);

/* cc 路径等值查找，用于 v14 散字段 → kit 选择的无损迁移匹配。 */
const fc_kit *fc_kit_find_by_cc(const fc_kit *kits, int count, const char *cc_path);

#endif
