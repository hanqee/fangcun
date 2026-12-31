/* 0111（0005 §10.4）：构建档参数贯通的命令行断言——假编译器/假 cmake
   把 argv 逐行写日志，覆盖单文件与项目两条链的 -g/-O0 拼法、用户 -O
   覆盖语义与默认档逐 token 零回归。不依赖真实工具链。 */
#define _DARWIN_C_SOURCE
#include "../src/single_file.h"
#include "../src/path_utils.h"
#include "../src/project.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void file_write(const char *path, const char *text) {
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite(text, 1, strlen(text), f) == strlen(text));
    assert(!fclose(f));
}

static void make_exec(const char *path, const char *body) {
    file_write(path, body);
    assert(chmod(path, 0755) == 0);
}

/* 读回假工具日志，一行一个 argv 元素 */
static int read_args(const char *path, char lines[][384]) {
    FILE *f = fopen(path, "rb");
    int n = 0;
    char buf[4096];
    while (n < 64 && f && fgets(buf, sizeof buf, f)) {
        size_t l = strlen(buf);
        if (l && buf[l - 1] == '\n') buf[--l] = 0;
        snprintf(lines[n], 384, "%s", buf);
        n++;
    }
    if (f) fclose(f);
    return n;
}

static int idx_of(char lines[][384], int n, const char *tok) {
    for (int i = 0; i < n; i++)
        if (!strcmp(lines[i], tok)) return i;
    return -1;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];
    char fake_cc[FC_PATH_CAP], log[FC_PATH_CAP], cfg_log[FC_PATH_CAP],
         build_log[FC_PATH_CAP], proj[FC_PATH_CAP], src[FC_PATH_CAP],
         body[FC_PATH_CAP * 2], binary[FC_PATH_CAP];
    snprintf(fake_cc, sizeof fake_cc, "%s/fake-cc.sh", dir);
    snprintf(log, sizeof log, "%s/cc-args.txt", dir);
    snprintf(cfg_log, sizeof cfg_log, "%s/cmake-args.txt", dir);
    snprintf(build_log, sizeof build_log, "%s/cmake-build-args.txt", dir);
    snprintf(proj, sizeof proj, "%s/proj", dir);
    assert(mkdir(proj, 0755) == 0);

    snprintf(body, sizeof body,
             "#!/bin/sh\nprintf '%%s\\n' \"$0\" \"$@\" > \"%s\"\nexit 0\n", log);
    make_exec(fake_cc, body);
    snprintf(body, sizeof body,
             "#!/bin/sh\ncase \"$1\" in\n"
             "  --build) printf '%%s\\n' \"$0\" \"$@\" > \"%s\" ;;\n"
             "  *) printf '%%s\\n' \"$0\" \"$@\" > \"%s\" ;;\n"
             "esac\nexit 0\n", build_log, cfg_log);
    char fake_cmake[FC_PATH_CAP];
    snprintf(fake_cmake, sizeof fake_cmake, "%s/fake-cmake.sh", dir);
    make_exec(fake_cmake, body);
    unlink(log);
    unlink(cfg_log);
    unlink(build_log);

    /* ---- fc_flags_have_opt：任何 -O 前缀开关都算用户已选优化档 ---- */
    assert(!fc_flags_have_opt(NULL) && !fc_flags_have_opt(""));
    assert(!fc_flags_have_opt("-Wall -Wextra") && !fc_flags_have_opt("foo-O2"));
    assert(fc_flags_have_opt("-O") && fc_flags_have_opt("-O2"));
    assert(fc_flags_have_opt("-Wall -Og") && fc_flags_have_opt("-O0 -g"));
    assert(fc_flags_have_opt("-Os"));

    /* ---- 单文件：C 与 C++ 各走一遍，附加 flags 按语言取 ---- */
    for (int lang = 0; lang < 2; lang++) {
        fc_document d;
        fc_execution e;
        fc_new(&d, lang == 0 ? FC_C : FC_CPP);
        snprintf(src, sizeof src, "%s/t%d.%s", dir, lang,
                 lang == 0 ? "c" : "cpp");
        assert(fc_save(&d, src) == FC_OK);

        fc_build_config cfg = {0};
        char lines[64][384];
        int n;

        /* 调试档、无用户 flags：-g 与 -O0 都在，且紧跟 -std 之后 */
        cfg.debug = 1;
        unlink(log);
        assert(fc_compile(&d, fake_cc, fake_cc, &cfg, &e) == FC_OK);
        assert(e.debug == 1);
        n = read_args(log, lines);
        assert(n >= 7);
        assert(!strcmp(lines[1], lang == 0 ? "-std=c11" : "-std=c++17"));
        assert(!strcmp(lines[2], "-g") && !strcmp(lines[3], "-O0"));
        assert(!strcmp(lines[4], "-o"));
        assert(idx_of(lines, n, "-O0") > 0 && idx_of(lines, n, "-g") > 0);

        /* 调试档、用户自带 -O2：保证 -g，绝不重复追加 -O0；用户 flags 在 -g 前 */
        cfg.extra_cflags = cfg.extra_cxxflags = "-Wall -O2";
        unlink(log);
        assert(fc_compile(&d, fake_cc, fake_cc, &cfg, &e) == FC_OK);
        n = read_args(log, lines);
        assert(idx_of(lines, n, "-g") > 0);
        assert(idx_of(lines, n, "-O0") < 0);
        assert(idx_of(lines, n, "-Wall") < idx_of(lines, n, "-g"));
        assert(idx_of(lines, n, "-O2") < idx_of(lines, n, "-g"));

        /* 语言分轴：C++ 文档只看 extra_cxxflags */
        cfg.extra_cflags = "-O2";
        cfg.extra_cxxflags = "-Os";
        unlink(log);
        assert(fc_compile(&d, fake_cc, fake_cc, &cfg, &e) == FC_OK);
        n = read_args(log, lines);
        if (lang == 0) { /* C：extra_cflags=-O2 → 已有优化，不再补 -O0 */
            assert(idx_of(lines, n, "-O2") > 0 && idx_of(lines, n, "-O0") < 0);
        } else { /* C++：extra_cxxflags=-Os → 同样不补 */
            assert(idx_of(lines, n, "-Os") > 0 && idx_of(lines, n, "-O0") < 0);
        }
        assert(idx_of(lines, n, "-g") > 0);

        /* 默认档：与既有基线逐 token 一致（零回归口径），血统=0 */
        cfg.debug = 0;
        cfg.extra_cflags = cfg.extra_cxxflags = "-Wall";
        cfg.link_libs = "-lm";
        unlink(log);
        assert(fc_compile(&d, fake_cc, fake_cc, &cfg, &e) == FC_OK);
        n = read_args(log, lines);
        snprintf(binary, sizeof binary, "%s%cprogram", e.build_dir,
                 fc_path_sep());
        assert(n == 7);
        assert(!strcmp(lines[0], fake_cc));
        assert(!strcmp(lines[1], lang == 0 ? "-std=c11" : "-std=c++17"));
        assert(!strcmp(lines[2], "-Wall") && !strcmp(lines[3], "-o"));
        assert(!strcmp(lines[4], binary) && !strcmp(lines[5], src));
        assert(!strcmp(lines[6], "-lm"));
        assert(idx_of(lines, n, "-g") < 0 && idx_of(lines, n, "-O0") < 0);
        assert(e.debug == 0);
    }

    /* ---- 项目：CMake configure 每档显式传 CMAKE_BUILD_TYPE ---- */
    fc_project_execution pe;
    fc_build_config pcfg = {0};
    char lines[64][384];
    int n;

    /* 无 cfg（默认档）：空值清缓存，无 FLAGS_DEBUG */
    assert(fc_project_build(proj, fake_cmake, NULL, NULL, NULL, NULL, NULL,
                            &pe, 10000) == FC_OK);
    assert(pe.debug == 0);
    n = read_args(cfg_log, lines);
    assert(idx_of(lines, n, "-DCMAKE_BUILD_TYPE=") > 0);
    assert(idx_of(lines, n, "-DCMAKE_BUILD_TYPE=Debug") < 0);
    for (int i = 0; i < n; i++)
        assert(!strstr(lines[i], "FLAGS_DEBUG"));
    n = read_args(build_log, lines);
    assert(n == 4 && !strcmp(lines[1], "--build"));

    /* 调试档、无用户 -O：Debug + "-g -O0" 双语言覆写 */
    pcfg.debug = 1;
    assert(fc_project_build(proj, fake_cmake, NULL, NULL, NULL, NULL, &pcfg,
                            &pe, 10000) == FC_OK);
    assert(pe.debug == 1);
    n = read_args(cfg_log, lines);
    assert(idx_of(lines, n, "-DCMAKE_BUILD_TYPE=Debug") > 0);
    assert(idx_of(lines, n, "-DCMAKE_C_FLAGS_DEBUG=\"-g -O0\"") > 0);
    assert(idx_of(lines, n, "-DCMAKE_CXX_FLAGS_DEBUG=\"-g -O0\"") > 0);

    /* 调试档、用户 C 侧自带 -O1：只保 -g；C++ 侧仍补 -O0 */
    pcfg.extra_cflags = "-O1";
    assert(fc_project_build(proj, fake_cmake, NULL, NULL, NULL, NULL, &pcfg,
                            &pe, 10000) == FC_OK);
    n = read_args(cfg_log, lines);
    assert(idx_of(lines, n, "-DCMAKE_C_FLAGS_DEBUG=\"-g\"") > 0);
    assert(idx_of(lines, n, "-DCMAKE_CXX_FLAGS_DEBUG=\"-g -O0\"") > 0);

    /* 默认档回落：空值 BuildType，既有 CFLAGS 拼参原样保留（基线） */
    pcfg.debug = 0;
    pcfg.extra_cflags = "-Wall";
    assert(fc_project_build(proj, fake_cmake, NULL, NULL, NULL, NULL, &pcfg,
                            &pe, 10000) == FC_OK);
    assert(pe.debug == 0);
    n = read_args(cfg_log, lines);
    assert(idx_of(lines, n, "-DCMAKE_BUILD_TYPE=") > 0);
    assert(idx_of(lines, n, "-DCMAKE_C_FLAGS=\"-Wall\"") > 0);
    assert(idx_of(lines, n, "-DCMAKE_BUILD_TYPE=Debug") < 0);

    /* ---- 0116（批次 C1）：引号 flags／链接库显式拒绝，不再静默跳过 ---- */
    pcfg.extra_cflags = "-DFOO=\"bar\"";
    assert(fc_project_build(proj, fake_cmake, NULL, NULL, NULL, NULL, &pcfg,
                            &pe, 10000) == FC_INVALID);
    assert(pe.result == FC_INVALID);
    assert(pe.configure_exit == -1); /* configure 从未运行 */
    assert(strstr(pe.output, "引号") != NULL);
    pcfg.extra_cflags = NULL;
    pcfg.link_libs = "-lm \"weird\"";
    assert(fc_project_build(proj, fake_cmake, NULL, NULL, NULL, NULL, &pcfg,
                            &pe, 10000) == FC_INVALID);
    assert(strstr(pe.output, "引号") != NULL);
    assert(pe.configure_exit == -1);
    pcfg.link_libs = NULL;

    /* 单文件侧：C 文档的 extra_cflags／link_libs 各测一次；消息落 build_output，
       编译器（假 cc 日志）不应出现新调用。 */
    {
        fc_document qd;
        fc_execution qe;
        fc_new(&qd, FC_C);
        char qsrc[FC_PATH_CAP];
        snprintf(qsrc, sizeof qsrc, "%s/quote.c", dir);
        assert(fc_save(&qd, qsrc) == FC_OK);
        fc_build_config qc = {0};
        /* extra_cflags 含引号：拒绝且说明落 build_output */
        qc.extra_cflags = "-DFOO=\"bar\"";
        unlink(log);
        assert(fc_compile(&qd, fake_cc, fake_cc, &qc, &qe) == FC_INVALID);
        assert(strstr(qe.build_output, "引号") != NULL);
        assert(qe.compile_exit == -1);
        assert(read_args(log, lines) == 0); /* 假 cc 从未被调用 */
        /* extra_cflags 干净但 link_libs 含引号：同样拒绝 */
        qc.extra_cflags = "-Wall";
        qc.link_libs = "-lm \"x\"";
        unlink(log);
        assert(fc_compile(&qd, fake_cc, fake_cc, &qc, &qe) == FC_INVALID);
        assert(strstr(qe.build_output, "引号") != NULL);
        assert(read_args(log, lines) == 0);
        /* 无引号照常放行（基线仍在） */
        qc.link_libs = NULL;
        unlink(log);
        assert(fc_compile(&qd, fake_cc, fake_cc, &qc, &qe) == FC_OK);
        assert(read_args(log, lines) > 0);
    }

    /* ---- 0117（批次 D1）：扩展名大小写不敏感归位。机房 Windows 常见
       大写 .C/.CPP 混存；.C 不走 gcc 的“大写即 C++”变体传统，全部按
       对应语言归位；无扩展与未知扩展仍归 FC_TEXT。 ---- */
    assert(fc_lang_of("dir/t.c") == FC_C && fc_lang_of("dir/t.C") == FC_C);
    assert(fc_lang_of("dir/t.CPP") == FC_CPP && fc_lang_of("dir/t.Cc") == FC_CPP);
    assert(fc_lang_of("dir/t.Cxx") == FC_CPP);
    assert(fc_lang_of("dir/t.H") == FC_HEADER && fc_lang_of("dir/t.Hpp") == FC_HEADER);
    assert(fc_lang_of("dir/t.Md") == FC_MD && fc_lang_of("dir/t.MARKDOWN") == FC_MD);
    assert(fc_lang_of("dir/noext") == FC_TEXT);
    assert(fc_lang_of("dir/t.swift") == FC_TEXT);
    assert(fc_lang_of("dir/.C") == FC_C && "dotfile .C still maps by extension");

    printf("build_flags_test: all assertions passed\n");
    return 0;
}
