#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "git.h"
#include "process.h"
#include "log.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <unistd.h>
#endif

static fc_result run_git(const char *git, char *const argv[], const char *cwd,
                        char *output, size_t cap, int timeout_ms) {
    int exit_code = -1, tool_missing = 0;
    fc_result r = fc_process_run(git, argv, cwd, NULL, output, cap, timeout_ms,
                                 &exit_code, &tool_missing);
    if (r != FC_OK) return r;
    if (tool_missing) return FC_TOOL_MISSING;
    return exit_code ? FC_IO : FC_OK;
}

int fc_git_detect(const char *configured_path, char *git_path, size_t cap) {
    if (configured_path && *configured_path) {
        if (snprintf(git_path, cap, "%s", configured_path) < (int)cap) return 1;
    }
    const char *env = getenv("FC_GIT");
    if (env && *env) {
        if (snprintf(git_path, cap, "%s", env) < (int)cap) return 1;
    }
    /* Probe "git" on PATH via --version */
    char output[256];
    char *args[] = { (char *)"git", (char *)"--version", NULL };
    int code = -1, missing = 0;
    if (fc_process_run("git", args, NULL, NULL, output, sizeof output, 3000,
                       &code, &missing) == FC_OK && !missing && code == 0) {
        snprintf(git_path, cap, "%s", "git");
        return 1;
    }
    FC_LOGW("git", "detect: no usable git (configured=\"%s\")",
            configured_path ? configured_path : "");
    return 0;
}

int fc_git_check_ignored(const char *git, const char *dir, const char *path) {
    if (!git || !git[0] || !dir || !path) return -1;
    char output[256];
    char *args[] = { (char *)"git", (char *)"check-ignore", (char *)"-q",
                     (char *)"--", (char *)path, NULL };
    int code = -1, missing = 0;
    /* check-ignore 用退出码表达结果：0 被忽略，1 未忽略，其余为错误。 */
    if (fc_process_run(git, args, dir, NULL, output, sizeof output, 3000,
                       &code, &missing) != FC_OK) return -1;
    if (missing) return -1;
    if (code == 0) return 1;
    if (code == 1) return 0;
    return -1;
}

/* Parse "## branch" or "# branch" line from git status --porcelain -b */
static void parse_branch(const char *line, char *branch, size_t cap) {
    /* Skip past "# branch " or "## branch " */
    const char *p = strstr(line, "branch ");
    if (p) {
        p += 7;
        /* Skip "HEAD—" prefix for detached HEAD */
        if (!strncmp(p, "(HEAD detached at ", 19)) p += 19;
        else if (!strncmp(p, "(no branch)", 11)) { snprintf(branch, cap, "(no branch)"); return; }
        size_t n = strcspn(p, "\n\r");
        if (n >= cap) n = cap - 1;
        memcpy(branch, p, n);
        branch[n] = 0;
    }
}

/* Parse one porcelain line: XY <path> */
static void parse_porcelain_line(const char *line, fc_git_file *out) {
    if (!line || strlen(line) < 4) return;
    memcpy(out->status, line, 2);
    out->status[2] = 0;
    /* Skip "XY " prefix */
    const char *path = line + 3;
    /* Handle rename: "XY oldpath -> newpath" */
    const char *arrow = strstr(path, " -> ");
    if (arrow) {
        size_t n = (size_t)(arrow - path);
        if (n >= FC_PATH_CAP) n = FC_PATH_CAP - 1;
        memcpy(out->path, path, n);
        out->path[n] = 0;
    } else {
        size_t n = strcspn(path, "\n\r");
        if (n >= FC_PATH_CAP) n = FC_PATH_CAP - 1;
        memcpy(out->path, path, n);
        out->path[n] = 0;
    }
}

/* Parse "hash subject" from --oneline format */
static void parse_oneline(const char *line, fc_git_commit_info *out) {
    if (!line || strlen(line) < 8) return;
    size_t h = strcspn(line, " ");
    if (h >= FC_GIT_HASH_MAX) h = FC_GIT_HASH_MAX - 1;
    memcpy(out->hash, line, h);
    out->hash[h] = 0;
    const char *subj = line + h;
    while (*subj == ' ') subj++;
    size_t n = strcspn(subj, "\n\r");
    if (n >= sizeof out->subject) n = sizeof out->subject - 1;
    memcpy(out->subject, subj, n);
    out->subject[n] = 0;
}

fc_result fc_git_refresh(const char *git, const char *dir, fc_git_state *out) {
    memset(out, 0, sizeof *out);
    if (!git || !*git || !dir || !*dir) return FC_INVALID;

    /* Find repo root first */
    char *root_argv[] = { (char *)git, (char *)"rev-parse", (char *)"--show-toplevel", NULL };
    char root_buf[FC_PATH_CAP];
    int root_code = -1, root_missing = 0;
    fc_result r = fc_process_run(git, root_argv, dir, NULL, root_buf, sizeof root_buf,
                                 5000, &root_code, &root_missing);
    if (r != FC_OK || root_missing || root_code != 0) {
        FC_LOGW("git", "repo detection failed in %s (git=%s code=%d missing=%d)",
                dir, git, root_code, root_missing);
        return FC_IO;
    }
    /* Strip trailing newline from root path */
    size_t rlen = strlen(root_buf);
    while (rlen > 0 && (root_buf[rlen - 1] == '\n' || root_buf[rlen - 1] == '\r')) root_buf[--rlen] = 0;
    out->is_repo = true;
    snprintf(out->root, sizeof out->root, "%s", root_buf);

    /* Current branch */
    char *branch_argv[] = { (char *)git, (char *)"rev-parse", (char *)"--abbrev-ref", (char *)"HEAD", NULL };
    char branch_buf[FC_GIT_BRANCH_MAX];
    int branch_code = -1, b_missing = 0;
    if (fc_process_run(git, branch_argv, root_buf, NULL, branch_buf, sizeof branch_buf,
                       5000, &branch_code, &b_missing) == FC_OK && !b_missing && branch_code == 0) {
        size_t blen = strlen(branch_buf);
        while (blen > 0 && (branch_buf[blen - 1] == '\n' || branch_buf[blen - 1] == '\r')) branch_buf[--blen] = 0;
        snprintf(out->branch, sizeof out->branch, "%s", branch_buf);
    }

    /* Status --porcelain -b */
    char *status_argv[] = { (char *)git, (char *)"status", (char *)"--porcelain", (char *)"-b", NULL };
    char status_buf[FC_OUTPUT_CAP];
    int status_code = -1, s_missing = 0;
    r = fc_process_run(git, status_argv, root_buf, NULL, status_buf, sizeof status_buf,
                       10000, &status_code, &s_missing);
    char *cursor, *line, *nl;
    if (r == FC_OK && !s_missing && status_code == 0) {

    /* Parse branch line (## main or # Not currently on any branch) */
    cursor = status_buf;
    line = cursor;
    nl = strchr(cursor, '\n');
    if (nl) { *nl = 0; cursor = nl + 1; } else cursor += strlen(cursor);
    if (!strncmp(line, "## ", 3)) {
        parse_branch(line, out->branch, sizeof out->branch);
    } else if (!strncmp(line, "# ", 2)) {
        parse_branch(line, out->branch, sizeof out->branch);
    }

    /* Parse file changes */
    while (*cursor && out->file_count < FC_GIT_FILES_MAX) {
        line = cursor;
        nl = strchr(cursor, '\n');
        if (nl) { *nl = 0; cursor = nl + 1; } else cursor += strlen(cursor);
        if (line[0] == '#' || !*line) continue;
        if (!strncmp(line, "## ", 3)) continue;
        parse_porcelain_line(line, &out->files[out->file_count++]);
    }
    }

    /* Recent commits --oneline -20 */
    char *log_argv[] = { (char *)git, (char *)"log", (char *)"--oneline", (char *)"-20", NULL };
    char log_buf[FC_OUTPUT_CAP];
    int log_code = -1, l_missing = 0;
    if (fc_process_run(git, log_argv, root_buf, NULL, log_buf, sizeof log_buf,
                       10000, &log_code, &l_missing) == FC_OK && !l_missing && log_code == 0) {
        cursor = log_buf;
        while (*cursor && out->commit_count < FC_GIT_COMMITS_MAX) {
            line = cursor;
            nl = strchr(cursor, '\n');
            if (nl) { *nl = 0; cursor = nl + 1; } else cursor += strlen(cursor);
            if (*line) parse_oneline(line, &out->commits[out->commit_count++]);
        }
    }

    out->git_available = true;
    return FC_OK;
}

fc_result fc_git_init(const char *git, const char *dir, char *output, size_t cap) {
    char *argv[] = { (char *)git, (char *)"init", NULL };
    return run_git(git, argv, dir, output, cap, 10000);
}

fc_result fc_git_add_all(const char *git, const char *dir, char *output, size_t cap) {
    char *argv[] = { (char *)git, (char *)"add", (char *)"-A", NULL };
    return run_git(git, argv, dir, output, cap, 10000);
}

fc_result fc_git_add_path(const char *git, const char *dir, const char *path,
                          char *output, size_t cap) {
    char *argv[] = { (char *)git, (char *)"add", (char *)"--", (char *)path, NULL };
    return run_git(git, argv, dir, output, cap, 10000);
}

fc_result fc_git_unstage_path(const char *git, const char *dir, const char *path,
                              char *output, size_t cap) {
    char *argv[] = { (char *)git, (char *)"reset", (char *)"-q", (char *)"HEAD",
                     (char *)"--", (char *)path, NULL };
    return run_git(git, argv, dir, output, cap, 10000);
}

fc_result fc_git_unstage_all(const char *git, const char *dir, char *output, size_t cap) {
    char *argv[] = { (char *)git, (char *)"reset", (char *)"-q", (char *)"HEAD", NULL };
    return run_git(git, argv, dir, output, cap, 10000);
}

fc_result fc_git_commit(const char *git, const char *dir, const char *msg,
                        char *output, size_t cap) {
    char msg_buf[FC_GIT_MSG_MAX];
    snprintf(msg_buf, sizeof msg_buf, "-m%s%s", *msg ? " " : "", msg);
    char *argv[] = { (char *)git, (char *)"commit", msg_buf, NULL };
    return run_git(git, argv, dir, output, cap, 10000);
}

fc_result fc_git_diff(const char *git, const char *dir, const char *path,
                      char *out, size_t cap) {
    if (path && *path) {
        char *argv[] = { (char *)git, (char *)"diff", (char *)path, NULL };
        return run_git(git, argv, dir, out, cap, 10000);
    }
    char *argv[] = { (char *)git, (char *)"diff", NULL };
    return run_git(git, argv, dir, out, cap, 10000);
}

fc_result fc_git_diff_cached(const char *git, const char *dir,
                             char *out, size_t cap) {
    char *argv[] = { (char *)git, (char *)"diff", (char *)"--cached", NULL };
    return run_git(git, argv, dir, out, cap, 10000);
}

fc_result fc_git_diff_staged(const char *git, const char *dir, const char *path,
                             char *out, size_t cap) {
    char *argv[] = { (char *)git, (char *)"diff", (char *)"--cached",
                     (char *)"--", (char *)path, NULL };
    return run_git(git, argv, dir, out, cap, 10000);
}

fc_result fc_git_push(const char *git, const char *dir, char *output, size_t cap) {
    char *argv[] = { (char *)git, (char *)"push", NULL };
    return run_git(git, argv, dir, output, cap, 30000);
}

fc_result fc_git_pull(const char *git, const char *dir, char *output, size_t cap) {
    char *argv[] = { (char *)git, (char *)"pull", NULL };
    return run_git(git, argv, dir, output, cap, 30000);
}

#define FC_CLONE_TIMEOUT_MS 900000

struct fc_git_clone_job {
    char git[FC_PATH_CAP];
    char url[512];
    char dir[FC_PATH_CAP];
    char phase[128];
    char err[512];
    char tail[512];
    size_t tail_len;
    volatile int percent;
    volatile int cancel;
    volatile int done;      /* 0 running, 1 ok, 2 failed, 3 cancelled */
    volatile int orphaned;
};

#ifdef _WIN32
/* Recursive delete on wide paths: clones may sit under non-ASCII directories,
   and git stores read-only object files that must be unlocked before unlink. */
static void remove_tree_w(const wchar_t *w) {
    size_t wlen = wcslen(w);
    wchar_t *pattern = malloc((wlen + 3) * sizeof *pattern);
    if (!pattern) return;
    memcpy(pattern, w, wlen * sizeof *pattern);
    pattern[wlen] = L'\\'; pattern[wlen + 1] = L'*'; pattern[wlen + 2] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        SetFileAttributesW(w, FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(w); /* the path itself is a file (or already gone) */
        free(pattern);
        return;
    }
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        wchar_t *child = malloc((wlen + 2 + wcslen(fd.cFileName)) * sizeof *child);
        if (!child) continue;
        memcpy(child, w, wlen * sizeof *child);
        child[wlen] = L'\\';
        wcscpy(child + wlen + 1, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_tree_w(child);
        else {
            SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(child);
        }
        free(child);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    free(pattern);
    RemoveDirectoryW(w);
}

static void remove_tree(const char *path) {
    wchar_t *w = fc_wide(path);
    if (!w) return;
    remove_tree_w(w);
    free(w);
}
#else
static void remove_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d) { remove(path); return; } /* not a directory (or already gone) */
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char child[FC_PATH_CAP];
        if (snprintf(child, sizeof child, "%s/%s", path, e->d_name) >= (int)sizeof child)
            continue;
        remove_tree(child);
    }
    closedir(d);
    rmdir(path);
}
#endif

/* Keep a rolling tail of raw output and track the latest "Phase: NN%" that
   git clone --progress rewrites in place with \r separators. */
static void clone_on_chunk(const char *data, size_t len, void *user) {
    fc_git_clone_job *j = user;
    size_t cap = sizeof j->tail - 1;
    if (len > cap) { data += len - cap; len = cap; }
    if (j->tail_len + len > cap) {
        size_t drop = j->tail_len + len - cap;
        memmove(j->tail, j->tail + drop, j->tail_len - drop);
        j->tail_len -= drop;
    }
    memcpy(j->tail + j->tail_len, data, len);
    j->tail_len += len;
    j->tail[j->tail_len] = 0;
    const char *end = j->tail + j->tail_len;
    const char *start = j->tail, *pct = NULL, *pct_line = NULL;
    for (const char *p = j->tail; p < end; p++) {
        if (*p == '\r' || *p == '\n') { start = p + 1; continue; }
        if (*p == '%') { pct = p; pct_line = start; }
    }
    if (!pct) return;
    const char *q = pct;
    while (q > pct_line && q[-1] == ' ') q--;
    const char *digits = q;
    while (digits > pct_line && digits[-1] >= '0' && digits[-1] <= '9') digits--;
    if (digits == q) return;
    const char *colon = digits; /* git writes "Phase:  NN%" with loose spacing */
    while (colon > pct_line && colon[-1] == ' ') colon--;
    if (colon == pct_line || colon[-1] != ':') return;
    int value = 0;
    for (const char *d = digits; d < q; d++) value = value * 10 + (*d - '0');
    if (value > 100) return;
    j->percent = value;
    size_t n = (size_t)(colon - pct_line); /* phase = text before the colon */
    while (n && (pct_line[n - 1] == ' ' || pct_line[n - 1] == ':')) n--;
    if (n >= sizeof j->phase) n = sizeof j->phase - 1;
    memcpy(j->phase, pct_line, n);
    j->phase[n] = 0;
}

static void *clone_thread(void *arg) {
    fc_git_clone_job *j = arg;
    char output[8192];
    FC_LOGI("git", "clone start url=%s dir=%s", j->url, j->dir);
    char *argv[] = { j->git, (char *)"clone", (char *)"--progress", (char *)"--",
                     j->url, j->dir, NULL };
    int code = -1, missing = 0;
    fc_result r = fc_process_run_live(j->git, argv, NULL, NULL, output, sizeof output,
                                      FC_CLONE_TIMEOUT_MS, &code, &missing, &j->cancel,
                                      clone_on_chunk, j);
    if (r == FC_CANCELLED) {
        remove_tree(j->dir); /* git is dead here, nothing can write again */
        j->done = 3;
        FC_LOGI("git", "clone cancelled url=%s", j->url);
    } else {
        int ok = (r == FC_OK && !missing && code == 0);
        if (!ok) {
            if (r == FC_TIMED_OUT) snprintf(j->err, sizeof j->err, "git clone timed out");
            else if (missing) snprintf(j->err, sizeof j->err, "%s", output);
            else {
                const char *last = "";
                for (const char *s = output; *s;) {
                    size_t n = strcspn(s, "\n");
                    if (n && *s != '\r') last = s;
                    s += n + (s[n] ? 1 : 0);
                }
                snprintf(j->err, sizeof j->err, "%.*s", (int)strcspn(last, "\r\n"), last);
            }
            FC_LOGE("git", "clone failed url=%s err=%s tail=\"%s\"", j->url, j->err, j->tail);
        } else {
            FC_LOGI("git", "clone done url=%s", j->url);
        }
        j->done = ok ? 1 : 2;
    }
    if (j->orphaned) free(j);
    return NULL;
}

fc_git_clone_job *fc_git_clone_start(const char *git, const char *url, const char *dir) {
    fc_git_clone_job *j = calloc(1, sizeof *j);
    if (!j) return NULL;
    snprintf(j->git, sizeof j->git, "%s", git);
    snprintf(j->url, sizeof j->url, "%s", url);
    snprintf(j->dir, sizeof j->dir, "%s", dir);
    pthread_t th;
    if (pthread_create(&th, NULL, clone_thread, j) != 0) { free(j); return NULL; }
    pthread_detach(th);
    return j;
}

int fc_git_clone_poll(fc_git_clone_job *j, int *percent, char *phase, size_t phase_cap,
                      char *err, size_t err_cap) {
    if (percent) *percent = j->percent;
    if (phase && phase_cap) snprintf(phase, phase_cap, "%s", j->phase);
    if (j->done == 2 && err && err_cap) snprintf(err, err_cap, "%s", j->err);
    return j->done;
}

void fc_git_clone_cancel(fc_git_clone_job *j) {
    if (j && !j->done) j->cancel = 1;
}

void fc_git_clone_free(fc_git_clone_job *j) {
    if (!j) return;
    if (j->done) free(j);
    else j->orphaned = 1;
}

int fc_git_branch_of(const char *dir, char *out, size_t cap) {
    out[0] = '\0';
    if (!dir || !*dir) return 0;
    char path[FC_PATH_CAP];
    if (snprintf(path, sizeof path, "%s/.git/HEAD", dir) >= (int)sizeof path) return 0;
#ifdef _WIN32
    wchar_t *wide = fc_wide(path);
    FILE *f = wide ? _wfopen(wide, L"rb") : NULL;
    free(wide);
#else
    FILE *f = fopen(path, "rb");
#endif
    if (!f) return 0;
    char buf[512];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    char *nl = strpbrk(buf, "\r\n");
    if (nl) *nl = '\0';
    const char *ref = NULL;
    if (!strncmp(buf, "ref: refs/heads/", 16)) ref = buf + 16;
    else if (!strncmp(buf, "ref: ", 5)) ref = buf + 5;
    if (ref && *ref) {
        snprintf(out, cap, "%s", ref);
        return 1;
    }
    if (n >= 7) { /* detached HEAD: short hash */
        snprintf(out, cap, "%.7s", buf);
        return 1;
    }
    return 0;
}
