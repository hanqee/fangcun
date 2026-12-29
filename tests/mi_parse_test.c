/* 0103：MI2 解析层罐头文本断言（纯逻辑，无进程无 UI）。 */
#include "../src/mi_parse.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static fc_mi_record R;

static void rec(const char *line) {
    assert(fc_mi_parse_record(line, strlen(line), &R) == FC_OK);
}

int main(void) {
    char buf[256];

    /* 1. 结果记录：元组＋嵌套列表＋数值 */
    rec("^done,bkpt={number=\"1\",type=\"breakpoint\",disp=\"keep\","
        "enabled=\"y\",addr=\"0x0000000100003d9c\",func=\"main\","
        "file=\"t.c\",line=\"5\",thread-groups=[\"i1\"]}");
    assert(R.cls == FC_MI_RESULT && R.res == FC_MI_R_OK && R.token == -1);
    const fc_mi_node *root = &R.nodes[R.root];
    const fc_mi_node *bkpt = fc_mi_find(&R, root, "bkpt");
    assert(bkpt && bkpt->kind == FC_MI_V_TUPLE);
    assert(fc_mi_number(&R, fc_mi_find(&R, bkpt, "number"), -1) == 1);
    fc_mi_text(&R, fc_mi_find(&R, bkpt, "file"), buf, sizeof buf);
    assert(!strcmp(buf, "t.c"));
    const fc_mi_node *tg = fc_mi_find(&R, bkpt, "thread-groups");
    assert(tg && tg->kind == FC_MI_V_LIST);
    const fc_mi_node *e0 = fc_mi_first_child(&R, tg);
    assert(e0);
    fc_mi_text(&R, e0, buf, sizeof buf);
    assert(!strcmp(buf, "i1"));
    assert(fc_mi_next_sibling(&R, e0) == NULL);

    /* 2. 令牌与错误记录＋转义引号解码 */
    rec("12^error,msg=\"No symbol \\\"x\\\" in current context.\"");
    assert(R.token == 12 && R.res == FC_MI_R_ERROR && R.cls == FC_MI_RESULT);
    fc_mi_text(&R, fc_mi_find(&R, &R.nodes[R.root], "msg"), buf, sizeof buf);
    assert(!strcmp(buf, "No symbol \"x\" in current context."));

    /* 3. 执行记录：根键存事件名，帧结构可读 */
    rec("*stopped,reason=\"breakpoint-hit\",disp=\"keep\",bkpt=\"1\","
        "frame={level=\"0\",addr=\"0x100003d9c\",func=\"main\",args=[],"
        "file=\"t.c\",line=\"5\"}");
    assert(R.cls == FC_MI_EXEC && !strcmp(R.nodes[R.root].key, "stopped"));
    const fc_mi_node *fr = fc_mi_find(&R, &R.nodes[R.root], "frame");
    assert(fr && fc_mi_number(&R, fc_mi_find(&R, fr, "level"), -1) == 0);
    assert(fc_mi_number(&R, fc_mi_find(&R, fr, "line"), -1) == 5);
    const fc_mi_node *args = fc_mi_find(&R, fr, "args");
    assert(args && args->kind == FC_MI_V_LIST && args->child == -1);

    /* 4. 通知/状态/running */
    rec("=breakpoint-modified,bkpt={number=\"2\",pending=\"true\"}");
    assert(R.cls == FC_MI_NOTIFY);
    assert(!strcmp(R.nodes[R.root].key, "breakpoint-modified"));
    rec("+running,thread-id=\"all\"");
    assert(R.cls == FC_MI_STATUS);
    rec("^running");
    assert(R.cls == FC_MI_RESULT && R.res == FC_MI_R_RUNNING);

    /* 5. 控制台/目标流：单串节点＋\n 转义解码 */
    rec("~\"Breakpoint 1, main () at t.c:5\\n\"");
    assert(R.cls == FC_MI_CONSOLE);
    fc_mi_text(&R, &R.nodes[R.root], buf, sizeof buf);
    assert(!strcmp(buf, "Breakpoint 1, main () at t.c:5\n"));
    rec("@\"raw target bytes\"");
    assert(R.cls == FC_MI_TARGET);

    /* 6. 帧列表迭代 */
    rec("^done,stack=[frame={level=\"0\",func=\"f\"},"
        "frame={level=\"1\",func=\"g\"}]");
    const fc_mi_node *stack = fc_mi_find(&R, &R.nodes[R.root], "stack");
    assert(stack);
    int n = 0, seen0 = 0, seen1 = 0;
    for (const fc_mi_node *el = fc_mi_first_child(&R, stack); el;
         el = fc_mi_next_sibling(&R, el)) {
        assert(!strcmp(el->key, "frame") && el->kind == FC_MI_V_TUPLE);
        int lvl = fc_mi_number(&R, fc_mi_find(&R, el, "level"), -1);
        if (lvl == 0) seen0 = 1;
        if (lvl == 1) seen1 = 1;
        n++;
    }
    assert(n == 2 && seen0 && seen1);

    /* 7. 裸标量值 */
    rec("^done,number-of-children=3,child-list=[{name=\"a\"}]");
    assert(fc_mi_number(&R, fc_mi_find(&R, &R.nodes[R.root], "number-of-children"),
                        -1) == 3);

    /* 8. 畸形输入全部拒绝 */
    static const char *const bad[] = {
        "garbage", "^bad", "^done,foo", "~unterminated",
        "^done,bkpt={number=\"1\"", "=,x=1", "*stopped,", "^done,",
        "^done,x=\"a\"junk", "@nope", "", "^", "~", "!done"
    };
    for (size_t k = 0; k < sizeof bad / sizeof *bad; k++)
        assert(fc_mi_parse_record(bad[k], strlen(bad[k]), &R) != FC_OK);

    /* 9. 容量超限：键过长 / 节点爆池 / 字符串池爆 */
    static char big[16384];
    memset(big, 'k', sizeof big);
    memcpy(big, "^done,", 6);
    big[6 + 60] = '=';
    big[6 + 61] = '1';
    assert(fc_mi_parse_record(big, 6 + 63, &R) == FC_TOO_LARGE);
    {
        size_t p = 0;
        p += (size_t)sprintf(big + p, "^done,stack=[");
        for (int i = 0; i < 400; i++) p += (size_t)sprintf(big + p, "f%d,", i);
        p += (size_t)sprintf(big + p, "]");
        assert(fc_mi_parse_record(big, p, &R) == FC_TOO_LARGE);
    }
    assert(fc_mi_parse_record(big, FC_MI_MAX_LINE + 1, &R) == FC_TOO_LARGE);

    /* 10. 访问器兜底 */
    assert(fc_mi_number(&R, NULL, 7) == 7);
    rec("^done,x=\"abc\"");
    assert(fc_mi_number(&R, fc_mi_find(&R, &R.nodes[R.root], "x"), -3) == -3);
    fc_mi_text(&R, fc_mi_find(&R, &R.nodes[R.root], "missing"), buf, sizeof buf);
    assert(buf[0] == '\0');

    /* 11. 分帧：空行前缀 */
    size_t cons;
    fc_mi_frame f = fc_mi_frame_next("\n\n^done\n", 8, &cons, &R);
    assert(f == FC_MI_HAVE && cons == 8 && R.cls == FC_MI_RESULT);

    /* 12. 分帧：尾部不完整 */
    f = fc_mi_frame_next("^run", 4, &cons, &R);
    assert(f == FC_MI_NEED_MORE && cons == 0);
    f = fc_mi_frame_next("hello\n^ru", 9, &cons, &R);
    assert(f == FC_MI_NEED_MORE && cons == 6); /* 噪声行可先行丢弃 */

    /* 13. 分帧：无换行提示符（带尾随空白） */
    f = fc_mi_frame_next("(gdb) ", 6, &cons, &R);
    assert(f == FC_MI_HAVE && cons == 6 && R.cls == FC_MI_PROMPT);

    /* 14. 分帧：提示符与记录同行 */
    f = fc_mi_frame_next("(gdb) ^done\n", 12, &cons, &R);
    assert(f == FC_MI_HAVE && cons == 12 && R.cls == FC_MI_RESULT);

    /* 15. 分帧：CRLF 与逐单元推进 */
    const char *s = "^done\r\n(gdb)\r\n";
    f = fc_mi_frame_next(s, 14, &cons, &R);
    assert(f == FC_MI_HAVE && cons == 7 && R.cls == FC_MI_RESULT);
    f = fc_mi_frame_next(s + cons, 14 - cons, &cons, &R);
    assert(f == FC_MI_HAVE && cons == 7 && R.cls == FC_MI_PROMPT);

    /* 16. 分帧：超长行溢出 */
    memset(big, 'z', sizeof big);
    f = fc_mi_frame_next(big, FC_MI_MAX_LINE + 8, &cons, &R);
    assert(f == FC_MI_OVERFLOW);
    /* 带换行的超长行按噪声跳过，后续记录照常返回 */
    memcpy(big, "junk", 4);
    memset(big + 4, 'z', FC_MI_MAX_LINE);
    big[4 + FC_MI_MAX_LINE] = '\n';
    memcpy(big + 5 + FC_MI_MAX_LINE, "^done\n", 6);
    f = fc_mi_frame_next(big, 11 + FC_MI_MAX_LINE, &cons, &R);
    assert(f == FC_MI_HAVE && R.cls == FC_MI_RESULT);
    assert(cons == 11 + (size_t)FC_MI_MAX_LINE);

    /* 17. 转义 \n 不破坏分帧（源文本无真实换行） */
    const char *s2 = "~\"a\\nb\\\"c\"\n(gdb)";
    f = fc_mi_frame_next(s2, strlen(s2), &cons, &R);
    assert(f == FC_MI_HAVE && R.cls == FC_MI_CONSOLE);
    fc_mi_text(&R, &R.nodes[R.root], buf, sizeof buf);
    assert(!strcmp(buf, "a\nb\"c"));
    f = fc_mi_frame_next(s2 + cons, strlen(s2) - cons, &cons, &R);
    assert(f == FC_MI_HAVE && R.cls == FC_MI_PROMPT);

    printf("mi_parse_test: all assertions passed\n");
    return 0;
}
