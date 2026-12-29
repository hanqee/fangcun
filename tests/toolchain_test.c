#include "../src/toolchain.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#endif

int main(void) {
    /* Task 0023 acceptance: this machine has clang and cmake installed, so a
       fresh scan must return non-empty, verified results. */
    fc_toolchains scan;
    fc_toolchain_detect(&scan);
    assert(scan.count >= 1);
    for (int i = 0; i < scan.count; i++) {
        const fc_kit *s = &scan.kits[i];
        assert(s->cc[0] && s->version[0]);
        assert(!strcmp(s->family, "GCC") || !strcmp(s->family, "Clang"));
        struct stat st;
        assert(!stat(s->cc, &st) && S_ISREG(st.st_mode));
        if (s->cxx[0]) {
            struct stat cs;
            assert(!stat(s->cxx, &cs) && S_ISREG(cs.st_mode));
        }
        if (s->make[0]) {
            struct stat ms;
            assert(!stat(s->make, &ms) && S_ISREG(ms.st_mode));
        }
        /* The banner decides the family: an Apple gcc shim reports Clang. */
        if (strstr(s->version, "Apple clang")) assert(!strcmp(s->family, "Clang"));
    }
    assert(strchr(scan.kits[0].cc, '/'));
    assert(scan.kits[0].make[0]); /* this machine has make beside its default cc */
    assert(scan.cmake[0] && scan.cmake_version[0]);
    /* Rescanning replaces the results instead of appending. */
    fc_toolchains again;
    fc_toolchain_detect(&again);
    assert(again.count == scan.count);
    assert(!strcmp(again.kits[0].cc, scan.kits[0].cc));
    assert(!strcmp(again.kits[0].id, scan.kits[0].id)); /* kit id 跨扫描稳定 */
    assert(!strcmp(again.cmake, scan.cmake));
    /* Extra roots: a toolchain that is not on PATH (an unpacked llvm-mingw, any
       machine) is still found through its root — the root itself, its bin/ and
       each direct subdirectory's bin/. Set FC_TOOLCHAIN_TEST_ROOT to one. */
    const char *root = getenv("FC_TOOLCHAIN_TEST_ROOT");
    if (root && *root) {
        const fc_scan_root roots[] = { { root, FC_KIT_PINNED } };
        fc_toolchains cross;
        fc_toolchain_scan(&cross, roots, 1);
        int under_root = 0, distinct_targets = 0;
        for (int i = 0; i < cross.count; i++) {
            const fc_kit *s = &cross.kits[i];
            if (strncmp(s->cc, root, strlen(root))) continue;
            under_root++;
            assert(s->family[0] && s->version[0]);
            int seen = 0;
            for (int j = 0; j < i; j++)
                if (!strcmp(cross.kits[j].target, s->target)) { seen = 1; break; }
            if (!seen) distinct_targets++;
            printf("extra-root suite: %s | %s | %s\n", s->family, s->target, s->cc);
        }
        assert(under_root >= 1);          /* the root's compilers are on the list */
        assert(distinct_targets >= 1);    /* per-target dedup leaves >= 1 target */
        printf("PASS: extra root %s contributed %d suite(s), %d distinct target(s)\n",
               root, under_root, distinct_targets);
    } else puts("SKIP: FC_TOOLCHAIN_TEST_ROOT not set (extra-root scan untested)");
#ifndef _WIN32
    /* Bundled convention: the directory next to the running executable resolves
       as <exe dir>/compilers, and a toolchain placed in an extra root is
       reported ahead of anything already on PATH or in the common locations. */
    {
        /* kit 选择器纯逻辑：显式 id 命中 / 空 id 回退首套 / 失效 id 返回 NULL。 */
        fc_kit sel[2];
        memset(sel, 0, sizeof sel);
        snprintf(sel[0].id, sizeof sel[0].id, "%s", "GCC|a|1");
        snprintf(sel[1].id, sizeof sel[1].id, "%s", "Clang|b|2");
        snprintf(sel[1].cc, sizeof sel[1].cc, "%s", "/opt/x/clang");
        assert(fc_kits_select(sel, 2, "Clang|b|2") == &sel[1]);
        assert(fc_kits_select(sel, 2, "") == &sel[0]);
        assert(fc_kits_select(sel, 2, "gone") == NULL);
        assert(fc_kits_select(sel, 0, "") == NULL);
        assert(fc_kit_find_by_cc(sel, 2, "/opt/x/clang") == &sel[1]);
        assert(fc_kit_find_by_cc(sel, 2, "/nope") == NULL);
        puts("PASS: kit selector and cc matcher");

        char bundled[FC_PATH_CAP];
        assert(fc_toolchain_bundled_root(bundled, sizeof bundled));
        const char *slash = strrchr(bundled, '/');
        assert(slash && !strcmp(slash + 1, "compilers"));
        char root[FC_PATH_CAP], bin[FC_PATH_CAP], cc[FC_PATH_CAP], mk[FC_PATH_CAP];
        snprintf(root, sizeof root, "%s/compilers-test-%d", P_tmpdir, (int)getpid());
        snprintf(bin, sizeof bin, "%s/bin", root);
        snprintf(cc, sizeof cc, "%s/gcc", bin);
        snprintf(mk, sizeof mk, "%s/make", bin);
        if (mkdir(root, 0755) && errno != EEXIST) assert(0);
        if (mkdir(bin, 0755) && errno != EEXIST) assert(0);
        FILE *f = fopen(cc, "w");
        assert(f);
        fputs("#!/bin/sh\n"
              "echo 'clang version 99.0.0-fake (fake-toolchain)'\n"
              "printf 'Target: x86_64-pc-linux-gnu-fake\\n'\n", f);
        fclose(f);
        assert(!chmod(cc, 0755));
        f = fopen(mk, "w");
        assert(f);
        fputs("#!/bin/sh\necho fake-make\n", f);
        fclose(f);
        assert(!chmod(mk, 0755));
        char nj[FC_PATH_CAP], gd[FC_PATH_CAP];
        snprintf(nj, sizeof nj, "%s/ninja", bin);
        snprintf(gd, sizeof gd, "%s/gdb", bin);
        f = fopen(nj, "w");
        assert(f);
        fputs("#!/bin/sh\necho ninja 1.12\n", f);
        fclose(f);
        assert(!chmod(nj, 0755));
        f = fopen(gd, "w");
        assert(f);
        fputs("#!/bin/sh\necho gdb 15.2\n", f);
        fclose(f);
        assert(!chmod(gd, 0755));
        const char *saved = getenv("PATH");
        setenv("PATH", "", 1);
        const fc_scan_root roots[] = { { root, FC_KIT_PINNED } };
        fc_toolchains prio, prio_again;
        fc_toolchain_scan(&prio, roots, 1);
        setenv("PATH", saved ? saved : "", 1);
        assert(prio.count >= 1);
        assert(!strncmp(prio.kits[0].cc, root, strlen(root)));
        assert(!strcmp(prio.kits[0].family, "Clang"));
        assert(!strncmp(prio.kits[0].make, root, strlen(root))); /* make beside the cc */
        /* R3: ninja/gdb beside the cc are kit slots feeding 能力位。 */
        assert(prio.kits[0].ninja[0] && prio.kits[0].gdb[0]);
        assert((prio.kits[0].has & (FC_KIT_NINJA | FC_KIT_GDB | FC_KIT_CC | FC_KIT_MAKE)) ==
               (FC_KIT_NINJA | FC_KIT_GDB | FC_KIT_CC | FC_KIT_MAKE));
        /* root/origin/abi/id：bin 目录归位到 root，钉住来源，fake Target 报 64 位。 */
        assert(!strncmp(prio.kits[0].root, root, strlen(root)));
        assert(prio.kits[0].origin == FC_KIT_PINNED);
        assert(prio.kits[0].abi == 64);
        assert(prio.kits[0].probe_state == FC_KIT_PROBE_OK);
        assert(prio.kits[0].id[0]);
        setenv("PATH", "", 1);
        fc_toolchain_scan(&prio_again, roots, 1);
        setenv("PATH", saved ? saved : "", 1);
        assert(!strcmp(prio_again.kits[0].id, prio.kits[0].id)); /* id 跨扫描稳定 */
        printf("PASS: extra root beats PATH and common locations: %s\n", prio.kits[0].cc);
        remove(cc);
        remove(mk);
        remove(nj);
        remove(gd);
        rmdir(bin);
        rmdir(root);
    }
#endif
    puts("PASS: toolchain detection finds verified kits and cmake, rescans cleanly");
    return 0;
}
