/* 0103：调试会话层行为等价测试——假 gdb（/bin/sh 罐头脚本）驱动，
   不依赖真 gdb；断言覆盖 READY/断点回填/运行停止/栈与局部表/varobj
   展开与 stl_render 衔接/删除/终止。 */
#include "../src/debugger.h"
#include "../src/stl_render.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *FAKE_GDB =
    "#!/bin/sh\n"
    "printf '(gdb) \\n'\n"
    "while IFS= read -r line; do\n"
    "  tok=\"${line%% *}\"; cmd=\"${line#* }\"\n"
    "  case \"$cmd\" in\n"
    "    \"-gdb-exit\") printf '%s^done\\n' \"$tok\"; exit 0 ;;\n"
    "    \"-break-insert t.c:9\")\n"
    "      printf '%s^error,msg=\"No symbol table is loaded.  Use the "
    "\\\\\"file\\\\\" command.\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-break-insert \"*)\n"
    "      printf '=breakpoint-created,bkpt={number=\"1\",type=\"breakpoint\","
    "disp=\"keep\",enabled=\"y\",file=\"t.c\",line=\"7\",func=\"main\"}\\n'\n"
    "      printf '%s^done,bkpt={number=\"1\",file=\"t.c\",line=\"7\"}\\n(gdb) "
    "\\n' \"$tok\" ;;\n"
    "    \"-break-delete \"*)\n"
    "      printf '=breakpoint-deleted,id=\"1\"\\n%s^done\\n(gdb) \\n' \"$tok\""
    " ;;\n"
    "    \"-exec-run\")\n"
    "      printf '%s^done\\n' \"$tok\"\n"
    "      printf '*running,thread-id=\"all\"\\n'\n"
    "      printf '~\"Breakpoint 1, main () at t.c:7\\\\n\"\\n'\n"
    "      printf '*stopped,reason=\"breakpoint-hit\",disp=\"keep\","
    "bkpt=\"1\",thread-id=\"1\",frame={level=\"0\",addr=\"0x100000f2c\","
    "func=\"main\",args=[],file=\"t.c\",line=\"7\"}\\n'\n"
    "      printf '(gdb) \\n' ;;\n"
    "    \"-stack-list-frames\")\n"
    "      printf '%s^done,stack=[frame={level=\"0\",func=\"main\",file=\"t.c\","
    "line=\"7\"},frame={level=\"1\",func=\"start\",file=\"\",line=\"0\"}]"
    "\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-stack-list-variables \"*)\n"
    "      printf '%s^done,variables=[{name=\"i\",numchild=\"0\",type=\"int\","
    "value=\"4\"},{name=\"p\",type=\"int *\",value=\"<unavailable>\"}]"
    "\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-var-create \"*)\n"
    "      printf '%s^done,name=\"v0\",numchild=\"1\",value=\"{...}\","
    "type=\"std::vector<int, std::allocator<int> >\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-var-list-children --all-values v0\")\n"
    "      printf '%s^done,numchild=\"1\",children=[child={name=\"v0._M_impl\","
    "numchild=\"2\",value=\"{...}\",type=\"std::_Vector_impl\"}]\\n(gdb) \\n'"
    " \"$tok\" ;;\n"
    "    \"-var-list-children --all-values v0._M_impl\")\n"
    "      printf '%s^done,numchild=\"2\",children=["
    "child={name=\"v0._M_impl._M_start\",numchild=\"0\",value="
    "\"0x555555559000\",type=\"int *\"},"
    "child={name=\"v0._M_impl._M_finish\",numchild=\"0\",value="
    "\"0x555555559010\",type=\"int *\"}]\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-var-delete \"*)\n"
    "      printf '%s^done\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-data-evaluate-expression \"*sizeof*)\n"
    "      printf '%s^done,value=\"4\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-data-evaluate-expression \"*boom*)\n"
    "      printf '%s^error,msg=\"No symbol \\\\\"boom\\\\\" in current context.\""
    "\\n(gdb) \\n' \"$tok\" ;;\n"
    "    *) printf '%s^done\\n(gdb) \\n' \"$tok\" ;;\n"
    "  esac\n"
    "done\n";

#define WAIT(s, cond)                                            \
    do {                                                         \
        int _k = 0;                                              \
        while (!(cond) && _k++ < 300) {                          \
            fc_debug_pump(s);                                    \
            if (!(cond)) usleep(20000);                          \
        }                                                        \
        if (!(cond)) {                                           \
            fprintf(stderr, "timeout: %s\n", #cond);             \
            fprintf(stderr, "phase=%d out=%d kind=%d q=%d "      \
                    "send=%d stream=[%.*s]\n", (int)(s)->st.phase,\
                    (s)->out_token, (s)->out_kind, (s)->q_len,   \
                    (s)->send_off, (int)(s)->stream_len,         \
                    (s)->stream);                                 \
            exit(1);                                             \
        }                                                        \
    } while (0)

static const fc_debug_varobj *varo_get(const fc_debug_session *s,
                                       const char *name) {
    for (int i = 0; i < s->st.varo_count; i++)
        if (!strcmp(s->st.varos[i].name, name)) return &s->st.varos[i];
    return NULL;
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "/tmp";
    char script[1024];
    snprintf(script, sizeof script, "%s/fake-gdb.sh", dir);
    FILE *f = fopen(script, "wb");
    assert(f);
    fputs(FAKE_GDB, f);
    fclose(f);
    assert(chmod(script, 0755) == 0);

    static fc_debug_session s;

    /* 1. 启动：假 gdb 首行即提示 → READY */
    assert(fc_debug_start(&s, script, NULL, dir) == FC_OK);
    assert(s.st.phase == FC_DBG_STARTING);
    WAIT(&s, s.st.phase == FC_DBG_READY);

    /* 2. 断点：本地 pending → 通知回填 gdb 号 */
    assert(fc_debug_breakpoint(&s, "t.c", 7) == FC_OK);
    assert(s.st.bkpt_count == 1);
    assert(s.st.bkpts[0].pending == 1 && s.st.bkpts[0].number == -1);
    WAIT(&s, s.st.bkpts[0].number == 1 && s.st.bkpts[0].pending == 0);
    assert(!strcmp(s.st.bkpts[0].file, "t.c"));
    assert(s.st.bkpts[0].line == 7);

    /* 3. 运行到断点：STOPPED＋停止原因＋顶帧＋控制台 */
    assert(fc_debug_run(&s) == FC_OK);
    WAIT(&s, s.st.phase == FC_DBG_STOPPED);
    assert(!strcmp(s.st.stop_reason, "breakpoint-hit"));
    assert(s.st.stop_bkpt == 1);
    assert(s.st.frame_count == 1);
    assert(!strcmp(s.st.frames[0].func, "main"));
    assert(s.st.frames[0].line == 7);
    WAIT(&s, strstr(s.st.console, "Breakpoint 1") != NULL);
    assert(s.out_token == -1); /* 执行命令随 *stopped 终结 */

    /* 4. 调用栈刷新：两帧入表 */
    assert(fc_debug_refresh_stack(&s) == FC_OK);
    WAIT(&s, s.st.frame_count == 2);
    assert(!strcmp(s.st.frames[1].func, "start"));
    assert(s.st.frames[1].level == 1);

    /* 5. 局部变量表 */
    assert(fc_debug_refresh_locals(&s, 0) == FC_OK);
    WAIT(&s, s.st.var_count == 2);
    assert(!strcmp(s.st.vars[0].name, "i"));
    assert(!strcmp(s.st.vars[0].value, "4"));
    assert(!strcmp(s.st.vars[1].value, "<unavailable>"));

    /* 5b. varobj 展开链：create → 子级 → 叶子 → stl_render 衔接 → 级联删除 */
    assert(fc_debug_var_create(&s, "v0", "v") == FC_OK);
    WAIT(&s, varo_get(&s, "v0") != NULL);
    assert(varo_get(&s, "v0")->numchild == 1);
    assert(!strcmp(varo_get(&s, "v0")->type,
                   "std::vector<int, std::allocator<int> >"));
    assert(fc_debug_var_children(&s, "v0") == FC_OK);
    WAIT(&s, varo_get(&s, "v0._M_impl") != NULL);
    assert(!strcmp(varo_get(&s, "v0._M_impl")->value, "{...}"));
    assert(fc_debug_var_children(&s, "v0._M_impl") == FC_OK);
    WAIT(&s, varo_get(&s, "v0._M_impl._M_finish") != NULL);
    assert(varo_get(&s, "v0._M_impl")->numchild == 2); /* 结果无父名走 focus 回填 */
    assert(!strcmp(varo_get(&s, "v0._M_impl._M_start")->value, "0x555555559000"));

    /* §十一衔接：把 varobj 表行直接喂渲染层，得到伪数组表达式 */
    fc_stl_member rows[2];
    const fc_debug_varobj *a = varo_get(&s, "v0._M_impl._M_start");
    const fc_debug_varobj *b = varo_get(&s, "v0._M_impl._M_finish");
    snprintf(rows[0].name, sizeof rows[0].name, "%s", a->name);
    snprintf(rows[0].value, sizeof rows[0].value, "%s", a->value);
    snprintf(rows[1].name, sizeof rows[1].name, "%s", b->name);
    snprintf(rows[1].value, sizeof rows[1].value, "%s", b->value);
    fc_stl_view view;
    assert(fc_stl_render(varo_get(&s, "v0")->type, rows, 2, 4, 0, &view) == FC_OK);
    assert(view.kind == FC_STL_VECTOR && view.ok == 1 && view.count == 4);
    assert(!strcmp(view.summary, "size=4"));
    assert(!strcmp(view.expr, "*(int*)0x555555559000 @ 4"));

    /* 伪数组可再作为 varobj 送出（表达式字符集校验通过、入队成功）。
       假 gdb 对任何 -var-create 都回显 v0 行，故以队列排空为完成判据。 */
    assert(fc_debug_var_create(&s, "va", view.expr) == FC_OK);
    WAIT(&s, s.out_token == -1 && s.q_len == 0);

    /* 5c. 标量求值：成功落 eval_value／^error 置 3；非法表达式拒收 */
    assert(fc_debug_eval(&s, "sizeof(int)") == FC_OK);
    assert(s.st.eval_state == 1);
    WAIT(&s, s.st.eval_state == 2);
    assert(!strcmp(s.st.eval_value, "4"));
    assert(fc_debug_eval(&s, "boom(x)") == FC_OK);
    WAIT(&s, s.st.eval_state == 3);
    assert(fc_debug_eval(&s, "a\"b") == FC_INVALID);
    assert(fc_debug_eval(&s, "") == FC_INVALID);

    assert(fc_debug_var_delete(&s, "v0") == FC_OK);
    assert(s.st.varo_count == 0); /* 后代行级联移除 */

    /* 非法参数：名含空白／表达式含引号 */
    assert(fc_debug_var_create(&s, "a b", "v") == FC_INVALID);
    assert(fc_debug_var_create(&s, "a", "v\"x") == FC_INVALID);
    assert(fc_debug_var_children(&s, "") == FC_INVALID);

    /* 6. 删除断点：通知驱动移除 */
    assert(fc_debug_delete_breakpoint(&s, "t.c", 7) == FC_OK);
    WAIT(&s, s.st.bkpt_count == 0);

    /* 6b. 0111（0005 §10.4）：产物无调试信息——break-insert 收到
       "No symbol table" ^error 时 no_symbols 置位（UI 持续提示）；
       本地断点保留在 pending 表，红点意图不丢。 */
    assert(fc_debug_breakpoint(&s, "t.c", 9) == FC_OK);
    assert(s.st.no_symbols == 0);
    WAIT(&s, s.st.no_symbols == 1);
    assert(s.st.bkpt_count == 1);
    assert(s.st.bkpts[0].pending == 1 && s.st.bkpts[0].number == -1);

    /* 7. 终止：-gdb-exit 后进程退出 → EXITED */
    fc_debug_terminate(&s);
    WAIT(&s, s.st.phase == FC_DBG_EXITED);
    fc_debug_close(&s);
    assert(s.st.phase == FC_DBG_IDLE && !s.proc);

    /* 8. 未启动会话调用命令一律 FC_INVALID */
    assert(fc_debug_run(&s) == FC_INVALID);
    assert(fc_debug_breakpoint(&s, "t.c", 3) == FC_INVALID);

    /* 9. gdb 缺失：POSIX 以退出码 127 呈现为 FAILED；Windows 预检直接失败 */
    fc_result r = fc_debug_start(&s, "/nonexistent/dir/gdb-xyz", NULL, dir);
    assert(r == FC_OK || r == FC_TOOL_MISSING);
    WAIT(&s, s.st.phase == FC_DBG_FAILED);
    fc_debug_close(&s);

    /* 10. 命令队满：FC_CONFLICT（不 pump，队列填满后拒绝） */
    assert(fc_debug_start(&s, script, NULL, dir) == FC_OK);
    WAIT(&s, s.st.phase == FC_DBG_READY);
    for (int i = 0; i < FC_DBG_CMDQ; i++)
        assert(fc_debug_breakpoint(&s, "t.c", 7) == FC_OK);
    assert(fc_debug_breakpoint(&s, "t.c", 7) == FC_CONFLICT);
    fc_debug_kill(&s); /* kill 后 pump 应把状态收敛到 EXITED */
    fc_debug_pump(&s);
    assert(s.st.phase == FC_DBG_EXITED);
    fc_debug_close(&s);

    printf("debugger_test: all assertions passed\n");
    return 0;
}
