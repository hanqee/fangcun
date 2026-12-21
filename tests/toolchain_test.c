#include "../src/toolchain.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int main(void) {
    /* Task 0023 acceptance: this machine has clang and cmake installed, so a
       fresh scan must return non-empty, verified results. */
    fc_toolchains scan;
    fc_toolchain_detect(&scan);
    assert(scan.count >= 1);
    for (int i = 0; i < scan.count; i++) {
        const fc_suite *s = &scan.suites[i];
        assert(s->cc[0] && s->version[0]);
        assert(!strcmp(s->family, "GCC") || !strcmp(s->family, "Clang"));
        struct stat st;
        assert(!stat(s->cc, &st) && S_ISREG(st.st_mode));
        if (s->cxx[0]) {
            struct stat cs;
            assert(!stat(s->cxx, &cs) && S_ISREG(cs.st_mode));
        }
        /* The banner decides the family: an Apple gcc shim reports Clang. */
        if (strstr(s->version, "Apple clang")) assert(!strcmp(s->family, "Clang"));
    }
    assert(strchr(scan.suites[0].cc, '/'));
    assert(scan.cmake[0] && scan.cmake_version[0]);
    /* Rescanning replaces the results instead of appending. */
    fc_toolchains again;
    fc_toolchain_detect(&again);
    assert(again.count == scan.count);
    assert(!strcmp(again.suites[0].cc, scan.suites[0].cc));
    assert(!strcmp(again.cmake, scan.cmake));
    /* Extra roots: a toolchain that is not on PATH (an unpacked llvm-mingw, any
       machine) is still found through its root — the root itself, its bin/ and
       each direct subdirectory's bin/. Set FC_TOOLCHAIN_TEST_ROOT to one. */
    const char *root = getenv("FC_TOOLCHAIN_TEST_ROOT");
    if (root && *root) {
        const char *roots[] = { root };
        fc_toolchains cross;
        fc_toolchain_detect_ex(&cross, roots, 1);
        int under_root = 0, distinct_targets = 0;
        for (int i = 0; i < cross.count; i++) {
            const fc_suite *s = &cross.suites[i];
            if (strncmp(s->cc, root, strlen(root))) continue;
            under_root++;
            assert(s->family[0] && s->version[0]);
            int seen = 0;
            for (int j = 0; j < i; j++)
                if (!strcmp(cross.suites[j].target, s->target)) { seen = 1; break; }
            if (!seen) distinct_targets++;
            printf("extra-root suite: %s | %s | %s\n", s->family, s->target, s->cc);
        }
        assert(under_root >= 1);          /* the root's compilers are on the list */
        assert(distinct_targets >= 1);    /* per-target dedup leaves >= 1 target */
        printf("PASS: extra root %s contributed %d suite(s), %d distinct target(s)\n",
               root, under_root, distinct_targets);
    } else puts("SKIP: FC_TOOLCHAIN_TEST_ROOT not set (extra-root scan untested)");
    puts("PASS: toolchain detection finds verified suites and cmake, rescans cleanly");
    return 0;
}
