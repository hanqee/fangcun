/* Regression for fc_git_refresh's porcelain file-list parse: a missing
   line=cursor left every entry unparsed, so the commit panel always showed
   "无更改". Builds a real repo in a temp dir and checks staged/changes/
   untracked classification. */
#include "../src/git.h"
#include "../src/process.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void g(const char *git, const char *dir, const char *a1, const char *a2,
              const char *a3, const char *a4) {
    char *argv[6] = { (char *)git, (char *)a1, (char *)a2, (char *)a3, (char *)a4, NULL };
    char out[4096];
    int code = -1, missing = 0;
    fc_result r = fc_process_run(git, argv, dir, NULL, out, sizeof out, 10000, &code, &missing);
    assert(r == FC_OK && !missing && code == 0);
}

static int find(const fc_git_state *s, const char *path, const char *xy) {
    for (int i = 0; i < s->file_count; i++)
        if (!strcmp(s->files[i].path, path) && !strncmp(s->files[i].status, xy, 2))
            return 1;
    return 0;
}

int main(void) {
    char git[FC_PATH_CAP];
    if (!fc_git_detect("", git, sizeof git)) { puts("SKIP: git not found"); return 0; }
    char dir[] = "/tmp/fc-git-parse-XXXXXX";
    assert(mkdtemp(dir));
    char p[FC_PATH_CAP];

    g(git, dir, "init", "-q", NULL, NULL);
    snprintf(p, sizeof p, "%s/a.txt", dir);
    FILE *fp = fopen(p, "w"); fputs("one\n", fp); fclose(fp);
    g(git, dir, "add", "a.txt", NULL, NULL);
    g(git, dir, "config", "user.email", "t@t", NULL);
    g(git, dir, "config", "user.name", "tester", NULL);
    g(git, dir, "commit", "-qm", "first", NULL);

    /* worktree change */
    fp = fopen(p, "w"); fputs("two\n", fp); fclose(fp);
    /* untracked file */
    snprintf(p, sizeof p, "%s/b.txt", dir);
    fp = fopen(p, "w"); fputs("new\n", fp); fclose(fp);
    /* staged new file */
    snprintf(p, sizeof p, "%s/c.txt", dir);
    fp = fopen(p, "w"); fputs("staged\n", fp); fclose(fp);
    g(git, dir, "add", "c.txt", NULL, NULL);
    /* staged + worktree change on the same file (porcelain "AM") */
    snprintf(p, sizeof p, "%s/d.txt", dir);
    fp = fopen(p, "w"); fputs("v1\n", fp); fclose(fp);
    g(git, dir, "add", "d.txt", NULL, NULL);
    fp = fopen(p, "w"); fputs("v2\n", fp); fclose(fp);

    fc_git_state s;
    assert(fc_git_refresh(git, dir, &s) == FC_OK);
    assert(s.is_repo && s.git_available);
    assert(s.file_count == 4);
    assert(find(&s, "a.txt", " M"));
    assert(find(&s, "b.txt", "??"));
    assert(find(&s, "c.txt", "A "));
    assert(find(&s, "d.txt", "AM"));
    assert(s.commit_count == 1);

    /* unstage c.txt then restage: index operations must round-trip */
    char out[4096];
    assert(fc_git_unstage_path(git, dir, "c.txt", out, sizeof out) == FC_OK);
    assert(fc_git_refresh(git, dir, &s) == FC_OK);
    assert(find(&s, "c.txt", "??"));
    assert(fc_git_add_path(git, dir, "c.txt", out, sizeof out) == FC_OK);
    assert(fc_git_refresh(git, dir, &s) == FC_OK);
    assert(find(&s, "c.txt", "A "));
    assert(fc_git_unstage_all(git, dir, out, sizeof out) == FC_OK);
    assert(fc_git_refresh(git, dir, &s) == FC_OK);
    assert(find(&s, "c.txt", "??") && find(&s, "d.txt", "??") && find(&s, "a.txt", " M"));

    char *rm_argv[] = { (char *)"rm", (char *)"-rf", dir, NULL };
    int code = -1, missing = 0;
    fc_process_run("rm", rm_argv, "/tmp", NULL, out, sizeof out, 10000, &code, &missing);
    puts("PASS: git status parse lists staged/changes/untracked per file");
    return 0;
}
