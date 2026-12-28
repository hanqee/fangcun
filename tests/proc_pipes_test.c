/* 0081 传输原语 headless 回归（macOS 运行；Windows 仅随主工程编译）：
   1) stdout/stderr 分流、退出码与 tool-missing 语义；
   2) stdin 写入回读（cat 往返）、close_stdin 后子进程自然退出；
   3) kill 立即终止挂起进程；4) env 注入到达子进程。
   编译：clang -std=c99 -O2 -Wall -Wextra -Isrc tests/proc_pipes_test.c \
     build/{process,log,toolchain,single_file,cJSON}.o \
     -o build/proc_pipes_test -liconv -pthread
   运行：build/proc_pipes_test */
#include "../src/process.h"
#include "../src/single_file.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void nap(void) {
    struct timespec ts = { 0, 5 * 1000 * 1000 };
    nanosleep(&ts, NULL);
}

/* Read both streams until the process exits or 5s pass; returns exit code. */
static int drain(fc_proc *p, char *dst, size_t cap, char *err, size_t ecap) {
    int code = -999;
    for (int i = 0; i < 1000; i++) {
        char chunk[1024];
        size_t n = fc_proc_read(p, 0, chunk, sizeof chunk);
        if (n && strlen(dst) + n < cap) { strcat(dst, chunk); }
        n = fc_proc_read(p, 1, chunk, sizeof chunk);
        if (n && strlen(err) + n < ecap) { strcat(err, chunk); }
        if (fc_proc_poll(p, &code)) break;
        nap();
    }
    return code;
}

int main(void) {
    char out[4096], errb[4096];
    fc_proc *p = NULL;
    int missing = 0, code = 0;

    /* 1. 分流与退出码 */
    assert(fc_proc_spawn("/bin/sh",
                         (char *[]){ "/bin/sh", "-c", "echo OUT; echo ERR 1>&2; exit 7", NULL },
                         NULL, NULL, &missing, &p) == FC_OK);
    assert(p && !missing);
    out[0] = errb[0] = 0;
    code = drain(p, out, sizeof out, errb, sizeof errb);
    assert(code == 7);
    assert(strstr(out, "OUT") && !strstr(out, "ERR"));
    assert(strstr(errb, "ERR") && !strstr(errb, "OUT"));
    fc_proc_free(p); p = NULL;

    /* 2. stdin 往返 + close_stdin 自然收尾 */
    assert(fc_proc_spawn("/bin/cat", (char *[]){ "/bin/cat", NULL },
                         NULL, NULL, &missing, &p) == FC_OK);
    assert(p);
    assert(fc_proc_write(p, "hello pipes\n", 12) == 12);
    char got[256];
    got[0] = 0;
    for (int i = 0; i < 1000 && !strstr(got, "hello pipes\n"); i++) {
        char chunk[128];
        size_t n = fc_proc_read(p, 0, chunk, sizeof chunk);
        if (n && strlen(got) + n < sizeof got) strcat(got, chunk);
        if (!n) nap();
    }
    assert(strstr(got, "hello pipes\n"));
    fc_proc_close_stdin(p);
    out[0] = errb[0] = 0;
    assert(drain(p, out, sizeof out, errb, sizeof errb) == 0); /* cat 见 EOF 正常退出 */
    assert(fc_proc_write(p, "x", 1) == -1); /* 关闭后写入即失败 */
    fc_proc_free(p); p = NULL;

    /* 3. kill 终止挂起进程 */
    assert(fc_proc_spawn("/bin/sleep", (char *[]){ "/bin/sleep", "30", NULL },
                         NULL, NULL, &missing, &p) == FC_OK);
    assert(fc_proc_poll(p, &code) == 0); /* 仍在运行 */
    fc_proc_kill(p);
    assert(fc_proc_poll(p, &code) == 1);
#ifdef _WIN32
    (void)code;
#else
    assert(code == 128 + 9); /* SIGKILL */
#endif
    fc_proc_free(p); p = NULL;

    /* 4. env 注入 */
    assert(fc_proc_spawn("/bin/sh", (char *[]){ "/bin/sh", "-c", "echo [$FC_PIPE_T]", NULL },
                         NULL, "FC_PIPE_T=injected", &missing, &p) == FC_OK);
    out[0] = errb[0] = 0;
    drain(p, out, sizeof out, errb, sizeof errb);
    assert(strstr(out, "[injected]"));
    fc_proc_free(p); p = NULL;

    /* 5. tool-missing 语义（Windows 预探测 / POSIX 退出码 127） */
    missing = 0;
    assert(fc_proc_spawn("fc-definitely-not-a-tool-xyz",
                         (char *[]){ "fc-definitely-not-a-tool-xyz", NULL },
                         NULL, NULL, &missing, &p) == FC_OK);
#ifdef _WIN32
    assert(missing && !p);
    (void)code;
#else
    assert(!missing && p);
    out[0] = errb[0] = 0;
    assert(drain(p, out, sizeof out, errb, sizeof errb) == 127);
    fc_proc_free(p); p = NULL;
#endif

    puts("PASS: pipe separation, exit codes, stdin roundtrip/close, kill, env, tool-missing");
    return 0;
}
