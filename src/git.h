#ifndef FANGCUN_GIT_H
#define FANGCUN_GIT_H

#include "single_file.h"
#include <stdbool.h>

#define FC_GIT_HASH_MAX 16
#define FC_GIT_COMMITS_MAX 50
#define FC_GIT_FILES_MAX 512
#define FC_GIT_BRANCH_MAX 256
#define FC_GIT_MSG_MAX 1024

typedef struct {
    char status[8];   /* XY from porcelain: "M ", "A ", "??", " D", etc. */
    char path[FC_PATH_CAP];
} fc_git_file;

typedef struct {
    char hash[FC_GIT_HASH_MAX];
    char author[128];
    char date[64];
    char subject[256];
} fc_git_commit_info;

typedef struct {
    char branch[FC_GIT_BRANCH_MAX];
    char root[FC_PATH_CAP];
    fc_git_file files[FC_GIT_FILES_MAX];
    int file_count;
    fc_git_commit_info commits[FC_GIT_COMMITS_MAX];
    int commit_count;
    bool is_repo;
    bool git_available;
} fc_git_state;

/* git check-ignore -q -- path：1 被忽略，0 未忽略，-1 git 不可用或出错。 */
int fc_git_check_ignored(const char *git, const char *dir, const char *path);

/* Detect whether git is available on PATH or via the configured path.
   Returns 1 and fills git_path when found. */
int fc_git_detect(const char *configured_path, char *git_path, size_t cap);

/* Full state snapshot: is_repo, branch, root, changes, recent commits.
   Safe to call repeatedly. */
fc_result fc_git_refresh(const char *git, const char *dir, fc_git_state *out);

/* git init in dir. */
fc_result fc_git_init(const char *git, const char *dir, char *output, size_t cap);

/* git add -A */
fc_result fc_git_add_all(const char *git, const char *dir, char *output, size_t cap);

/* git add -- path (single file). */
fc_result fc_git_add_path(const char *git, const char *dir, const char *path,
                          char *output, size_t cap);

/* git reset -q HEAD -- path: unstage one file; without a path, unstage all. */
fc_result fc_git_unstage_path(const char *git, const char *dir, const char *path,
                              char *output, size_t cap);
fc_result fc_git_unstage_all(const char *git, const char *dir, char *output, size_t cap);

/* git diff (unstaged) for a file; empty path = all unstaged. */
fc_result fc_git_diff(const char *git, const char *dir, const char *path,
                      char *out, size_t cap);

/* git diff --cached */
fc_result fc_git_diff_cached(const char *git, const char *dir,
                             char *out, size_t cap);

/* git diff --cached -- path (staged diff of one file). */
fc_result fc_git_diff_staged(const char *git, const char *dir, const char *path,
                             char *out, size_t cap);

/* Background clone: runs `git clone --progress -- url dir` on a worker thread
   (dir must not exist) so the UI can poll live progress. Opaque job. */
typedef struct fc_git_clone_job fc_git_clone_job;

/* Returns NULL when the job could not start. */
fc_git_clone_job *fc_git_clone_start(const char *git, const char *url, const char *dir);

/* Reads job state: 0 running, 1 succeeded, 2 failed, 3 cancelled. percent is
   the latest git progress (0..100), phase the stage label (e.g. "Receiving
   objects"); err receives the failure line when done==2 and err_cap > 0. */
int fc_git_clone_poll(fc_git_clone_job *job, int *percent, char *phase, size_t phase_cap,
                      char *err, size_t err_cap);

/* Ask a running clone to abort: the worker kills git, then deletes the whole
   partial target directory before the job reports done==3 via poll. No-op
   once the job finished. */
void fc_git_clone_cancel(fc_git_clone_job *job);

/* Release the job. When the clone is still running the job frees itself once
   the worker finishes; the clone itself is NOT aborted. */
void fc_git_clone_free(fc_git_clone_job *job);

/* ---- 0113（Git 异步化）：commit/push/pull 在工作线程执行，UI 轮询 ---- */

typedef enum {
    FC_GIT_OP_COMMIT = 0,   /* git commit -m <msg> */
    FC_GIT_OP_PUSH,         /* git push --progress */
    FC_GIT_OP_PULL,         /* git pull --progress */
} fc_git_op_kind;

typedef struct fc_git_op_job fc_git_op_job;

/* Returns NULL when the job could not start. dir is the repository root the
   git command runs in; msg is required for FC_GIT_OP_COMMIT and ignored
   otherwise. */
fc_git_op_job *fc_git_op_start(const char *git, const char *dir, fc_git_op_kind kind,
                               const char *msg);

/* Reads job state: 0 running, 1 succeeded, 2 failed, 3 cancelled. percent is
   the latest git progress (0..100, only meaningful for push/pull), phase the
   stage label ("Writing objects", ...). exit_code receives the process exit
   code; output receives the \r-compact final output — both only once the job
   reached a terminal state. err receives the one-line failure summary when
   done==2. */
int fc_git_op_poll(fc_git_op_job *job, int *percent, char *phase, size_t phase_cap,
                   int *exit_code, char *output, size_t out_cap,
                   char *err, size_t err_cap);

/* Ask a running job to abort: the worker kills git; the job reports done==3.
   No-op once the job finished. */
void fc_git_op_cancel(fc_git_op_job *job);

/* Release the job; same deferred-free contract as the clone job (a running
   job is NOT aborted). */
void fc_git_op_free(fc_git_op_job *job);

/* Cheap branch label for a folder: reads <dir>/.git/HEAD directly (no process).
   Returns 1 with the branch name, or a short hash for detached HEAD; 0 when the
   folder is not a plain git repository. */
int fc_git_branch_of(const char *dir, char *out, size_t cap);

/* 0117（批次 D9）：UTF-8 路径是符号链接（Windows：reparse point）时返回 1。
   供删除递归与测试共同使用：删除链遇链接只摘链接本身。 */
int fc_path_is_symlink(const char *path);

#endif
