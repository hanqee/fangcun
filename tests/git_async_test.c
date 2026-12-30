/* 0113 切②：fc_git_op 作业族行为测试——假 git 脚本驱动四态：
   推送进度解析＋\r 压缩、提交成功输出回投、拉取/推送失败摘要行、取消。 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "../src/git.h"
#include "../src/single_file.h"

static char fake_git[FC_PATH_CAP], d_ok[FC_PATH_CAP], d_fail[FC_PATH_CAP], d_cancel[FC_PATH_CAP];

static int write_file(const char *path, const char *body) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fputs(body, f);
    fclose(f);
    return 1;
}

static void setup(const char *root) {
    char bin_dir[FC_PATH_CAP];
    snprintf(bin_dir, sizeof bin_dir, "%s/bin", root);
    mkdir(bin_dir, 0755);
    snprintf(fake_git, sizeof fake_git, "%s/bin/git", root);
    snprintf(d_ok, sizeof d_ok, "%s/ws-ok", root);
    snprintf(d_fail, sizeof d_fail, "%s/ws-fail", root);
    snprintf(d_cancel, sizeof d_cancel, "%s/ws-cancel", root);
    mkdir(d_ok, 0755); mkdir(d_fail, 0755); mkdir(d_cancel, 0755);
    write_file(fake_git, "#!/bin/sh\n"
        "case \"$1\" in\n"
        "commit)\n"
        "  echo '[main abc123] test message'\n"
        "  echo ' 1 file changed, 2 insertions(+)'\n"
        "  exit 0 ;;\n"
        "push)\n"
        "  if [ -f .fail ]; then\n"
        "    echo 'remote: rejected' >&2\n"
        "    echo \"fatal: failed to push some refs to 'fake:project.git'\" >&2\n"
        "    exit 1\n"
        "  fi\n"
        "  printf '\\rWriting objects:  42%% (420/1000), 1.2 MiB | 1 MiB/s\\r' >&2\n"
        "  sleep 1\n"
        "  printf '\\rResolving deltas: 100%% (1000/1000)\\r' >&2\n"
        "  sleep 1\n"
        "  printf 'To fake:project.git\\n   main -> main\\n'\n"
        "  exit 0 ;;\n"
        "pull)\n"
        "  if [ -f .sleep ]; then sleep 30; exit 0; fi\n"
        "  if [ -f .fail ]; then\n"
        "    printf 'fatal: not a git repository\\n' >&2\n"
        "    exit 128\n"
        "  fi\n"
        "  printf 'Already up to date.\\n'\n"
        "  exit 0 ;;\n"
        "esac\n"
        "exit 64\n");
    chmod(fake_git, 0755);
    char flag[FC_PATH_CAP];
    snprintf(flag, sizeof flag, "%s/.fail", d_fail); write_file(flag, "1");
    snprintf(flag, sizeof flag, "%s/.sleep", d_cancel); write_file(flag, "1");
}

#define CHECK(cond, ...) do { \
    if (!(cond)) { fprintf(stderr, "FAILED %s:%d: ", __FILE__, __LINE__); \
                   fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); exit(1); } \
} while (0)

static int drain(fc_git_op_job *j, int *saw42, int *saw100, int timeout_ms) {
    /* 轮询到终态；返回 done 值，运行期记录观测到的百分比。 */
    int waited = 0;
    for (;;) {
        int pct = 0, code = -5;
        char phase[128] = "", output[FC_OUTPUT_CAP] = "", err[512] = "";
        int st = fc_git_op_poll(j, &pct, phase, sizeof phase, &code,
                                output, sizeof output, err, sizeof err);
        if (st) return st;
        if (saw42 && pct == 42) *saw42 = 1;
        if (saw100 && pct == 100) *saw100 = 1;
        if ((waited += 50) > timeout_ms) return -1;
        usleep(50000);
    }
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <tmpdir>\n", argv[0]); return 1; }
    setup(argv[1]);

    /* ① 推送：进度解析＋\r 压缩＋输出回投 */
    {
        fc_git_op_job *j = fc_git_op_start(fake_git, d_ok, FC_GIT_OP_PUSH, NULL);
        CHECK(j, "push start returned NULL");
        int saw42 = 0, saw100 = 0;
        int st = drain(j, &saw42, &saw100, 8000);
        if (st != 1) {
            int dp, dc; char dph[128] = "", dout[FC_OUTPUT_CAP] = "", derr[512] = "";
            fc_git_op_poll(j, &dp, dph, sizeof dph, &dc, dout, sizeof dout, derr, sizeof derr);
            CHECK(st == 1, "push failed: code=%d err=\"%s\" output=\"%s\" phase=\"%s\"", dc, derr, dout, dph);
        }
        CHECK(st == 1, "push expected done=1, got %d", st);
        CHECK(saw42, "never observed 42%% while running");
        CHECK(saw100, "never observed 100%% while running");
        int pct = -1, code = -5;
        char phase[128] = "", output[FC_OUTPUT_CAP] = "", err[512] = "";
        st = fc_git_op_poll(j, &pct, phase, sizeof phase, &code,
                            output, sizeof output, err, sizeof err);
        CHECK(st == 1 && code == 0, "push exit code: %d (st=%d)", code, st);
        CHECK(strstr(phase, "Resolving") != NULL, "final phase=\"%s\"", phase);
        CHECK(strstr(output, "main -> main") != NULL, "output missing 'main -> main': \"%s\"", output);
        CHECK(!strchr(output, '\r'), "output still carries CR: \"%s\"", output);
        CHECK(!strstr(output, "42%"), "progress line leaked uncompacted: \"%s\"", output);
        CHECK(!strstr(output, "Writing objects"), "progress label leaked: \"%s\"", output);
        fc_git_op_free(j);
    }

    /* ② 提交：成功＋输出（含消息）回投，无进度语义 */
    {
        fc_git_op_job *j = fc_git_op_start(fake_git, d_ok, FC_GIT_OP_COMMIT, "test message");
        CHECK(j, "commit start returned NULL");
        int st = drain(j, NULL, NULL, 5000);
        CHECK(st == 1, "commit expected done=1, got %d", st);
        int pct = -1, code = -5;
        char phase[128] = "", output[FC_OUTPUT_CAP] = "", err[512] = "";
        st = fc_git_op_poll(j, &pct, phase, sizeof phase, &code,
                            output, sizeof output, err, sizeof err);
        CHECK(st == 1 && code == 0, "commit exit code: %d", code);
        CHECK(strstr(output, "1 file changed") != NULL, "commit output: \"%s\"", output);
        CHECK(strstr(output, "test message") != NULL, "commit echo missing message: \"%s\"", output);
        CHECK(pct == 0 && !phase[0], "commit has no progress semantics (pct=%d phase=%s)", pct, phase);
        fc_git_op_free(j);
    }

    /* ③ pull 失败（非零退出）：摘要行＝末条非空行（fatal 行而非 remote 行） */
    {
        fc_git_op_job *j = fc_git_op_start(fake_git, d_fail, FC_GIT_OP_PULL, NULL);
        CHECK(j, "pull-fail start returned NULL");
        int st = drain(j, NULL, NULL, 5000);
        CHECK(st == 2, "pull-fail expected done=2, got %d", st);
        int pct, code = -5;
        char phase[128], output[FC_OUTPUT_CAP], err[512] = "";
        st = fc_git_op_poll(j, &pct, phase, sizeof phase, &code,
                            output, sizeof output, err, sizeof err);
        CHECK(code == 128, "pull exit code %d", code);
        CHECK(strstr(output, "fatal: not a git repository") != NULL, "pull output: \"%s\"", output);
        CHECK(strstr(err, "fatal: not a git repository") != NULL, "pull err line: \"%s\"", err);
        fc_git_op_free(j);
    }

    /* ④ push 失败双行：err 收“fatal:”行而非“remote:”行 */
    {
        fc_git_op_job *j = fc_git_op_start(fake_git, d_fail, FC_GIT_OP_PUSH, NULL);
        CHECK(j, "push-fail start returned NULL");
        int st = drain(j, NULL, NULL, 5000);
        CHECK(st == 2, "push-fail expected done=2, got %d", st);
        int pct, code;
        char phase[128], output[FC_OUTPUT_CAP], err[512] = "";
        fc_git_op_poll(j, &pct, phase, sizeof phase, &code, output, sizeof output, err, sizeof err);
        CHECK(strstr(err, "failed to push some refs") != NULL, "push err line: \"%s\"", err);
        CHECK(!strstr(err, "remote:"), "err picked wrong line: \"%s\"", err);
        CHECK(strstr(output, "remote: rejected") != NULL, "push output: \"%s\"", output);
        fc_git_op_free(j);
    }

    /* ⑤ 取消：sleep 30s 的假 pull，取消后 ≤3s 到终态 */
    {
        fc_git_op_job *j = fc_git_op_start(fake_git, d_cancel, FC_GIT_OP_PULL, NULL);
        CHECK(j, "cancel start returned NULL");
        usleep(200000);
        int pct; char phase[128], output[FC_OUTPUT_CAP], err[512];
        int st = fc_git_op_poll(j, &pct, phase, sizeof phase, NULL, output, sizeof output, err, sizeof err);
        CHECK(st == 0, "expected running right after start (st=%d)", st);
        fc_git_op_cancel(j);
        st = drain(j, NULL, NULL, 3000);
        CHECK(st == 3, "cancel expected done=3, got %d", st);
        fc_git_op_free(j);
    }

    /* ⑥ 入口防御：空参 NULL；空指针 cancel/free 不崩 */
    {
        CHECK(fc_git_op_start(NULL, d_ok, FC_GIT_OP_PUSH, NULL) == NULL, "NULL git accepted");
        CHECK(fc_git_op_start(fake_git, NULL, FC_GIT_OP_PUSH, NULL) == NULL, "NULL dir accepted");
        CHECK(fc_git_op_start(fake_git, d_ok, FC_GIT_OP_COMMIT, "") == NULL, "empty msg accepted");
        fc_git_op_cancel(NULL);
        fc_git_op_free(NULL);
    }

    printf("PASS git_async_test\n");
    return 0;
}
