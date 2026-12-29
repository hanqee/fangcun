/* 0005 R0：edition.json 载荷清单探测的纯逻辑测试（不依赖 UI）。 */
#include "../src/edition.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#endif

static void write_manifest(const char *dir, const char *json) {
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%sedition.json", dir);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs(json, f);
    assert(!fclose(f));
}

int main(void) {
    char dir[64];
    snprintf(dir, sizeof dir, "/tmp/fc-edition-test-%ld/", (long)getpid());
    assert(!mkdir(dir, 0755) || errno == EEXIST);

    /* 文件缺失＝轻量形态：返回 0 且 out 清零 */
    fc_edition ed;
    memset(&ed, 0xAA, sizeof ed);
    assert(!fc_edition_probe(dir, &ed));
    assert(!ed.present && !ed.bundle && !ed.abi && !ed.kit_id[0]);

    /* JSON 非法 */
    write_manifest(dir, "{ not json ");
    assert(!fc_edition_probe(dir, &ed));

    /* bundle 缺失或为 false 都算轻量 */
    write_manifest(dir, "{\"minKernel\":\"0.1\",\"kitId\":\"GCC|x|1\",\"kitVersion\":\"13.2\","
                        "\"abi\":64,\"libcFlavor\":\"ucrt\",\"files\":[\"bin/gcc.exe\"]}");
    assert(!fc_edition_probe(dir, &ed));
    write_manifest(dir, "{\"bundle\":false,\"minKernel\":\"0.1\",\"kitId\":\"GCC|x|1\","
                        "\"kitVersion\":\"13.2\",\"abi\":64,\"libcFlavor\":\"ucrt\","
                        "\"files\":[\"bin/gcc.exe\"]}");
    assert(!fc_edition_probe(dir, &ed));

    /* 必填字段坏：abi 非 32/64 */
    write_manifest(dir, "{\"bundle\":true,\"minKernel\":\"0.1\",\"kitId\":\"GCC|x|1\","
                        "\"kitVersion\":\"13.2\",\"abi\":128,\"libcFlavor\":\"ucrt\","
                        "\"files\":[\"bin/gcc.exe\"]}");
    assert(!fc_edition_probe(dir, &ed));

    /* files 为空数组 */
    write_manifest(dir, "{\"bundle\":true,\"minKernel\":\"0.1\",\"kitId\":\"GCC|x|1\","
                        "\"kitVersion\":\"13.2\",\"abi\":64,\"libcFlavor\":\"ucrt\",\"files\":[]}");
    assert(!fc_edition_probe(dir, &ed));

    /* 合法清单：全部字段解析、file_count 正确 */
    write_manifest(dir, "{\"bundle\":true,\"minKernel\":\"0.1.1-alpha\",\"kitId\":\"GCC|w64-mingw32|13.2\","
                        "\"kitVersion\":\"13.2.0\",\"abi\":32,\"libcFlavor\":\"msvcrt\","
                        "\"files\":[\"bin/i686-w64-mingw32-gcc.exe\",\"lib/\"]}");
    memset(&ed, 0, sizeof ed);
    assert(fc_edition_probe(dir, &ed));
    assert(ed.present && ed.bundle);
    assert(!strcmp(ed.min_kernel, "0.1.1-alpha"));
    assert(!strcmp(ed.kit_id, "GCC|w64-mingw32|13.2"));
    assert(!strcmp(ed.kit_version, "13.2.0"));
    assert(ed.abi == 32);
    assert(!strcmp(ed.libc_flavor, "msvcrt"));
    assert(ed.file_count == 2);

    char file[FC_PATH_CAP];
    snprintf(file, sizeof file, "%sedition.json", dir);
    assert(!remove(file));
    assert(!rmdir(dir));

    printf("PASS: edition manifest probe (missing/invalid/bundle/fields/valid)\n");
    return 0;
}
