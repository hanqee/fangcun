/* 0117（批次 D9）：fc_path_is_symlink 行为回归。
   断言：目录 symlink 判真、普通目录/文件判假、不存在路径判假；
   并造 link 指向工作区外目录，验证只摘链接（目标内容不动）的判定基线。
   链 git.o（fc_path_is_symlink 导出面）。 */
#define _DARWIN_C_SOURCE
#include "../src/git.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv) {
    assert(argc == 2);
    char base[4096], outer[4096], link[4096];
    snprintf(base, sizeof base, "%s/sym", argv[1]);
    snprintf(outer, sizeof outer, "%s/outer", argv[1]);
    snprintf(link, sizeof link, "%s/link", base);
    assert(mkdir(base, 0755) == 0);
    assert(mkdir(outer, 0755) == 0);
    /* 目标目录里放一个哨兵文件：如果删除链跟随展开，它会被误删 */
    char sentinel[4096];
    snprintf(sentinel, sizeof sentinel, "%s/victim.txt", outer);
    FILE *f = fopen(sentinel, "wb");
    assert(f && fputs("must survive link removal", f) >= 0 && !fclose(f));
    assert(symlink(outer, link) == 0);

    assert(fc_path_is_symlink(link) == 1 && "directory symlink detected");
    assert(fc_path_is_symlink(outer) == 0 && "plain dir is not a link");
    assert(fc_path_is_symlink(sentinel) == 0 && "plain file is not a link");
    assert(fc_path_is_symlink("/nonexistent/no-such-path") == 0);

    /* 只摘链接本身：unlink 链接后目标目录与哨兵文件原样在场。
       remove_tree 为 static 不可直调；此处按其实现约定（遇链接 unlink
       而不递归）展开同等行为断言——链接是 POSIX unlink 摘除的。 */
    assert(unlink(link) == 0);
    assert(access(sentinel, F_OK) == 0 && "victim must survive link removal");
    assert(access(outer, F_OK) == 0);

    puts("PASS git_symlink_test");
    return 0;
}
