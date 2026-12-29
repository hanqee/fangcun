#ifndef FANGCUN_EDITION_H
#define FANGCUN_EDITION_H

#include "single_file.h"
#include "toolkit.h"

/* 0005 §五：edition.json 是完整版载荷清单。内核据此上报能力位；
   缺失或 bundle=false → 轻量形态，同一 exe 同一代码路径。 */

#define FC_EDITION_KERNEL_MAX 16

typedef struct {
    int present;                    /* 1 = manifest 存在且通过解析 */
    char min_kernel[FC_EDITION_KERNEL_MAX]; /* 兼容内核下限（版本字符串） */
    char kit_id[FC_KIT_ID_MAX];     /* 载荷对应的 kit 标识 */
    char kit_version[FC_TOOL_VERSION_MAX];
    int abi;                        /* 32 / 64 */
    char libc_flavor[FC_KIT_FLAVOR_MAX];
    int bundle;                     /* bundle=true 才算携带载荷 */
    int file_count;                 /* files[] 条目数（校验执行属 R1） */
} fc_edition;

/* 解析 <install_dir>edition.json。返回 1 表示清单可用（present/bundle 已填）；
   文件缺失、JSON 非法或必填字段坏 → 返回 0 并清零 out（轻量形态）。
   纯探测：逐文件 sha256 校验与"就绪/降级"提示在 R1 接入。 */
int fc_edition_probe(const char *install_dir, fc_edition *out);

#endif
