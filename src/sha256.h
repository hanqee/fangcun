#ifndef FANGCUN_SHA256_H
#define FANGCUN_SHA256_H

#include <stddef.h>

/* 0112（0005 §五）：载荷逐文件 sha256 校验的哈希基件，FIPS 180-4。
   仅此一处实现，POSIX 与 Windows 共用；Windows 文件打开走宽字符。 */

#define FC_SHA256_HEX 65 /* 64 个十六进制字符 + 结尾 NUL */

typedef struct {
    unsigned h[8];
    unsigned char buf[64];
    size_t len;               /* buf 内待压缩字节数 */
    unsigned long long bytes; /* 已吸入总字节数 */
} fc_sha256_ctx;

void fc_sha256_init(fc_sha256_ctx *c);
void fc_sha256_update(fc_sha256_ctx *c, const void *data, size_t n);
void fc_sha256_final(fc_sha256_ctx *c, unsigned char out[32]);

/* 单次摘要，hex(out) 为小写 64 位 + NUL。 */
int fc_sha256_hex(const void *data, size_t n, char out[FC_SHA256_HEX]);

/* 流式文件摘要（64KB 窗）。1＝成功并写 hex；0＝打不开或读失败。 */
int fc_sha256_file(const char *path, char out[FC_SHA256_HEX]);

#endif
