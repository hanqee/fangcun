/* 0117（批次 D5）：单文件构建临时目录收尾回归。
   断言三条清理规则——F5 全链结束删目录（含编译失败）、F9 只编保留产物、
   out->build_dir 字符串字段始终保留供调用方回读。
   依赖真实 clang（POSIX 分支）；编译器缺失时 skip 退出 0（环境约束）。 */
#define _DARWIN_C_SOURCE
#include "../src/single_file.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char src_ok[FC_PATH_CAP], src_bad[FC_PATH_CAP], dir[FC_PATH_CAP];

int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(dir, sizeof dir, "%s", argv[1]);
    snprintf(src_ok, sizeof src_ok, "%s/ok.c", dir);
    snprintf(src_bad, sizeof src_bad, "%s/bad.c", dir);

    FILE *f = fopen(src_ok, "wb");
    assert(f && fputs("int main(void){return 7;}\n", f) >= 0 && !fclose(f));
    f = fopen(src_bad, "wb");
    assert(f && fputs("int main(void){this is not c}\n", f) >= 0 && !fclose(f));

    if (access("/usr/bin/clang", X_OK) != 0 && access("/opt/homebrew/bin/clang", X_OK) != 0) {
        puts("SKIP: no clang on PATH (temp cleanup untested on this host)");
        return 0;
    }

    fc_document d;
    fc_execution e;
    fc_build_config cfg = {0};

    /* 1. F5 全链：运行收尾后目录即删（exit 7 -> FC_RUN_FAILED 也算收尾） */
    assert(fc_open(&d, src_ok, FC_ENC_UTF8) == FC_OK);
    assert(fc_build_run(&d, "clang", "clang", &cfg, &e) == FC_RUN_FAILED);
    assert(e.run_exit == 7);
    assert(e.build_dir[0]);
    assert(access(e.build_dir, F_OK) != 0 && "run finished: dir must be gone");

    /* 2. F9 只编译：产物与目录保留（0111 调试重建链依赖产物在场） */
    assert(fc_compile(&d, "clang", "clang", &cfg, &e) == FC_OK);
    assert(e.build_dir[0]);
    assert(access(e.build_dir, F_OK) == 0 && "compile-only keeps the product");

    /* 3. F5 编译失败：失败路径同样清理，不留半空目录 */
    assert(fc_open(&d, src_bad, FC_ENC_UTF8) == FC_OK);
    assert(fc_build_run(&d, "clang", "clang", &cfg, &e) == FC_COMPILE_FAILED);
    assert(e.build_dir[0]);
    assert(access(e.build_dir, F_OK) != 0 && "compile failure must clean up");

    puts("PASS tmp_cleanup_test");
    return 0;
}
