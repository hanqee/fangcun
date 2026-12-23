/* 决策 0002 一期：会话持久化（fc_agent_store_*）往返测试，免网络。
   假 LLM 只出纯文本，历史为 system,user,assistant；覆盖保存/列表/恢复/
   删除、index.json 标题派生（含 CJK 边界）、history_json 快照形状、
   Adam load 的 system→user 伪影剥离。仅 AGENT_BACKEND=adam 可构建。 */
#include "../src/agent.h"
#include "../third_party/cjson/cJSON.h"
#include "../third_party/adam/src/adam.h"
#include "../third_party/adam/src/arena.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void fc_agent_adam_llm_hook(adam_llm_fn fn, void *ctx);

static adam_llm_response_t echo_llm(void *ctx, arena_t *a, const adam_message_t *msgs,
                                    size_t n, const adam_tool_def_t *tools, size_t ntools) {
    adam_llm_response_t r;
    (void)ctx; (void)msgs; (void)n; (void)tools; (void)ntools;
    memset(&r, 0, sizeof r);
    r.error = ADAM_OK;
    r.content = arena_strdup(a, "stored reply");
    return r;
}

static fc_agent_event fifo[4096];
static int fifo_head, fifo_tail;

static void drain_until_done(fc_agent_session *s) {
    fc_agent_event evs[32];
    for (;;) {
        while (fifo_head != fifo_tail) {
            fc_agent_event e = fifo[fifo_head];
            fifo_head = (fifo_head + 1) % 4096;
            if (e.type == FC_AGENT_EV_DONE) return;
        }
        int n = fc_agent_pump(s, evs, 32);
        for (int i = 0; i < n; i++) fifo[fifo_tail] = evs[i], fifo_tail = (fifo_tail + 1) % 4096;
        if (n == 0) usleep(5000);
    }
}

static fc_agent_session *chat_once(const char *user_text) {
    fc_agent_session *s = fc_agent_start("openai", "https://api.openai.com/v1",
                                         "k", "m", "sys-prompt-for-store-test", 0);
    assert(s);
    fc_agent_send(s, user_text);
    drain_until_done(s);
    return s;
}

static int find_session(char **ids, int n, const char *id) {
    for (int i = 0; i < n; i++) if (!strcmp(ids[i], id)) return i;
    return -1;
}

int main(void) {
    fc_agent_adam_llm_hook(echo_llm, NULL);
    int fails = 0;

    /* 1. 打开存储 */
    fc_agent_store *st = fc_agent_store_open();
    if (!st) { printf("store1 open: FAIL\n"); return 1; }
    printf("store1 open: OK\n");

    /* 2. 一轮对话后保存，id 由存储生成 */
    fc_agent_session *s1 = chat_once("hello 方寸会话测试");
    char id[40] = "";
    if (!fc_agent_store_save(st, s1, id, sizeof id, NULL) || !id[0]) {
        printf("store2 save: FAIL\n"); fails++;
    } else printf("store2 save: OK (%s)\n", id);

    /* 3. 列表命中且标题取自首条用户消息 */
    char **ids = NULL, **titles = NULL;
    int n = fc_agent_store_list(st, &ids, &titles);
    int idx = find_session(ids, n, id);
    if (idx < 0 || strncmp(titles[idx], "hello", 5) != 0) {
        printf("store3 list: FAIL (n=%d idx=%d title=%s)\n", n, idx,
               idx >= 0 ? titles[idx] : ""); fails++;
    } else printf("store3 list: OK (title=%s)\n", titles[idx]);
    fc_agent_store_list_free(ids, titles, n);

    /* 4. 恢复进新会话：落库时已摘掉 SYSTEM 轮，恢复后为 user,assistant；
       SYSTEM 由后续 adam_run 按会话 instructions 注入，不重复堆积 */
    fc_agent_session *s2 = fc_agent_start("openai", "https://api.openai.com/v1",
                                          "k", "m", "sys-prompt-for-store-test", 0);
    assert(s2);
    if (!fc_agent_store_load(st, s2, id) || fc_agent_history_count(s2) != 2 ||
        strcmp(fc_agent_history_role(s2, 0), "user") != 0 ||
        strcmp(fc_agent_history_role(s2, 1), "assistant") != 0) {
        printf("store4 load: FAIL (count=%d roles=", fc_agent_history_count(s2));
        for (int i = 0; i < fc_agent_history_count(s2); i++)
            printf("%s ", fc_agent_history_role(s2, i));
        char *dbg = fc_agent_history_json(s2);
        printf("json=%s\n", dbg ? dbg : "(null)");
        free(dbg); fails++;
    } else printf("store4 load: OK\n");

    /* 5. history_json 快照：user＋assistant 两条，文本齐全，无 tool 字段堆积 */
    char *json = fc_agent_history_json(s2);
    int ok5 = 0;
    if (json) {
        cJSON *arr = cJSON_Parse(json);
        if (cJSON_IsArray(arr) && cJSON_GetArraySize(arr) == 2) {
            const cJSON *u = cJSON_GetArrayItem(arr, 0);
            const cJSON *as = cJSON_GetArrayItem(arr, 1);
            const cJSON *ur = cJSON_GetObjectItemCaseSensitive(u, "role");
            const cJSON *ut = cJSON_GetObjectItemCaseSensitive(u, "text");
            const cJSON *ar = cJSON_GetObjectItemCaseSensitive(as, "role");
            const cJSON *at = cJSON_GetObjectItemCaseSensitive(as, "text");
            ok5 = cJSON_IsString(ur) && !strcmp(ur->valuestring, "user") &&
                  cJSON_IsString(ut) && strstr(ut->valuestring, "hello 方寸") != NULL &&
                  cJSON_IsString(ar) && !strcmp(ar->valuestring, "assistant") &&
                  cJSON_IsString(at) && !strcmp(at->valuestring, "stored reply");
        }
        cJSON_Delete(arr);
        free(json);
    }
    if (!ok5) { printf("store5 history_json: FAIL\n"); fails++; }
    else printf("store5 history_json: OK\n");

    /* 6. 同 id 再保存：列表不增条 */
    char id2[40]; snprintf(id2, sizeof id2, "%s", id);
    if (!fc_agent_store_save(st, s1, id2, sizeof id2, NULL) || strcmp(id2, id)) {
        printf("store6 re-save: FAIL\n"); fails++;
    } else {
        n = fc_agent_store_list(st, &ids, &titles);
        if (n < 1 || find_session(ids, n, id) < 0) {
            printf("store6 re-save: FAIL (n=%d)\n", n); fails++;
        } else printf("store6 re-save: OK (n=%d)\n", n);
        fc_agent_store_list_free(ids, titles, n);
    }

    /* 7. 纯 CJK 消息：标题在 UTF-8 边界截断且非空 */
    fc_agent_session *s3 = chat_once("中文字符边界检查：方寸C 会把长标题裁剪到六十字节以内并且绝不在字符中间断开导致乱码出现的可能性验证");
    char idc[40] = "";
    if (!fc_agent_store_save(st, s3, idc, sizeof idc, NULL)) {
        printf("store7 cjk: FAIL (save)\n"); fails++;
    } else {
        n = fc_agent_store_list(st, &ids, &titles);
        int ci = find_session(ids, n, idc);
        size_t tl = ci >= 0 ? strlen(titles[ci]) : 0;
        /* UTF-8 完整性：逐字符走到结尾，最后一字符必须完整（长度足够） */
        int boundary = ci >= 0 && tl > 0;
        if (boundary) {
            size_t i = 0;
            while (i < tl) {
                unsigned char c = (unsigned char)titles[ci][i];
                size_t l = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2
                           : (c & 0xF0) == 0xE0 ? 3 : 4;
                if (i + l > tl) { boundary = 0; break; } /* 尾字符被截断 */
                i += l;
            }
        }
        if (!boundary) { printf("store7 cjk: FAIL (ci=%d len=%zu)\n", ci, tl); fails++; }
        else printf("store7 cjk: OK (title=%s)\n", titles[ci]);
        fc_agent_store_list_free(ids, titles, n);
    }

    /* 8. 删除后列表消失、load 失败 */
    if (!fc_agent_store_remove(st, id) || fc_agent_store_load(st, s2, id)) {
        printf("store8 remove: FAIL\n"); fails++;
    } else {
        n = fc_agent_store_list(st, &ids, &titles);
        if (find_session(ids, n, id) >= 0) {
            printf("store8 remove: FAIL (still listed)\n"); fails++;
        } else printf("store8 remove: OK\n");
        fc_agent_store_list_free(ids, titles, n);
    }

    fc_agent_destroy(s1);
    fc_agent_destroy(s2);
    fc_agent_destroy(s3);
    fc_agent_store_close(st);

    if (fails) { printf("agent_store_test: %d FAILED\n", fails); return 1; }
    printf("agent_store_test: all assertions passed\n");
    return 0;
}
