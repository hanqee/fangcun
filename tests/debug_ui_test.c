/* 0103 第三批：debug_ui 层行为测试——假 gdb（/bin/sh 罐头脚本）驱动
   真实 worker 线程，覆盖预置断点、阶段推进、停止后重建、容器急展开
   全链（create→list→扫描→sizeof→渲染→伪数组→元素）、map 红黑树
   急展开只出摘要（STAGED）与点开后中序挂子级、值域惰性建 pair 子级，
   P-b 余段再覆盖 unordered_map 哈希单链与 deque 分段映射两条走链
   （含标量元素点开回填 var-create 值），以及停止收尾。
   不依赖真 gdb，也不触任何 cui 绘制路径。 */
#include "../src/debug_ui.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *FAKE_GDB =
    "#!/bin/sh\n"
    "printf '(gdb) \\n'\n"
    "printf '~\"faKe warning: console sink test\"\\n'\n"
    "while IFS= read -r line; do\n"
    "  tok=\"${line%% *}\"; cmd=\"${line#* }\"\n"
    "  case \"$cmd\" in\n"
    "    \"-gdb-exit\") printf '%s^done\\n' \"$tok\"; exit 0 ;;\n"
    "    \"-break-insert \"*)\n"
    "      echo \"$cmd\" >>\"$0.log\"\n"
    "      printf '=breakpoint-created,bkpt={number=\"1\",type=\"breakpoint\","
    "disp=\"keep\",enabled=\"y\",file=\"t.c\",line=\"7\",func=\"main\"}\\n'\n"
    "      printf '%s^done,bkpt={number=\"1\",file=\"t.c\",line=\"7\"}\\n(gdb) "
    "\\n' \"$tok\" ;;\n"
    "    \"-break-delete \"*)\n"
    "      printf '=breakpoint-deleted,id=\"1\"\\n%s^done\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-exec-run\")\n"
    "      printf '%s^done\\n' \"$tok\"\n"
    "      printf '*running,thread-id=\"all\"\\n'\n"
    "      printf '*stopped,reason=\"breakpoint-hit\",disp=\"keep\","
    "bkpt=\"1\",thread-id=\"1\",frame={level=\"0\",addr=\"0x100000f2c\","
    "func=\"main\",args=[],file=\"t.c\",line=\"7\"}\\n'\n"
    "      printf '(gdb) \\n' ;;\n"
    "    \"-stack-list-frames\")\n"
    "      printf '%s^done,stack=[frame={level=\"0\",func=\"main\",file=\"t.c\","
    "line=\"7\"}]\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-stack-list-variables \"*)\n"
    "      printf '%s^done,variables=[{name=\"v\",numchild=\"1\","
    "type=\"std::vector<int, std::allocator<int> >\",value=\"{...}\"},"
    "{name=\"i\",numchild=\"0\",type=\"int\",value=\"4\"},"
    "{name=\"m\",numchild=\"1\",type=\"std::map<int, int>\","
    "value=\"{...}\"},"
    "{name=\"um\",numchild=\"1\",type=\"std::unordered_map<int, int>\","
    "value=\"{...}\"},"
    "{name=\"dq\",numchild=\"1\",type=\"std::deque<int>\","
    "value=\"{...}\"}]\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-var-create nb\"*)\n"
    "      set -- $cmd\n"
    "      printf '%s^done,name=\"%s\",numchild=\"4\",value=\"{...}\","
    "type=\"std::_Rb_tree_node_base\"\\n(gdb) \\n' \"$tok\" \"$2\" ;;\n"
    "    \"-var-create \"*)\n"
    "      set -- $cmd\n"
    "      nc=1; vv='{...}'\n"
    "      case \"$4\" in\n"
    "        '\"v\"') t='std::vector<int, std::allocator<int> >'; "
    "eval \"kind_${2#dv}=vector\" ;;\n"
    "        '\"m\"') t='std::map<int, int>'; eval \"kind_${2#dv}=map\" ;;\n"
    "        '\"um\"') t='std::unordered_map<int, int>'; "
    "eval \"kind_${2#dv}=umap\" ;;\n"
    "        '\"dq\"') t='std::deque<int>'; eval \"kind_${2#dv}=deque\" ;;\n"
    "        *_Rb_tree_node*) t='std::pair<const int, int>'; "
    "eval \"kind_${2#dv}=pair\" ;;\n"
    "        *pair'<'const*) t='std::pair<const int, int>'; "
    "eval \"kind_${2#dv}=pair\" ;;\n"
    "        *'(int*)0x'*) t='int'; nc=0; vv='21' ;;\n"
    "        *) t='int' ;;\n"
    "      esac\n"
    "      printf '%s^done,name=\"%s\",numchild=\"%s\",value=\"%s\","
    "type=\"%s\"\\n(gdb) \\n' \"$tok\" \"$2\" \"$nc\" \"$vv\" \"$t\" ;;\n"
    "    \"-var-list-children \"*)\n"
    "      set -- $cmd\n"
    "      p=\"$3\"\n"
    "      case \"$p\" in\n"
    "        nb[0-9]*_*)\n"
    "          a=\"${p#*_}\"\n"
    "          case \"$a\" in\n"
    "            1000) l=0x2000; r=0x4000; pa=0x0 ;;\n"
    "            2000) l=0x0; r=0x0; pa=0x3000 ;;\n"
    "            3000) l=0x2000; r=0x4000; pa=0x1000 ;;\n"
    "            4000) l=0x0; r=0x0; pa=0x3000 ;;\n"
    "            *) l=0x0; r=0x0; pa=0x0 ;;\n"
    "          esac\n"
    "          printf '%s^done,numchild=\"4\",children=["
    "child={name=\"%s._M_color\",numchild=\"0\",value=\"1\","
    "type=\"std::_Rb_tree_color\"},"
    "child={name=\"%s._M_parent\",numchild=\"0\",value=\"%s\","
    "type=\"std::_Rb_tree_node_base *\"},"
    "child={name=\"%s._M_left\",numchild=\"0\",value=\"%s\","
    "type=\"std::_Rb_tree_node_base *\"},"
    "child={name=\"%s._M_right\",numchild=\"0\",value=\"%s\","
    "type=\"std::_Rb_tree_node_base *\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" \"$pa\" \"$p\" \"$l\" \"$p\" \"$r\" ;;\n"
    "        dv[0-9]*._M_t)\n"
    "          printf '%s^done,numchild=\"1\",children=["
    "child={name=\"%s._M_impl\",numchild=\"2\",value=\"{...}\","
    "type=\"std::_Rb_tree_impl\"}]\\n(gdb) \\n' \"$tok\" \"$p\" ;;\n"
    "        dv[0-9]*._M_t._M_impl)\n"
    "          printf '%s^done,numchild=\"2\",children=["
    "child={name=\"%s._M_header\",numchild=\"4\",value=\"{...}\","
    "type=\"std::_Rb_tree_node_base\"},"
    "child={name=\"%s._M_node_count\",numchild=\"0\",value=\"3\","
    "type=\"unsigned long\"}]\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" ;;\n"
    "        dv[0-9]*._M_header)\n"
    "          printf '%s^done,numchild=\"4\",children=["
    "child={name=\"%s._M_color\",numchild=\"0\",value=\"0\","
    "type=\"std::_Rb_tree_color\"},"
    "child={name=\"%s._M_parent\",numchild=\"0\",value=\"0x3000\","
    "type=\"std::_Rb_tree_node_base *\"},"
    "child={name=\"%s._M_left\",numchild=\"0\",value=\"0x2000\","
    "type=\"std::_Rb_tree_node_base *\"},"
    "child={name=\"%s._M_right\",numchild=\"0\",value=\"0x4000\","
    "type=\"std::_Rb_tree_node_base *\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" \"$p\" \"$p\" \"$p\" ;;\n"
    "        dv[0-9]*._M_h)\n"
    "          printf '%s^done,numchild=\"6\",children=["
    "child={name=\"%s._M_buckets\",numchild=\"0\",value=\"0x6000\","
    "type=\"__node_base_ptr\"},"
    "child={name=\"%s._M_bucket_count\",numchild=\"0\",value=\"13\","
    "type=\"unsigned long\"},"
    "child={name=\"%s._M_before_begin\",numchild=\"1\",value=\"{...}\","
    "type=\"std::__detail::_Hash_node_base\"},"
    "child={name=\"%s._M_element_count\",numchild=\"0\",value=\"5\","
    "type=\"unsigned long\"},"
    "child={name=\"%s._M_rehash_policy\",numchild=\"4\",value=\"{...}\","
    "type=\"std::_Rehash_policy\"},"
    "child={name=\"%s._M_single_bucket\",numchild=\"0\",value=\"0\","
    "type=\"__node_base_ptr\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" \"$p\" \"$p\" \"$p\" \"$p\" ;;\n"
    "        dv[0-9]*._M_start)\n"
    "          printf '%s^done,numchild=\"4\",children=["
    "child={name=\"%s._M_cur\",numchild=\"0\",value=\"0x8004\","
    "type=\"int *\"},"
    "child={name=\"%s._M_first\",numchild=\"0\",value=\"0x8000\","
    "type=\"int *\"},"
    "child={name=\"%s._M_last\",numchild=\"0\",value=\"0x8010\","
    "type=\"int *\"},"
    "child={name=\"%s._M_node\",numchild=\"0\",value=\"0x7000\","
    "type=\"int **\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" \"$p\" \"$p\" ;;\n"
    "        dv[0-9]*._M_finish)\n"
    "          printf '%s^done,numchild=\"4\",children=["
    "child={name=\"%s._M_cur\",numchild=\"0\",value=\"0xA008\","
    "type=\"int *\"},"
    "child={name=\"%s._M_first\",numchild=\"0\",value=\"0xA000\","
    "type=\"int *\"},"
    "child={name=\"%s._M_last\",numchild=\"0\",value=\"0xA010\","
    "type=\"int *\"},"
    "child={name=\"%s._M_node\",numchild=\"0\",value=\"0x7010\","
    "type=\"int **\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" \"$p\" \"$p\" ;;\n"
    "        *_M_impl)\n"
    "          pv=\"${p%._M_impl}\"; ki=0; eval \"ki=\\$kind_${pv#dv}\"\n"
    "          case \"$ki\" in\n"
    "            deque)\n"
    "              printf '%s^done,numchild=\"4\",children=["
    "child={name=\"%s._M_map\",numchild=\"0\",value=\"0x7000\","
    "type=\"int **\"},"
    "child={name=\"%s._M_map_size\",numchild=\"0\",value=\"8\","
    "type=\"size_t\"},"
    "child={name=\"%s._M_start\",numchild=\"4\",value=\"{...}\","
    "type=\"std::_Deque_iterator<int>\"},"
    "child={name=\"%s._M_finish\",numchild=\"4\",value=\"{...}\","
    "type=\"std::_Deque_iterator<int>\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" \"$p\" \"$p\" ;;\n"
    "            *)\n"
    "              printf '%s^done,numchild=\"2\",children=["
    "child={name=\"%s._M_start\",numchild=\"0\",value=\"0x555555559000\","
    "type=\"int *\"},"
    "child={name=\"%s._M_finish\",numchild=\"0\",value=\"0x555555559010\","
    "type=\"int *\"}]\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" ;;\n"
    "          esac ;;\n"
    "        dv[0-9]*)\n"
    "          kvar=\"kind_${p#dv}\"; kv=0; eval \"kv=\\$$kvar\"\n"
    "          case \"$kv\" in\n"
    "            map) printf '%s^done,numchild=\"1\",children=["
    "child={name=\"%s._M_t\",numchild=\"1\",value=\"{...}\","
    "type=\"std::_Rb_tree<int, std::pair<const int, int>, "
    "std::_Select1st<std::pair<const int, int> >, std::less<int> >\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" ;;\n"
    "            pair) printf '%s^done,numchild=\"2\",children=["
    "child={name=\"%s.first\",numchild=\"0\",value=\"7\",type=\"int\"},"
    "child={name=\"%s.second\",numchild=\"0\",value=\"8\",type=\"int\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" ;;\n"
    "            umap) printf '%s^done,numchild=\"1\",children=["
    "child={name=\"%s._M_h\",numchild=\"6\",value=\"{...}\","
    "type=\"std::_Hashtable<int, std::pair<const int, int> >\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" ;;\n"
    "            deque) printf '%s^done,numchild=\"1\",children=["
    "child={name=\"%s._M_impl\",numchild=\"4\",value=\"{...}\","
    "type=\"std::_Deque_impl<int>\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" ;;\n"
    "            *) printf '%s^done,numchild=\"1\",children=["
    "child={name=\"%s._M_impl\",numchild=\"2\",value=\"{...}\","
    "type=\"std::_Vector_impl\"}]\\n(gdb) \\n' \"$tok\" \"$p\" ;;\n"
    "          esac ;;\n"
    "        va[0-9]*)\n"
    "          printf '%s^done,numchild=\"4\",children=["
    "child={name=\"%s.[0]\",numchild=\"0\",value=\"10\",type=\"int\"},"
    "child={name=\"%s.[1]\",numchild=\"0\",value=\"11\",type=\"int\"},"
    "child={name=\"%s.[2]\",numchild=\"0\",value=\"12\",type=\"int\"},"
    "child={name=\"%s.[3]\",numchild=\"0\",value=\"13\",type=\"int\"}]"
    "\\n(gdb) \\n' \"$tok\" \"$p\" \"$p\" \"$p\" \"$p\" ;;\n"
    "        *) printf '%s^done,numchild=\"0\",children=[]\\n(gdb) \\n' \"$tok\" ;;\n"
    "      esac ;;\n"
    "    \"-data-evaluate-expression \\\"&\"*)\n"
    "      printf '%s^done,value=\"0x1000\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-data-evaluate-expression \\\"sizeof(void\"*)\n"
    "      printf '%s^done,value=\"8\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-data-evaluate-expression \\\"sizeof\"*)\n"
    "      printf '%s^done,value=\"4\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-data-evaluate-expression \\\"*((char\"*)\n"
    "      k=\"${cmd#* + }\"; k=\"${k%%)*}\"\n"
    "      case \"$k\" in\n"
    "        1) blk=\"0x9000\" ;;\n"
    "        *) blk=\"0xA000\" ;;\n"
    "      esac\n"
    "      printf '%s^done,value=\"%s\"\\n(gdb) \\n' \"$tok\" \"$blk\" ;;\n"
    "    \"-data-evaluate-expression \\\"*Hash_node_base\"*)\n"
    "      a=\"${cmd#*_Hash_node_base*0x}\"; a=\"${a%%)*}\"\n"
    "      case \"$a\" in\n"
    "        5000) nxt=\"0x5100\" ;;\n"
    "        5100) nxt=\"0x5200\" ;;\n"
    "        5200) nxt=\"0x5300\" ;;\n"
    "        5300) nxt=\"0x5400\" ;;\n"
    "        *) nxt=\"0x0\" ;;\n"
    "      esac\n"
    "      printf '%s^done,value=\"%s\"\\n(gdb) \\n' \"$tok\" \"$nxt\" ;;\n"
    "    \"-data-evaluate-expression \\\"dv\"*)\n"
    "      printf '%s^done,value=\"0x5000\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-data-evaluate-expression \"*)\n"
    "      printf '%s^done,value=\"4\"\\n(gdb) \\n' \"$tok\" ;;\n"
    "    \"-var-delete \"*)\n"
    "      printf '%s^done\\n(gdb) \\n' \"$tok\" ;;\n"
    "    *) printf '%s^done\\n(gdb) \\n' \"$tok\" ;;\n"
    "  esac\n"
    "done\n";

static fc_dbgui_view v;

/* 轮询快照直至条件成立（约 6 秒上限），超时打印现场再失败。 */
#define WAITV(cond)                                                        \
    do {                                                                   \
        int _k = 0;                                                        \
        int _ok = 0;                                                       \
        while (_k++ < 300) {                                               \
            fc_dbgui_read_view(&v);                                        \
            if (cond) { _ok = 1; break; }                                  \
            usleep(20000);                                                 \
        }                                                                  \
        if (!_ok) {                                                        \
            fprintf(stderr, "timeout: %s\n", #cond);                       \
            fprintf(stderr, "alive=%d phase=%d frames=%d nodes=%d "        \
                    "status=[%s]\n", v.alive, (int)v.phase,               \
                    v.frame_count, v.node_count, v.status);                \
            for (int _i = 0; _i < v.node_count; _i++)                      \
                fprintf(stderr, " node[%d] %s=%s type=[%s] key=%d "        \
                        "p=%d f=%d n=%d x=%d\n", _i, v.nodes[_i].label,    \
                        v.nodes[_i].value, v.nodes[_i].type,              \
                        v.nodes[_i].key, v.nodes[_i].parent,              \
                        v.nodes[_i].first, v.nodes[_i].next,              \
                        (int)v.nodes[_i].expandable);                      \
            exit(1);                                                       \
        }                                                                  \
    } while (0)

/* 0115 切③：统计假 gdb 收到的 -break-insert 条数（$0.log 由脚本自记）。 */
static int bp_log_count(const char *dir) {
    char p[1024];
    snprintf(p, sizeof p, "%s/fake-gdb-ui.sh.log", dir);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int n = 0;
    char ln[512];
    while (fgets(ln, sizeof ln, f))
        if (strstr(ln, "-break-insert ")) n++;
    fclose(f);
    return n;
}

static int find_node(const char *label) {
    for (int i = 0; i < v.node_count; i++)
        if (!strcmp(v.nodes[i].label, label)) return i;
    return -1;
}

static int count_children(int idx) {
    int n = 0;
    for (int c = v.nodes[idx].first; c >= 0; c = v.nodes[c].next) n++;
    return n;
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "/tmp";
    char script[1024], tpath[1024], exe[1024];
    snprintf(script, sizeof script, "%s/fake-gdb-ui.sh", dir);
    snprintf(tpath, sizeof tpath, "%s/t.c", dir);
    snprintf(exe, sizeof exe, "%s/prog", dir);
    FILE *f = fopen(script, "wb");
    assert(f);
    fputs(FAKE_GDB, f);
    fclose(f);
    assert(chmod(script, 0755) == 0);

    /* 1. 未启动：断点只入预置表；运行命令一律 FC_INVALID（0115 切②：登记带工作区） */
    assert(fc_dbgui_alive() == 0);
    assert(fc_dbgui_run() == FC_INVALID);
    assert(fc_dbgui_continue() == FC_INVALID);
    assert(fc_dbgui_step_over() == FC_INVALID);
    assert(fc_dbgui_step_into() == FC_INVALID);
    assert(fc_dbgui_toggle_breakpoint(dir, tpath, 7) == FC_OK);
    int bl[16];
    assert(fc_dbgui_bkpt_lines(dir, tpath, bl, 16) == 1 && bl[0] == 7);
    assert(fc_dbgui_bkpt_lines(dir, "/other/zz.c", bl, 16) == 0);

    /* 2. 启动→READY：预置断点自动下推；与预置表合并去重仍为 1 条。
       会话在途时再次启动 FC_CONFLICT。 */
    assert(fc_dbgui_start(script, exe, dir, dir) == FC_OK);
    assert(fc_dbgui_start(script, exe, dir, dir) == FC_CONFLICT);
    WAITV(v.phase == FC_DBG_READY);
    assert(fc_dbgui_bkpt_lines(dir, tpath, bl, 16) == 1 && bl[0] == 7);
    /* 0116（批次 C5）：启动横幅里那条 ~console 流进快照，UI 可读。 */
    assert(v.console_len > 0);
    assert(strstr(v.console, "faKe warning: console sink test") != NULL);

    /* 3. 运行→停在断点：调用栈入表、局部根重建（v 容器可展开、i 直显值） */
    assert(fc_dbgui_run() == FC_OK);
    WAITV(v.phase == FC_DBG_STOPPED && v.frame_count == 1 && v.node_count >= 2);
    assert(v.frames[0].level == 0 && !strcmp(v.frames[0].func, "main"));
    assert(v.frame_count == 1);
    assert(v.status[0]);
    int iv = find_node("i"), vv = find_node("v");
    assert(iv >= 0 && vv >= 0);
    assert(!strcmp(v.nodes[iv].value, "4"));
    assert(!v.nodes[iv].expandable);
    assert(v.nodes[vv].expandable);

    /* 4. 容器急展开全链：dv→_M_impl→叶子→sizeof(4)→渲染 size=4→va→4 元素 */
    int vc = vv;
    WAITV(strstr(v.nodes[vc].value, "size=4") != NULL &&
          count_children(vc) == 4);
    assert(v.tn[vc].flags & CUI_TREE_HAS_CHILDREN);

    /* 5. 折叠再展开：折叠只关开合态；展开已加载节点不再排队新任务 */
    assert(fc_dbgui_toggle_expand(v.nodes[vc].key) == FC_OK);
    fc_dbgui_read_view(&v);
    assert(count_children(vc) == 4); /* 折叠不清数据 */
    assert(fc_dbgui_toggle_expand(v.nodes[vc].key) == FC_OK);
    assert(fc_dbgui_toggle_expand(-999) != FC_OK);

    /* 5b. map 红黑树：急展开只到 STAGED（有 size 摘要、不预挂子级）；
       点开后按中序挂 [0][1][2]；再点开 [1] 走 value_field 惰性建
       varobj，pair 出 first/second */
    int mi;
    WAITV((mi = find_node("m")) >= 0 &&
          strstr(v.nodes[mi].value, "size=3") != NULL &&
          count_children(mi) == 0);
    assert(fc_dbgui_toggle_expand(v.nodes[mi].key) == FC_OK);
    WAITV((mi = find_node("m")) >= 0 && count_children(mi) == 3);
    int tn = v.nodes[mi].first;
    assert(!strcmp(v.nodes[tn].label, "[0]"));
    assert(!strcmp(v.nodes[tn].value, "{...}")); /* 待点开才出 pair 值 */
    assert(v.nodes[tn].expandable);
    tn = v.nodes[tn].next;
    assert(!strcmp(v.nodes[tn].label, "[1]"));
    int mid_key = v.nodes[tn].key;
    tn = v.nodes[tn].next;
    assert(!strcmp(v.nodes[tn].label, "[2]"));
    assert(v.nodes[v.nodes[mi].first].next >= 0 && tn >= 0);
    assert(fc_dbgui_toggle_expand(mid_key) == FC_OK);
    int fi, se;
    WAITV((fi = find_node("first")) >= 0 && !strcmp(v.nodes[fi].value, "7") &&
          (se = find_node("second")) >= 0 && !strcmp(v.nodes[se].value, "8"));

    /* 5c. unordered_map 哈希单链：急展开只到 STAGED（size＋桶数摘要、
       不预挂子级）；点开走 _M_before_begin 链挂 [0]..[4]；[2] 再点开
       经 _M_storage 值域 varobj 出 pair first/second */
    int um;
    WAITV((um = find_node("um")) >= 0 &&
          strstr(v.nodes[um].value, "size=5") != NULL &&
          strstr(v.nodes[um].value, "buckets=13") != NULL &&
          count_children(um) == 0);
    assert(v.nodes[um].expandable);
    assert(fc_dbgui_toggle_expand(v.nodes[um].key) == FC_OK);
    WAITV((um = find_node("um")) >= 0 && count_children(um) == 5);
    int un = v.nodes[um].first;
    assert(!strcmp(v.nodes[un].label, "[0]"));
    assert(!strcmp(v.nodes[un].value, "{...}"));
    assert(v.nodes[un].expandable);
    int u2 = v.nodes[un].next;
    u2 = v.nodes[u2].next; /* [2] */
    assert(!strcmp(v.nodes[u2].label, "[2]"));
    assert(v.nodes[u2].expandable);
    assert(fc_dbgui_toggle_expand(v.nodes[u2].key) == FC_OK);
    WAITV(count_children(u2) == 2 &&
          !strcmp(v.nodes[v.nodes[u2].first].label, "first") &&
          !strcmp(v.nodes[v.nodes[u2].first].value, "7") &&
          !strcmp(v.nodes[v.nodes[v.nodes[u2].first].next].label,
                  "second") &&
          !strcmp(v.nodes[v.nodes[v.nodes[u2].first].next].value, "8"));

    /* 5d. deque 分段映射：急展开 STAGED 出 size=9 摘要；点开按块走
       （跨块发 _M_map slot 求值取块基址）挂满 [0]..[8]；标量元素
       点开直接回填 var-create 回执值，无须子级往返 */
    int dq;
    WAITV((dq = find_node("dq")) >= 0 &&
          strstr(v.nodes[dq].value, "size=9") != NULL &&
          count_children(dq) == 0);
    assert(fc_dbgui_toggle_expand(v.nodes[dq].key) == FC_OK);
    WAITV((dq = find_node("dq")) >= 0 && count_children(dq) == 9);
    assert(!strcmp(v.nodes[v.nodes[dq].first].label, "[0]"));
    int dn = v.nodes[dq].first;
    while (v.nodes[dn].next >= 0) dn = v.nodes[dn].next;
    assert(!strcmp(v.nodes[dn].label, "[8]"));
    dn = v.nodes[dq].first;
    for (int k = 0; k < 5; k++) dn = v.nodes[dn].next;
    assert(!strcmp(v.nodes[dn].label, "[5]"));
    assert(!strcmp(v.nodes[dn].value, "{...}")); /* 未点开不出值 */
    assert(v.nodes[dn].expandable);
    assert(fc_dbgui_toggle_expand(v.nodes[dn].key) == FC_OK);
    WAITV(!strcmp(v.nodes[dn].value, "21") && !v.nodes[dn].expandable);

    /* 6. 切帧与断点切换（在会话上删预置断点，两侧同步移除） */
    assert(fc_dbgui_select_frame(0) == FC_OK);
    assert(fc_dbgui_toggle_breakpoint(dir, tpath, 7) == FC_OK);
    WAITV(fc_dbgui_bkpt_lines(dir, tpath, bl, 16) == 0);

    /* 7. 停止：worker 收尾线程退出；此后命令失效、预置表保留 */
    fc_dbgui_stop();
    WAITV(!v.alive);
    assert(fc_dbgui_alive() == 0);
    assert(fc_dbgui_run() == FC_INVALID);
    assert(fc_dbgui_toggle_breakpoint(dir, tpath, 9) == FC_OK);
    assert(fc_dbgui_bkpt_lines(dir, tpath, bl, 16) == 1 && bl[0] == 9);

    /* 8. 0115 切②③：跨工作区过滤与批量下推不丢。他工作区（/other/ws）
       与未归属（空 ws）各登记一条，本工作区（dir）同名 t.c 只见自己的；
       24 条 v.c 批量登记后一次 READY 波 ≤64 全部送达。 */
    char vpath[1024], f3[1024];
    int bl2[80];
    snprintf(vpath, sizeof vpath, "%s/v.c", dir);
    snprintf(f3, sizeof f3, "%s/lone.c", dir);
    assert(fc_dbgui_toggle_breakpoint("/other/ws", tpath, 5) == FC_OK);
    assert(fc_dbgui_toggle_breakpoint(NULL, f3, 3) == FC_OK);
    assert(fc_dbgui_bkpt_lines("/other/ws", tpath, bl2, 80) == 1 && bl2[0] == 5);
    assert(fc_dbgui_bkpt_lines(dir, tpath, bl2, 80) == 1 && bl2[0] == 9);
    assert(fc_dbgui_bkpt_lines("/third/ws", tpath, bl2, 80) == 0);
    assert(fc_dbgui_bkpt_lines(dir, f3, bl2, 80) == 1 && bl2[0] == 3);
    assert(fc_dbgui_bkpt_lines("/third/ws", f3, bl2, 80) == 1);
    for (int i = 1; i <= 24; i++) assert(fc_dbgui_toggle_breakpoint(dir, vpath, i) == FC_OK);
    int sent_before = bp_log_count(dir);
    assert(fc_dbgui_start(script, exe, dir, dir) == FC_OK);
    WAITV(v.phase == FC_DBG_READY);
    /* 波内可见：t.c@9 ＋ lone.c@3（未归属全局可见）＋ v.c×24 ＝ 26；
       他工作区 t.c@5 不下发。worker 20ms/拍逐条发，等日志到位。 */
    WAITV(bp_log_count(dir) == sent_before + 26);
    assert(bp_log_count(dir) == sent_before + 26);
    fc_dbgui_stop();
    WAITV(!v.alive);

    printf("debug_ui_test: all assertions passed\n");
    return 0;
}
