/* 门禁②（决策 0002）：agent_test/agent_img_test 的断言语义在 Adam 后端等价复现。
   经 fc_agent_adam_llm_hook 注入假 LLM，全部走真实 fc_agent_* 公开 API，
   免网络；SSE 原始行解析归 Adam 内部，不再由本层测试覆盖。
   仅 AGENT_BACKEND=adam 时可构建（agent_adam.o＋vendor 对象＋framework）。 */
#include "../src/agent.h"
#include "../third_party/adam/src/adam.h"
#include "../third_party/adam/src/arena.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void fc_agent_adam_llm_hook(adam_llm_fn fn, void *ctx);

/* ---- 假 LLM：脚本化回复＋逐调用快照 ---- */

static int g_script; /* 0＝纯文本；1＝首次提议 ide_read_file，之后纯文本 */
static int g_calls;
static const char *g_text = "plain reply";
static char g_long[301]; /* trim 用例的长回复 */

static int snap_count, snap_ntools, snap_sys, snap_head, snap_last_role,
           snap_last_attach, snap_att_types[8];
static size_t snap_att_len[8];
static char snap_last_content[256];
static int snap_prev_role, snap_prev_tcalls;
static char snap_prev_tname[64], snap_prev_targs[512];

static adam_llm_response_t mock_llm(void *ctx, arena_t *a, const adam_message_t *msgs,
                                    size_t n, const adam_tool_def_t *tools, size_t ntools) {
    adam_llm_response_t r;
    (void)ctx; (void)tools;
    memset(&r, 0, sizeof r);
    memset(&snap_att_types[0], 0, sizeof snap_att_types);
    g_calls++;
    snap_count = (int)n;
    snap_ntools = (int)ntools;
    snap_sys = n > 0 && msgs[0].role == ADAM_ROLE_SYSTEM;
    snap_head = n > 1 ? (int)msgs[1].role : -1;
    if (n > 0) {
        const adam_message_t *m = &msgs[n - 1];
        snap_last_role = (int)m->role;
        snprintf(snap_last_content, sizeof snap_last_content, "%s",
                 m->content ? m->content : "");
        snap_last_attach = (int)m->attachment_count;
        for (size_t i = 0; i < m->attachment_count && i < 8; i++) {
            snap_att_types[i] = (int)m->attachments[i].type;
            snap_att_len[i] = m->attachments[i].data_len;
        }
    } else {
        snap_last_role = -1;
        snap_last_attach = 0;
    }
    snap_prev_role = n > 1 ? (int)msgs[n - 2].role : -1;
    snap_prev_tcalls = n > 1 ? (int)msgs[n - 2].tool_call_count : 0;
    snap_prev_tname[0] = snap_prev_targs[0] = 0;
    if (n > 1 && msgs[n - 2].tool_call_count > 0) {
        snprintf(snap_prev_tname, sizeof snap_prev_tname, "%s",
                 msgs[n - 2].tool_calls[0].name ? msgs[n - 2].tool_calls[0].name : "");
        snprintf(snap_prev_targs, sizeof snap_prev_targs, "%s",
                 msgs[n - 2].tool_calls[0].arguments_json ? msgs[n - 2].tool_calls[0].arguments_json : "");
    }
    r.error = ADAM_OK;
    if (g_script == 1 && g_calls == 1) {
        r.tool_calls = arena_alloc(a, sizeof(adam_tool_call_t));
        r.tool_calls[0].id = arena_strdup(a, "c1");
        r.tool_calls[0].name = arena_strdup(a, "ide_read_file");
        r.tool_calls[0].arguments_json = arena_strdup(a, "{\"path\":\"main.c\"}");
        r.tool_call_count = 1;
    } else {
        r.content = arena_strdup(a, g_text ? g_text : "ok");
    }
    return r;
}

/* ---- 事件收取：FIFO 残留队列，与 smoke 同构 ---- */

static fc_agent_event fifo[2048];
static int fifo_head, fifo_tail;

static int wait_for(fc_agent_session *s, fc_agent_event_type type, fc_agent_event *got) {
    for (int round = 0; round < 3000; round++) {
        while (fifo_head != fifo_tail) {
            fc_agent_event e = fifo[fifo_head];
            fifo_head = (fifo_head + 1) % 2048;
            if (e.type == type) { *got = e; return 1; }
        }
        fc_agent_event evs[16];
        int n = fc_agent_pump(s, evs, 16);
        for (int i = 0; i < n; i++) fifo[fifo_tail] = evs[i], fifo_tail = (fifo_tail + 1) % 2048;
        if (n == 0) usleep(5000);
    }
    return 0;
}

/* 收取本轮全部事件直到 DONE（含 DONE），返回条数；用于"没有某类事件"的断言 */
static int drain_until_done(fc_agent_session *s, fc_agent_event *buf, int cap) {
    fc_agent_event evs[32];
    int total = 0, done = 0;
    while (!done) {
        while (fifo_head != fifo_tail) {
            fc_agent_event e = fifo[fifo_head];
            fifo_head = (fifo_head + 1) % 2048;
            if (total < cap) buf[total++] = e;
            if (e.type == FC_AGENT_EV_DONE) done = 1;
        }
        if (done) break;
        int n = fc_agent_pump(s, evs, 32);
        for (int i = 0; i < n; i++) fifo[fifo_tail] = evs[i], fifo_tail = (fifo_tail + 1) % 2048;
        if (n == 0) usleep(5000);
        done = 0;
        for (int i = 0; i < total; i++) if (buf[i].type == FC_AGENT_EV_DONE) done = 1;
    }
    return total;
}

/* UTF-8 完整性：字符串恰好在字符边界结束（截断测试用） */
static int ends_on_boundary(const char *t) {
    size_t i = 0, n = strlen(t);
    while (i < n) {
        unsigned char c = (unsigned char)t[i];
        size_t seq = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2
                   : (c >= 0xE0 && c <= 0xEF) ? 3
                   : (c >= 0xF0 && c <= 0xF4) ? 4 : 1;
        if (i + seq > n) return 0;
        i += seq;
    }
    return 1;
}

static char tmpdir[] = "/tmp/agent_adam_XXXXXX";
static void path_of(const char *name, char *out, size_t cap) {
    snprintf(out, cap, "%s/%s", tmpdir, name);
}
static void write_file(const char *name, const unsigned char *data, size_t n) {
    char p[512];
    path_of(name, p, sizeof p);
    FILE *f = fopen(p, "wb");
    assert(f);
    assert(fwrite(data, 1, n, f) == n);
    fclose(f);
}
static int file_len(const char *name) {
    char p[512];
    path_of(name, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return (int)n;
}

int main(void) {
    fc_agent_adam_llm_hook(mock_llm, NULL);
    assert(mkdtemp(tmpdir));
    memset(g_long, 'r', sizeof g_long - 1);
    g_long[sizeof g_long - 1] = 0;

    /* 1. 端点映射：与自研后端同一实现（fc_agent_endpoint 平移），断言照抄 */
    {
        char u[320];
        assert(fc_agent_endpoint("https://api.siliconflow.cn/v1", "openai", u, sizeof u) &&
               !strcmp(u, "https://api.siliconflow.cn/v1/chat/completions"));
        assert(fc_agent_endpoint("https://api.openai.com", "openai", u, sizeof u) &&
               !strcmp(u, "https://api.openai.com/v1/chat/completions"));
        assert(fc_agent_endpoint("https://x.example/v1/", "openai", u, sizeof u) &&
               !strcmp(u, "https://x.example/v1/chat/completions"));
        assert(fc_agent_endpoint("https://full.example/v1/chat/completions", "openai", u, sizeof u) &&
               !strcmp(u, "https://full.example/v1/chat/completions"));
        assert(fc_agent_endpoint("https://api.anthropic.com", "anthropic", u, sizeof u) &&
               !strcmp(u, "https://api.anthropic.com/v1/messages"));
        assert(fc_agent_endpoint("https://proxy.example/v1/messages", "anthropic", u, sizeof u) &&
               !strcmp(u, "https://proxy.example/v1/messages"));
        assert(!fc_agent_endpoint("", "openai", u, sizeof u));
    }
    printf("adam1 endpoint: OK\n");

    /* 2. 工具审批：提议→握手→TOOL 结果入历史→补发 TEXT→DONE；
       历史序列 system,user,assistant,tool,assistant（对应自研 SSE 工具分片用例） */
    {
        fc_agent_session *s = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 200000);
        assert(s);
        g_script = 1; g_calls = 0; g_text = "final answer";
        fc_agent_send(s, "read main.c");
        fc_agent_event ev;
        assert(wait_for(s, FC_AGENT_EV_TOOL, &ev));
        assert(!strcmp(ev.tool, "ide_read_file"));
        assert(!strcmp(ev.args, "{\"path\":\"main.c\"}"));
        fc_agent_submit_tool_result(s, true, "FILEDATA");
        assert(wait_for(s, FC_AGENT_EV_TEXT, &ev));
        assert(!strcmp(ev.text, "final answer")); /* llm_fn 路径无 on_stream：兜底补发 */
        assert(wait_for(s, FC_AGENT_EV_DONE, &ev));
        /* 第 2 次调用时历史已写入 tool 结果与 assistant tool_calls */
        assert(snap_last_role == ADAM_ROLE_TOOL);
        assert(!strcmp(snap_last_content, "FILEDATA"));
        assert(snap_prev_role == ADAM_ROLE_ASSISTANT);
        assert(snap_prev_tcalls == 1);
        assert(!strcmp(snap_prev_tname, "ide_read_file"));
        assert(!strcmp(snap_prev_targs, "{\"path\":\"main.c\"}"));
        assert(fc_agent_history_count(s) == 5);
        assert(!strcmp(fc_agent_history_role(s, 0), "system"));
        assert(!strcmp(fc_agent_history_role(s, 1), "user"));
        assert(!strcmp(fc_agent_history_role(s, 2), "assistant"));
        assert(!strcmp(fc_agent_history_role(s, 3), "tool"));
        assert(!strcmp(fc_agent_history_role(s, 4), "assistant"));
        fc_agent_destroy(s);
    }
    printf("adam2 tool approve: OK\n");

    /* 3. 工具拒绝：TOOL 结果文本为 rejected by user，轮次照常收尾 */
    {
        fc_agent_session *s = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 200000);
        g_script = 1; g_calls = 0;
        fc_agent_send(s, "again");
        fc_agent_event ev;
        assert(wait_for(s, FC_AGENT_EV_TOOL, &ev));
        fc_agent_submit_tool_result(s, false, NULL);
        assert(wait_for(s, FC_AGENT_EV_DONE, &ev));
        assert(snap_last_role == ADAM_ROLE_TOOL);
        assert(strstr(snap_last_content, "rejected by user"));
        fc_agent_destroy(s);
    }
    printf("adam3 tool reject: OK\n");

    /* 4. Chat 模式：请求不携带工具、无 TOOL 事件、历史不含 tool 轮 */
    {
        fc_agent_session *s = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 200000);
        g_script = 0; g_calls = 0; g_text = "plain reply";
        fc_agent_set_mode(s, 0);
        fc_agent_send(s, "chat");
        fc_agent_event buf[64];
        int total = drain_until_done(s, buf, 64);
        assert(snap_ntools == 0);
        for (int i = 0; i < total; i++) assert(buf[i].type != FC_AGENT_EV_TOOL);
        for (int i = 0; i < fc_agent_history_count(s); i++)
            assert(strcmp(fc_agent_history_role(s, i), "tool"));
        fc_agent_destroy(s);
    }
    printf("adam4 chat mode: OK\n");

    /* 5. 无 API key：ERROR 且不触碰历史（对应 agent_img_test 的 no-key 断言） */
    {
        fc_agent_session *s = fc_agent_start("openai", "http://127.0.0.1:1", "", "m", "", 200000);
        assert(s);
        fc_agent_send(s, "hi");
        fc_agent_event ev;
        assert(wait_for(s, FC_AGENT_EV_ERROR, &ev));
        assert(!strcmp(ev.text, "no API key configured"));
        assert(fc_agent_history_count(s) == 0);
        fc_agent_destroy(s);
    }
    printf("adam5 no key: OK\n");

    /* 6. 附件：坏魔数与缺失路径计入 imgskip、类型与原始字节序透传
       （对应 agent_img_test 的嗅探与 imgskip 语义；base64 块形状归 Adam 序列化） */
    {
        const unsigned char png[] = "\x89PNG\r\n\x1a\nFANGCUN-PNG-DATA";
        const unsigned char gif[] = "GIF89a0123456789ABCDEF";
        const unsigned char webp[] = "RIFF\x1c\x00\x00\x00WEBPVP8 01234567";
        const unsigned char jpg[] = { 0xFF, 0xD8, 0xFF, 'E', '1', '2', '3', '4',
                                      '5', '6', '7', '8', '9', '0', 'A', 'B', 'C' };
        const unsigned char fake[] = "this is definitely not an image file";
        write_file("a.png", png, sizeof png - 1);
        write_file("b.gif", gif, sizeof gif - 1);
        write_file("c.webp", webp, sizeof webp - 1);
        write_file("d.jpg", jpg, sizeof jpg);
        write_file("fake.png", fake, sizeof fake - 1);

        fc_agent_session *s = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 200000);
        g_script = 0; g_calls = 0;
        char p1[512], p2[512], p3[512];
        path_of("a.png", p1, sizeof p1);
        path_of("fake.png", p2, sizeof p2);
        path_of("missing.png", p3, sizeof p3);
        const char *paths1[] = { p1, p2, p3 };
        fc_agent_send_attach(s, "看图", paths1, 3);
        fc_agent_event ev;
        assert(wait_for(s, FC_AGENT_EV_NOTE, &ev));
        assert(!strcmp(ev.text, "imgskip:2"));
        assert(wait_for(s, FC_AGENT_EV_DONE, &ev));
        assert(snap_last_attach == 1);
        assert(snap_att_types[0] == ADAM_MEDIA_IMAGE_PNG);
        assert((int)snap_att_len[0] == file_len("a.png"));

        /* 三格式混合（FC_AGENT_ATTACH_MAX=3）：附件顺序与类型逐一透传 */
        char pg[512], pw[512], pj[512];
        path_of("b.gif", pg, sizeof pg);
        path_of("c.webp", pw, sizeof pw);
        path_of("d.jpg", pj, sizeof pj);
        const char *paths3[] = { pg, p1, pw };
        fc_agent_send_attach(s, "三格式", paths3, 3);
        assert(wait_for(s, FC_AGENT_EV_DONE, &ev));
        assert(snap_last_attach == 3);
        assert(snap_att_types[0] == ADAM_MEDIA_IMAGE_GIF);
        assert(snap_att_types[1] == ADAM_MEDIA_IMAGE_PNG);
        assert(snap_att_types[2] == ADAM_MEDIA_IMAGE_WEBP);

        /* 纯图无文字（JPEG 嗅探）：仍成轮，user 消息携带附件（对应自研空文本路径） */
        const char *paths4[] = { pj, pg };
        fc_agent_send_attach(s, "", paths4, 2);
        assert(wait_for(s, FC_AGENT_EV_DONE, &ev));
        assert(snap_last_role == ADAM_ROLE_USER);
        assert(snap_last_attach == 2);
        assert(snap_att_types[0] == ADAM_MEDIA_IMAGE_JPEG);
        fc_agent_destroy(s);
    }
    printf("adam6 attach/imgskip: OK\n");

    /* 7. 预算截断（0040 语义）：小窗口多轮后出 trim NOTE，
       安全头规则：system 恒在首位，其后首个消息必须是纯 user */
    {
        fc_agent_session *s = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 300);
        g_script = 0; g_calls = 0; g_text = g_long;
        char user[501];
        memset(user, 'u', sizeof user - 1);
        user[sizeof user - 1] = 0;
        int saw_trim = 0;
        for (int turn = 0; turn < 4 && !saw_trim; turn++) {
            fc_agent_send(s, user);
            fc_agent_event buf[64];
            int total = drain_until_done(s, buf, 64);
            assert(snap_sys); /* system 恒在首位 */
            if (snap_head >= 0) assert(snap_head == ADAM_ROLE_USER);
            for (int i = 0; i < total; i++)
                if (buf[i].type == FC_AGENT_EV_NOTE && !strncmp(buf[i].text, "trim:", 5)) {
                    saw_trim = 1;
                    assert(snap_count <= 5); /* 裁后只余最近一两轮 */
                }
        }
        assert(saw_trim);
        fc_agent_destroy(s);

        /* 图片平摊 1600 token：预算 1700 时一轮图片挤掉上一轮文本对 */
        fc_agent_session *s2 = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 1700);
        g_text = g_long; /* 300 字节回复 ≈75 token */
        char pa[512];
        path_of("a.png", pa, sizeof pa);
        const char *ap[] = { pa };
        char u300[301];
        memset(u300, 'v', sizeof u300 - 1);
        u300[sizeof u300 - 1] = 0;
        fc_agent_send(s2, u300); /* 轮1：75+75 token，不触发截断 */
        fc_agent_event ev;
        wait_for(s2, FC_AGENT_EV_DONE, &ev);
        fc_agent_send_attach(s2, "", ap, 1); /* 轮2：1600+ 图片，触发截断 */
        assert(wait_for(s2, FC_AGENT_EV_NOTE, &ev) && !strncmp(ev.text, "trim:", 5));
        wait_for(s2, FC_AGENT_EV_DONE, &ev);
        assert(snap_count == 2);           /* 只剩 system + 本轮 user(图) */
        assert(snap_head == ADAM_ROLE_USER);
        assert(snap_last_attach == 1);
        fc_agent_destroy(s2);
    }
    printf("adam7 trim: OK\n");

    /* 8. 兜底补发的 TEXT 分片：≤511 字节、UTF-8 边界完整、拼接还原原文 */
    {
        fc_agent_session *s = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 200000);
        static char cjk[1201];
        size_t pos = 0;
        while (pos + 7 < sizeof cjk) {
            memcpy(cjk + pos, "中文", 6);
            pos += 6;
            cjk[pos++] = 'a';
        }
        cjk[pos] = 0;
        g_script = 0; g_calls = 0; g_text = cjk;
        fc_agent_send(s, "long cjk");
        fc_agent_event buf[64];
        int total = drain_until_done(s, buf, 64);
        char acc[4096] = "";
        int chunks = 0;
        for (int i = 0; i < total; i++) {
            if (buf[i].type != FC_AGENT_EV_TEXT) continue;
            size_t l = strlen(buf[i].text);
            assert(l > 0 && l <= FC_AGENT_TEXT_MAX - 1);
            assert(ends_on_boundary(buf[i].text)); /* 不得劈开多字节字符 */
            strncat(acc, buf[i].text, sizeof acc - strlen(acc) - 1);
            chunks++;
        }
        assert(chunks >= 3);
        assert(!strcmp(acc, cjk));
        fc_agent_destroy(s);
        g_text = "plain reply";
    }
    printf("adam8 utf8 chunking: OK\n");

    /* 9. validate 钩子路径：格式校验与自研断言一致，网络经假 LLM */
    {
        char err[256] = "";
        assert(fc_agent_validate("openai", "https://x.invalid/v1", "k", "m", err, sizeof err));
        assert(fc_agent_validate("openai", "", "k", "m", err, sizeof err) == 0);
        assert(!strcmp(err, "invalid base URL"));
        assert(fc_agent_validate("openai", "https://x.invalid/v1", "", "m", err, sizeof err) == 0);
        assert(!strcmp(err, "no API key configured"));
    }
    printf("adam9 validate: OK\n");

    /* 10. 审批挂起时 stop＋destroy：条件变量握手必须被唤醒，不得死锁 */
    {
        fc_agent_session *s = fc_agent_start("openai", "https://x.invalid/v1", "k", "m", "sys", 200000);
        g_script = 1; g_calls = 0;
        fc_agent_send(s, "pending tool");
        fc_agent_event ev;
        assert(wait_for(s, FC_AGENT_EV_TOOL, &ev));
        fc_agent_stop(s);
        fc_agent_destroy(s); /* 若握手未唤醒，此处 join 会挂死 */
    }
    printf("adam10 stop pending tool: OK\n");

    puts("agent_adam_test: all assertions passed");
    return 0;
}
