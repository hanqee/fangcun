/* 0103（§十一）：STL 渲染层罐头测试——固定类型串＋固定成员行，
   不依赖 gdb 与进程；覆盖识别、四类容器渲染与全部回落路径。 */
#include "../src/stl_render.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void row(fc_stl_member *m, const char *name, const char *value) {
    snprintf(m->name, sizeof m->name, "%s", name);
    snprintf(m->value, sizeof m->value, "%s", value);
}

int main(void) {
    char e1[FC_STL_TYPE_ARG], e2[FC_STL_TYPE_ARG];

    /* ---- 类型识别 ---- */
    assert(fc_stl_classify("std::vector<int, std::allocator<int> >", e1,
                           sizeof e1, e2, sizeof e2) == FC_STL_VECTOR);
    /* 契约即"前两个顶层实参"：vector 的第二个是 allocator，渲染层不用 */
    assert(!strcmp(e1, "int") && !strcmp(e2, "std::allocator<int>"));

    assert(fc_stl_classify("const std::vector<unsigned char>", e1, sizeof e1,
                           e2, sizeof e2) == FC_STL_VECTOR);
    assert(!strcmp(e1, "unsigned char"));

    /* 嵌套模板：深度计数切分，不被内层逗号劈开 */
    assert(fc_stl_classify("std::vector<std::pair<int, int> >", e1, sizeof e1,
                           e2, sizeof e2) == FC_STL_VECTOR);
    assert(!strcmp(e1, "std::pair<int, int>"));

    /* C++11 收尾 >> 形态 */
    assert(fc_stl_classify("std::vector<std::vector<char>>", e1, sizeof e1,
                           e2, sizeof e2) == FC_STL_VECTOR);
    assert(!strcmp(e1, "std::vector<char>"));

    assert(fc_stl_classify("std::string", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_STRING);
    assert(!strcmp(e1, "char"));

    assert(fc_stl_classify("std::__cxx11::basic_string<char, "
                           "std::char_traits<char>, std::allocator<char> >",
                           e1, sizeof e1, e2, sizeof e2) == FC_STL_STRING);
    assert(!strcmp(e1, "char"));

    assert(fc_stl_classify("struct std::basic_string<wchar_t, "
                           "std::char_traits<wchar_t>, "
                           "std::allocator<wchar_t> >",
                           e1, sizeof e1, e2, sizeof e2) == FC_STL_STRING);
    assert(!strcmp(e1, "wchar_t"));

    assert(fc_stl_classify("std::map<std::string, int, std::less<std::string>, "
                           "std::allocator<std::pair<const std::string, int> > >",
                           e1, sizeof e1, e2, sizeof e2) == FC_STL_MAP);
    assert(!strcmp(e1, "std::string") && !strcmp(e2, "int"));

    assert(fc_stl_classify("std::set<int>", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_SET);
    assert(!strcmp(e1, "int"));
    assert(fc_stl_classify("std::multimap<char, int>", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_MAP);
    assert(fc_stl_classify("std::multiset<int>", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_SET);

    assert(fc_stl_classify("std::pair<int, std::vector<char, "
                           "std::allocator<char> > >",
                           e1, sizeof e1, e2, sizeof e2) == FC_STL_PAIR);
    assert(!strcmp(e1, "int") && !strcmp(e2, "std::vector<char, "
                                            "std::allocator<char> >"));

    assert(fc_stl_classify("std::unique_ptr<Foo, std::default_delete<Foo> >",
                           e1, sizeof e1, e2, sizeof e2) == FC_STL_UNIQUE_PTR);
    assert(!strcmp(e1, "Foo"));
    assert(fc_stl_classify("class std::shared_ptr<int>", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_SHARED_PTR);
    assert(!strcmp(e1, "int"));

    /* 不识别一律 NONE（含 unordered 家族——本批不渲染） */
    assert(fc_stl_classify("int", e1, sizeof e1, e2, sizeof e2) == FC_STL_NONE);
    assert(fc_stl_classify("int *", e1, sizeof e1, e2, sizeof e2) == FC_STL_NONE);
    assert(fc_stl_classify("MyStruct", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_NONE);
    assert(fc_stl_classify("myvector<int>", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_NONE);
    assert(fc_stl_classify("std::vector", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_NONE);
    assert(fc_stl_classify("std::unordered_map<int, int>", e1, sizeof e1, e2,
                           sizeof e2) == FC_STL_NONE);
    assert(fc_stl_classify(NULL, e1, sizeof e1, e2, sizeof e2) == FC_STL_NONE);

    /* ---- vector 渲染 ---- */
    fc_stl_member vr[2];
    fc_stl_view v;
    row(&vr[0], "v._M_impl._M_start", "0x1000");
    row(&vr[1], "v._M_impl._M_finish", "0x1018");
    assert(fc_stl_render("std::vector<int, std::allocator<int> >", vr, 2, 8,
                         &v) == FC_OK);
    assert(v.kind == FC_STL_VECTOR && v.ok == 1 &&
           v.expand == FC_STL_ARRAY_EXPR);
    assert(!strcmp(v.summary, "size=3"));
    assert(!strcmp(v.expr, "*(int*)0x1000 @ 3"));
    assert(v.count == 3 && !v.truncated);

    /* 空容器：ok 但无表达式 */
    row(&vr[1], "v._M_impl._M_finish", "0x1000");
    assert(fc_stl_render("std::vector<int>", vr, 2, 4, &v) == FC_OK);
    assert(v.ok == 1 && v.count == 0 && v.expr[0] == 0 &&
           !strcmp(v.summary, "size=0"));
    row(&vr[1], "v._M_impl._M_finish", "0x1018");

    /* 元素 sizeof 未知 / 指针倒挂 / 缺字段 / vector<bool>：回落 */
    assert(fc_stl_render("std::vector<int>", vr, 2, 0, &v) == FC_OK);
    assert(v.ok == 0 && v.expand == FC_STL_RAW);
    row(&vr[1], "v._M_impl._M_finish", "0xF00");
    assert(fc_stl_render("std::vector<int>", vr, 2, 4, &v) == FC_OK);
    assert(v.ok == 0);
    row(&vr[1], "v._M_impl._M_finish", "0x1018");
    assert(fc_stl_render("std::vector<int>", vr, 1, 4, &v) == FC_OK);
    assert(v.ok == 0); /* 只有 _M_start */
    assert(fc_stl_render("std::vector<bool>", vr, 2, 1, &v) == FC_OK);
    assert(v.ok == 0); /* 位压缩特化 */

    /* 展开上限截断 */
    row(&vr[1], "v._M_impl._M_finish", "0x1F40");     /* (0x1F40-0x1000)/4 = 976 */
    assert(fc_stl_render("std::vector<int>", vr, 2, 4, &v) == FC_OK);
    assert(v.ok == 1 && v.count == 976 && !v.truncated);
    row(&vr[1], "v._M_impl._M_finish", "0x5000"); /* 16384/4 = 4096 个元素 */
    assert(fc_stl_render("std::vector<int>", vr, 2, 4, &v) == FC_OK);
    assert(v.truncated == 1 && v.count == FC_STL_MAX_EXPAND);
    assert(!strcmp(v.expr, "*(int*)0x1000 @ 1024"));
    assert(!strcmp(v.summary, "size=4096"));

    /* 成员行不带前缀也能查到（末段匹配） */
    fc_stl_member bare[2];
    row(&bare[0], "_M_start", "0x1000");
    row(&bare[1], "_M_finish", "0x1008");
    assert(fc_stl_render("std::vector<int>", bare, 2, 4, &v) == FC_OK);
    assert(v.ok == 1 && v.count == 2);

    /* 嵌套元素类型的伪数组表达式原样带出 */
    fc_stl_member pr2[2];
    row(&pr2[0], "pv._M_start", "0x40");
    row(&pr2[1], "pv._M_finish", "0x58");
    assert(fc_stl_render("std::vector<std::pair<int, int> >", pr2, 2, 8,
                         &v) == FC_OK);
    assert(!strcmp(v.expr, "*(std::pair<int, int>*)0x40 @ 3"));

    /* ---- string 渲染（SSO 与堆同一公式） ---- */
    fc_stl_member sr[2];
    row(&sr[0], "s._M_dataplus._M_p", "0x2000");
    row(&sr[1], "s._M_string_length", "5");
    assert(fc_stl_render("std::string", sr, 2, 0, &v) == FC_OK);
    assert(v.kind == FC_STL_STRING && v.ok == 1 &&
           v.expand == FC_STL_ARRAY_EXPR);
    assert(!strcmp(v.summary, "length=5"));
    assert(!strcmp(v.expr, "*(char*)0x2000 @ 5"));
    assert(v.count == 5);

    assert(fc_stl_render("std::basic_string<wchar_t, std::char_traits<wchar_t>, "
                         "std::allocator<wchar_t> >",
                         sr, 2, 0, &v) == FC_OK);
    assert(!strcmp(v.expr, "*(wchar_t*)0x2000 @ 5"));

    /* 空串：length=0，count=0，无表达式 */
    row(&sr[1], "s._M_string_length", "0");
    assert(fc_stl_render("std::string", sr, 2, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.count == 0 && v.expr[0] == 0);
    row(&sr[1], "s._M_string_length", "5");

    /* 值不可得：回落 */
    row(&sr[0], "s._M_dataplus._M_p", "<unavailable>");
    assert(fc_stl_render("std::string", sr, 2, 0, &v) == FC_OK);
    assert(v.ok == 0);

    /* ---- pair ---- */
    fc_stl_member nr[1];
    row(&nr[0], "q.first", "3");
    assert(fc_stl_render("std::pair<int, int>", nr, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.expand == FC_STL_CHILDREN && v.count == 2);

    /* ---- unique_ptr / shared_ptr ---- */
    fc_stl_member ur[1];
    row(&ur[0], "u._M_t._M_t._M_impl._M_head_ptr", "0x3000");
    assert(fc_stl_render("std::unique_ptr<Foo, std::default_delete<Foo> >",
                         ur, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.expand == FC_STL_ARRAY_EXPR && v.count == 1);
    assert(!strcmp(v.expr, "*(Foo*)0x3000"));

    row(&ur[0], "u._M_t._M_t._M_impl._M_head_ptr", "0x0");
    assert(fc_stl_render("std::unique_ptr<Foo>", ur, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.count == 0 && !strcmp(v.summary, "empty"));

    fc_stl_member hr[1];
    row(&hr[0], "p._M_ptr", "0x4000");
    assert(fc_stl_render("std::shared_ptr<int>", hr, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && !strcmp(v.expr, "*(int*)0x4000"));
    row(&hr[0], "p._M_ptr", "(nil)");
    assert(fc_stl_render("std::shared_ptr<int>", hr, 1, 0, &v) == FC_OK);
    assert(v.ok == 0); /* (nil) 不是可解析的 0：宁回落不误读 */

    /* ---- map/set：规模摘要＋红黑树中序模式（P-b） ---- */
    fc_stl_member mr[1];
    row(&mr[0], "m._M_t._M_impl._M_node_count", "4");
    assert(fc_stl_render("std::map<std::string, int>", mr, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.expand == FC_STL_RB_WALK &&
           !strcmp(v.summary, "size=4") && v.count == 4 && !v.truncated);
    assert(!strcmp(v.expr, "std::pair<const std::string, int>"));
    row(&mr[0], "s._M_t._M_impl._M_node_count", "70");
    assert(fc_stl_render("std::set<int>", mr, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.expand == FC_STL_RB_WALK &&
           v.count == FC_STL_RB_MAX_NODES && v.truncated == 1);
    assert(!strcmp(v.expr, "int"));
    row(&mr[0], "e._M_t._M_impl._M_node_count", "0");
    assert(fc_stl_render("std::map<int, int>", mr, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.expand == FC_STL_RAW && v.count == 0 &&
           !strcmp(v.summary, "size=0"));
    /* 模板实参解析不出来：只出摘要，不配中序 */
    row(&mr[0], "x._M_t._M_impl._M_node_count", "2");
    assert(fc_stl_render("std::map<>", mr, 1, 0, &v) == FC_OK);
    assert(v.ok == 1 && v.expand == FC_STL_RAW && v.expr[0] == 0);
    assert(fc_stl_render("std::set<int>", NULL, 0, 0, &v) == FC_OK);
    assert(v.ok == 0); /* 无成员行：回落 */

    /* ---- 红黑树导航/取值表达式构造 ---- */
    char rb[FC_STL_EXPR_CAP];
    fc_stl_rb_node_expr(0x5555abcdef0ULL, rb, sizeof rb);
    assert(!strcmp(rb, "*(std::_Rb_tree_node_base*)0x5555abcdef0"));
    assert(fc_stl_rb_value_expr("std::pair<const int, int>", 0x1000, rb,
                                sizeof rb));
    assert(!strcmp(rb, "((std::_Rb_tree_node<std::pair<const int, int> >*)"
                       "0x1000)->_M_value_field"));
    assert(!fc_stl_rb_value_expr("", 0x1000, rb, sizeof rb));
    assert(!fc_stl_rb_value_expr(NULL, 0x1000, rb, sizeof rb));
    char tiny[8];
    assert(!fc_stl_rb_value_expr("int", 0x1000, tiny, sizeof tiny) &&
           !tiny[0]);

    /* ---- 未识别类型与参数防护 ---- */
    assert(fc_stl_render("int", NULL, 0, 0, &v) == FC_OK);
    assert(v.kind == FC_STL_NONE && v.ok == 0 && v.expand == FC_STL_RAW);
    assert(fc_stl_render(NULL, NULL, 0, 0, &v) == FC_INVALID);
    assert(fc_stl_render("int", NULL, 0, 0, NULL) == FC_INVALID);
    assert(fc_stl_render("int", NULL, -1, 0, &v) == FC_INVALID);
    assert(fc_stl_render("int", NULL, 3, 0, &v) == FC_INVALID); /* 有计数无行数 */

    printf("stl_render_test: all assertions passed\n");
    return 0;
}
