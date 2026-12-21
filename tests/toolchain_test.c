#include "../src/toolchain.h"
#include <assert.h>
#include <stdio.h>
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
    puts("PASS: toolchain detection finds verified suites and cmake, rescans cleanly");
    return 0;
}
