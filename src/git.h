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

/* git commit -m msg */
fc_result fc_git_commit(const char *git, const char *dir, const char *msg,
                         char *output, size_t cap);

/* git diff (unstaged) for a file; empty path = all unstaged. */
fc_result fc_git_diff(const char *git, const char *dir, const char *path,
                      char *out, size_t cap);

/* git diff --cached */
fc_result fc_git_diff_cached(const char *git, const char *dir,
                             char *out, size_t cap);

/* git diff --cached -- path (staged diff of one file). */
fc_result fc_git_diff_staged(const char *git, const char *dir, const char *path,
                             char *out, size_t cap);

/* git push */
fc_result fc_git_push(const char *git, const char *dir, char *output, size_t cap);

/* git pull */
fc_result fc_git_pull(const char *git, const char *dir, char *output, size_t cap);

/* git clone -- url into dir (dir must not exist). Synchronous; may take
   minutes for large repositories. */
fc_result fc_git_clone(const char *git, const char *url, const char *dir,
                       char *output, size_t cap);

/* Cheap branch label for a folder: reads <dir>/.git/HEAD directly (no process).
   Returns 1 with the branch name, or a short hash for detached HEAD; 0 when the
   folder is not a plain git repository. */
int fc_git_branch_of(const char *dir, char *out, size_t cap);

#endif
