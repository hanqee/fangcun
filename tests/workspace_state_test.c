/* workspace_state 模块单元测试：往返、兜底、路径换算、.gitignore 追加。
   编译：clang -std=c99 -O2 -Wall -Wextra tests/workspace_state_test.c
   src/workspace_state.c third_party/cjson/cJSON.c -Ithird_party/cjson -o build/workspace_state_test */
#include "../src/workspace_state.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#define MKDIR(p) _mkdir(p)
#else
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0777)
#endif

static char tmp[512];

static void write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}

static char *read_text(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static char buf[65536];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

static void seed_json(const char *text) {
    char dir[600], path[600];
    snprintf(dir, sizeof dir, "%s/.fangcun", tmp);
    MKDIR(dir);
    snprintf(path, sizeof path, "%s/.fangcun/workspace.json", tmp);
    write_text(path, text);
}

int main(void) {
#ifdef _WIN32
    snprintf(tmp, sizeof tmp, "ws_test_proj");
#else
    snprintf(tmp, sizeof tmp, "/tmp/ws_test_proj");
    char cmd[600];
    snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s", tmp, tmp);
    assert(!system(cmd));
#endif

    /* 默认值与缺文件回退 */
    fc_ws_state s;
    fc_ws_default(&s);
    assert(s.sidebar_ratio == 0.22f);
    assert(s.bottom_ratio == 0.68f && s.agent_ratio == 0.70f && s.md_ratio == 0.5f);
    assert(s.active == -1 && !s.tab_count && !s.folder_count);
    fc_ws_state l;
    assert(!fc_ws_load(tmp, &l));
    assert(l.sidebar_ratio == 0.22f && l.active == -1);

    /* 往返一致 */
    fc_ws_default(&s);
    s.sidebar_ratio = 0.31f;
    s.md_ratio = 0.44f;
    s.bottom_visible = true;
    s.bottom_tab = 2;
    s.agent_panel_visible = true;
    s.ignore_asked = true;
    snprintf(s.tabs[0].path, FC_PATH_CAP, "src/main.c");
    snprintf(s.tabs[1].path, FC_PATH_CAP, "/outside/notes.md");
    s.tabs[1].md_preview = true;
    s.tab_count = 2;
    s.active = 1;
    snprintf(s.folders[0].path, FC_PATH_CAP, "src");
    s.folders[0].open = true;
    s.folder_count = 1;
    assert(fc_ws_save(tmp, &s));
    assert(fc_ws_load(tmp, &l));
    assert(l.tab_count == 2);
    assert(!strcmp(l.tabs[0].path, "src/main.c"));
    assert(!strcmp(l.tabs[1].path, "/outside/notes.md") && l.tabs[1].md_preview);
    assert(l.active == 1);
    assert(l.sidebar_ratio == 0.31f && l.md_ratio == 0.44f);
    assert(l.agent_ratio == 0.70f); /* 未改字段保持原值 */
    assert(l.bottom_visible && l.bottom_tab == 2);
    assert(l.agent_panel_visible && !l.project_panel_visible);
    assert(l.ignore_asked);
    assert(l.folder_count == 1 && l.folders[0].open);

    /* 损坏 JSON 回退默认 */
    seed_json("{ not json");
    assert(!fc_ws_load(tmp, &l));
    assert(l.sidebar_ratio == 0.22f && l.tab_count == 0);

    /* ratio 越界整项回默认，合法项保留 */
    seed_json("{\"version\":1,\"layout\":{\"sidebar\":1.5,"
              "\"bottom\":\"x\",\"agent\":0.01,\"md\":0.5},\"tabs\":[],\"active\":-1}");
    assert(fc_ws_load(tmp, &l));
    assert(l.sidebar_ratio == 0.22f);
    assert(l.md_ratio == 0.5f);
    assert(l.bottom_ratio == 0.68f); /* 非数字回默认 */
    assert(l.agent_ratio == 0.70f);  /* 低于下限回默认 */

    /* 含 .. 逃逸的相对路径丢弃；绝对路径保留 */
    seed_json("{\"version\":1,\"layout\":{\"sidebar\":0.2,\"editor\":0.2,\"bottom\":0.2,"
              "\"agent\":0.2,\"md\":0.2},\"tabs\":[{\"path\":\"../evil.c\"},"
              "{\"path\":\"src/ok.c\"},{\"path\":\"/abs/fine.c\"},{\"path\":\"a/../b.c\"}],"
              "\"active\":1}");
    assert(fc_ws_load(tmp, &l));
    assert(l.tab_count == 2);
    assert(!strcmp(l.tabs[0].path, "src/ok.c"));
    assert(!strcmp(l.tabs[1].path, "/abs/fine.c"));

    /* tab 超上限截断 */
    char big[8192] = "{\"version\":1,\"tabs\":[";
    for (int i = 0; i < 15; i++)
        strcat(big, i ? ",{\"path\":\"f.c\"}" : "{\"path\":\"f.c\"}");
    strcat(big, "],\"active\":14}");
    seed_json(big);
    assert(fc_ws_load(tmp, &l));
    assert(l.tab_count == FC_WS_TAB_MAX);
    assert(l.active == FC_WS_TAB_MAX - 1); /* 越界 active 回退 */

    /* active 缺省指向最后一个 tab */
    seed_json("{\"version\":1,\"tabs\":[{\"path\":\"x.c\"},{\"path\":\"y.c\"}]}");
    assert(fc_ws_load(tmp, &l));
    assert(l.active == 1);

    /* 路径换算 */
    char rel[FC_PATH_CAP], abs[FC_PATH_CAP];
    fc_ws_rel("/proj", "/proj/src/main.c", rel, sizeof rel);
    assert(!strcmp(rel, "src/main.c"));
    fc_ws_rel("/proj", "/proj/src\\win.c", rel, sizeof rel);
    assert(!strcmp(rel, "src/win.c"));
    fc_ws_rel("/proj", "/other/x.c", rel, sizeof rel);
    assert(!strcmp(rel, "/other/x.c"));
    fc_ws_rel("/proj", "/projection/x.c", rel, sizeof rel);
    assert(!strcmp(rel, "/projection/x.c")); /* 前缀相同但不是子目录 */
    assert(fc_ws_abs("/proj", "src/a.c", abs, sizeof abs) && !strcmp(abs, "/proj/src/a.c"));
    assert(fc_ws_abs("/proj", "/abs.c", abs, sizeof abs) && !strcmp(abs, "/abs.c"));
    assert(!fc_ws_abs("/proj", "../out.c", abs, sizeof abs));
    assert(!fc_ws_abs("/proj", "src/../../out.c", abs, sizeof abs));
    assert(!fc_ws_abs("/proj", "", abs, sizeof abs));

    /* .gitignore 追加 */
    char gi[600];
    snprintf(gi, sizeof gi, "%s/.gitignore", tmp);
    assert(fc_ws_update_gitignore(tmp)); /* 缺失则创建 */
    char *txt = read_text(gi);
    assert(txt && strstr(txt, ".fangcun/"));
    size_t len1 = strlen(read_text(gi));
    assert(fc_ws_update_gitignore(tmp)); /* 已有规则不重复追加 */
    assert(strlen(read_text(gi)) == len1);
    write_text(gi, "build/"); /* 无换行结尾 */
    assert(fc_ws_update_gitignore(tmp));
    txt = read_text(gi);
    assert(!strcmp(txt, "build/\n# 方寸C 工作区状态（本机布局与打开记录）\n.fangcun/\n"));
    write_text(gi, ".fangcun\n"); /* 等价规则存在 */
    len1 = strlen(read_text(gi));
    assert(fc_ws_update_gitignore(tmp));
    assert(strlen(read_text(gi)) == len1);

    /* 只读落盘失败不崩（父目录不存在时） */
    assert(!fc_ws_save("/nonexistent_root_xyz/sub", &s));

    puts("PASS: workspace state defaults/roundtrip/corrupt/clamp/escape/tab-cap/"
         "rel-abs/gitignore-append");
    return 0;
}
