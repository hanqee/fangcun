/* 0081-5.3：诊断行解析的 headless 用例（仅测纯函数，不驱动界面）。 */
#define main fangcun_app_main
#include "../src/main.c"
#undef main
#include <assert.h>
#include <string.h>

int main(void) {
    char p[FC_PATH_CAP];
    int ln = 0, col = 0, sev = -1;

    /* clang/gcc 三段定位 */
    assert(parse_diag("/tmp/a b/main test.c:1:11: error: expected ')'",
                      p, sizeof p, &ln, &col, &sev));
    assert(!strcmp(p, "/tmp/a b/main test.c") && ln == 1 && col == 11 && sev == 1);

    /* 两段定位（无列号）→ 列回退 1 */
    assert(parse_diag("C:\\proj\\main.c:12: error: undefined identifier",
                      p, sizeof p, &ln, &col, &sev));
    assert(!strcmp(p, "C:\\proj\\main.c") && ln == 12 && col == 1 && sev == 1);

    /* 警告与附注分级 */
    assert(parse_diag("main.cpp:7: warning: unused variable 'x'",
                      p, sizeof p, &ln, &col, &sev));
    assert(!strcmp(p, "main.cpp") && sev == 2);
    assert(parse_diag("/a/b.c:9:13: note: expanded from here",
                      p, sizeof p, &ln, &col, &sev));
    assert(sev == 0 && col == 13);

    /* fatal error 归为错误级 */
    assert(parse_diag("/x/fatal.c:2:1: fatal error: 'z' file not found",
                      p, sizeof p, &ln, &col, &sev));
    assert(sev == 1);

    /* 相对路径 */
    assert(parse_diag("../src/main.c:3:4: error: x", p, sizeof p, &ln, &col, &sev));
    assert(!strcmp(p, "../src/main.c"));

    /* 非定位行必须拒绝 */
    assert(!parse_diag("int main( {", p, sizeof p, &ln, &col, &sev));
    assert(!parse_diag("In file included from /x/y.h:3:", p, sizeof p, &ln, &col, &sev));
    assert(!parse_diag("ld: library not found for -lfoo", p, sizeof p, &ln, &col, &sev));
    assert(!parse_diag("collect2: error: ld returned 1 exit status",
                       p, sizeof p, &ln, &col, &sev));
    assert(!parse_diag("make: *** [all] Error 2", p, sizeof p, &ln, &col, &sev));
    assert(!parse_diag(":5:9: error: path missing", p, sizeof p, &ln, &col, &sev));

    /* 路径含冒号盘符开头不误判为定位 */
    assert(!parse_diag("C:\\tmp\\build.log", p, sizeof p, &ln, &col, &sev));

    printf("PASS: diag line parsing (locate, severity, rel/abs/win paths, rejects)\n");
    return 0;
}
