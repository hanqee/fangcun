/* agent_adam.c — Agent 后端（Adam 0.7.0 vendor 版），实现 src/agent.h 全部
   会话符号。对外行为与自研后端对齐：UI 线程不碰网络，工作线程跑 adam_run
   工具循环，流式与工具提议经互斥事件队列转成 fc_agent_event，工具回调内完
   成审批握手（阻塞等待 UI 的 submit_tool_result），fc_agent_stop 用
   adam_abort 中断在途轮次。上下文预算截断由本层直接重建 adam_history_t
   （结构体公开、字段所有权见 adam.h 注释），并关闭 Adam 自带的
   摘要压缩，保持 0040 的截断语义。 */
#include "agent.h"
#include "adam.h"
#include "arena.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FC_AGENT_QUEUE_MAX 256
#define FC_AGENT_DEF_COUNT 3

typedef struct { fc_agent_event ev; } agent_queue_item;

/* 每个工具一份回调上下文：adam_tool_fn 参数里没有工具名，只能经 ctx 携带 */
typedef struct {
    struct fc_agent_session *s;
    const char *name;
} agent_tool_ctx;

struct fc_agent_session {
    /* 共享状态，锁保护 */
    pthread_mutex_t lock;
    pthread_cond_t input_cond;      /* 工作线程等 send() */
    pthread_cond_t tool_cond;       /* 工具回调等审批决定 */
    agent_queue_item events[FC_AGENT_QUEUE_MAX];
    int event_count;
    char pending_user[2048];
    char pending_imgs[FC_AGENT_ATTACH_MAX][FC_PATH_CAP];
    int pending_img_count;
    bool has_user;
    bool stop;
    /* 审批握手（工具回调与工作线程同线程，仅 UI 线程写决定） */
    bool tool_decided;
    bool tool_approved;
    char tool_result[FC_AGENT_ARGS_MAX];
    /* 请求参数（start 后不变） */
    char provider[16], base_url[256], api_key[256], model[128], system_prompt[4096];
    char endpoint[320];         /* Adam 只存 base_url 指针，须本对象持有 */
    int context_window;
    bool tools_enabled;             /* Agent(1)/Chat(0)，工作线程每轮开头应用 */
    bool tools_registered;
    /* Adam 对象：settings 仅工作线程在跑时触碰；stop 线程只调 adam_abort */
    adam_settings_t *st;
    adam_history_t *h;
    bool text_seen;         /* 本轮是否已经过 on_stream 吐字（仅工作线程触碰） */
    agent_tool_ctx tctx[FC_AGENT_DEF_COUNT];
    pthread_t thread;
    bool started;
};

static int adam_lib_inited;
static pthread_mutex_t adam_init_lock = PTHREAD_MUTEX_INITIALIZER;

/* 测试钩子：注入假 LLM（adam llm_fn），无网络跑通事件流；仅 headless 测试使用 */
static adam_llm_fn agent_llm_hook;
static void *agent_llm_hook_ctx;
void fc_agent_adam_llm_hook(adam_llm_fn fn, void *ctx) {
    agent_llm_hook = fn;
    agent_llm_hook_ctx = ctx;
}

/* ---------- 事件队列（与自研后端同构） ---------- */

static void agent_push_locked(fc_agent_session *s, const fc_agent_event *ev) {
    if (s->event_count < FC_AGENT_QUEUE_MAX) {
        s->events[s->event_count].ev = *ev;
        s->event_count++;
    }
}

static void agent_push(fc_agent_session *s, const fc_agent_event *ev) {
    pthread_mutex_lock(&s->lock);
    agent_push_locked(s, ev);
    pthread_mutex_unlock(&s->lock);
}

static void agent_push_text(fc_agent_session *s, fc_agent_event_type type, const char *text) {
    fc_agent_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = type;
    snprintf(ev.text, sizeof ev.text, "%s", text ? text : "");
    agent_push(s, &ev);
}

/* 整段补发正文：按 UTF-8 字符边界切成 ≤511 字节的片段，行为对齐流式路径
   逐块到达的事件节奏（自研后端每个 SSE 增量一条 TEXT）。 */
static void agent_emit_reply(fc_agent_session *s, const char *text) {
    while (text && *text) {
        size_t n = 0, cap = FC_AGENT_TEXT_MAX - 1;
        while (n < cap && text[n]) {
            unsigned char c = (unsigned char)text[n];
            size_t seq = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2
                       : (c >= 0xE0 && c <= 0xEF) ? 3
                       : (c >= 0xF0 && c <= 0xF4) ? 4 : 1; /* 坏字节按单字节推进 */
            if (n + seq > cap) break;
            n += seq;
        }
        fc_agent_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = FC_AGENT_EV_TEXT;
        memcpy(ev.text, text, n);
        ev.text[n] = 0;
        agent_push(s, &ev);
        text += n;
    }
}

static int agent_pop(fc_agent_session *s, fc_agent_event *out, int max) {
    pthread_mutex_lock(&s->lock);
    int n = s->event_count < max ? s->event_count : max;
    for (int i = 0; i < n; i++) out[i] = s->events[i].ev;
    for (int i = 0; i < s->event_count - n; i++) s->events[i] = s->events[i + n];
    s->event_count -= n;
    pthread_mutex_unlock(&s->lock);
    return n;
}

/* ---------- Adam 回调 ---------- */

/* on_stream：chunk 已是解析后的文本增量（adam_stream.c 的 SSE 归一化），
   is_done 帧不带文本，轮次结束由工作线程统一发 DONE。 */
static void adam_on_stream(void *ctx, const char *chunk, size_t len, int is_done) {
    fc_agent_session *s = ctx;
    (void)is_done;
    if (!len) return;
    s->text_seen = true;
    fc_agent_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = FC_AGENT_EV_TEXT;
    size_t n = len < sizeof ev.text - 1 ? len : sizeof ev.text - 1;
    memcpy(ev.text, chunk, n);
    ev.text[n] = 0;
    agent_push(s, &ev);
}

/* 工具回调即审批握手：把提议转成 TOOL 事件推给 UI，阻塞等待决定，再把结果
   文本交回 Adam 写进 ROLE_TOOL 历史。stop 时返回失败并依赖 adam_abort 让
   adam_run 在下一个迭代点退出。 */
static adam_tool_result_t adam_tool_gate(arena_t *a, void *ctx,
                                         const char *args_json, size_t args_len) {
    agent_tool_ctx *tc = ctx;
    fc_agent_session *s = tc->s;
    fc_agent_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = FC_AGENT_EV_TOOL;
    snprintf(ev.tool, sizeof ev.tool, "%s", tc->name);
    size_t n = args_len < sizeof ev.args - 1 ? args_len : sizeof ev.args - 1;
    memcpy(ev.args, args_json, n);
    ev.args[n] = 0;
    agent_push(s, &ev);

    adam_tool_result_t r;
    pthread_mutex_lock(&s->lock);
    while (!s->tool_decided && !s->stop)
        pthread_cond_wait(&s->tool_cond, &s->lock);
    bool approved = s->tool_approved && !s->stop;
    char result[FC_AGENT_ARGS_MAX];
    snprintf(result, sizeof result, "%s", s->tool_result);
    s->tool_decided = false;
    pthread_mutex_unlock(&s->lock);

    if (!approved) {
        r.for_llm = arena_strdup(a, "rejected by user");
        r.for_user = NULL;
        r.success = 0;
        return r;
    }
    r.for_llm = arena_strdup(a, result);
    r.for_user = NULL;
    r.success = 1;
    return r;
}

/* 与 src/agent.c 的 agent_tool_defs 逐字一致（双后端行为等价的前提） */
static const char *const agent_tool_defs[] = {
    "ide_read_file", "Read a file from the current workspace",
    "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"}},\"required\":[\"path\"]}",
    "ide_build_run", "Build and run the current project or single file",
    "{\"type\":\"object\",\"properties\":{},\"required\":[]}",
    "ide_apply_patch", "Propose edits to a file as a patch; pass empty old to create a new file with the new content",
    "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"},\"old\":{\"type\":\"string\"},\"new\":{\"type\":\"string\"}},\"required\":[\"path\",\"old\",\"new\"]}"
};

static void adam_sync_tools(fc_agent_session *s, bool enabled) {
    /* 仅工作线程调用（settings 非并发触碰） */
    if (enabled && !s->tools_registered) {
        for (int i = 0; i < FC_AGENT_DEF_COUNT; i++) {
            adam_tool_def_t td;
            td.name = agent_tool_defs[i * 3];
            td.description = agent_tool_defs[i * 3 + 1];
            td.parameters_json = agent_tool_defs[i * 3 + 2];
            td.execute = adam_tool_gate;
            td.ctx = &s->tctx[i];
            adam_settings_add_tool(s->st, td);
        }
        s->tools_registered = true;
    } else if (!enabled && s->tools_registered) {
        for (int i = 0; i < FC_AGENT_DEF_COUNT; i++)
            adam_settings_remove_tool(s->st, agent_tool_defs[i * 3]);
        s->tools_registered = false;
    }
}

/* ---------- 历史截断（对齐 0040 预算语义） ---------- */

/* 字段所有权见 adam.h 注释（均为 malloc 分配）；adam_message_free 是内部
   static，删除消息时按同一清单释放。 */
static void fc_msg_free(adam_message_t *m) {
    free(m->content);
    free(m->tool_call_id);
    for (size_t i = 0; i < m->tool_call_count; i++) {
        free(m->tool_calls[i].id);
        free(m->tool_calls[i].name);
        free(m->tool_calls[i].arguments_json);
    }
    free(m->tool_calls);
    for (size_t i = 0; i < m->attachment_count; i++) {
        free(m->attachments[i].data);
        free(m->attachments[i].filename);
    }
    free(m->attachments);
    memset(m, 0, sizeof *m);
}

static int fc_msg_tokens(const adam_message_t *m) {
    size_t bytes = m->content ? m->content_len : 0;
    for (size_t i = 0; i < m->tool_call_count; i++) {
        const adam_tool_call_entry_t *t = &m->tool_calls[i];
        bytes += (t->id ? strlen(t->id) : 0) + (t->name ? strlen(t->name) : 0)
               + (t->arguments_json ? strlen(t->arguments_json) : 0);
    }
    if (m->tool_call_id) bytes += strlen(m->tool_call_id);
    int images = 0;
    for (size_t i = 0; i < m->attachment_count; i++)
        if (m->attachments[i].type <= ADAM_MEDIA_IMAGE_WEBP) images++;
    return (int)(bytes / 4) + images * 1600; /* 文本 4 字节/token；图片按块计 1600 */
}

/* 截断后的首个非 system 消息必须是纯 user 轮：孤儿 tool 结果与以 assistant
   开头在两种协议下都非法（与自研 agent_msg_unsafe_head 同则）。 */
static int fc_msg_unsafe_head(const adam_message_t *m) {
    return m->role == ADAM_ROLE_TOOL || m->role == ADAM_ROLE_ASSISTANT;
}

static int fc_adam_trim(fc_agent_session *s) {
    adam_history_t *h = s->h;
    if (s->context_window <= 0 || h->count == 0) return 0;
    size_t head = h->items[0].role == ADAM_ROLE_SYSTEM ? 1 : 0;
    int total = 0;
    for (size_t i = 0; i < h->count; i++) total += fc_msg_tokens(&h->items[i]);
    int dropped = 0;
    while (total > s->context_window && h->count - head > 1) {
        total -= fc_msg_tokens(&h->items[head]);
        fc_msg_free(&h->items[head]);
        memmove(&h->items[head], &h->items[head + 1],
                (h->count - head - 1) * sizeof(adam_message_t));
        h->count--;
        dropped++;
        while (h->count - head > 1 && fc_msg_unsafe_head(&h->items[head])) {
            total -= fc_msg_tokens(&h->items[head]);
            fc_msg_free(&h->items[head]);
            memmove(&h->items[head], &h->items[head + 1],
                    (h->count - head - 1) * sizeof(adam_message_t));
            h->count--;
            dropped++;
        }
    }
    return dropped;
}

/* ---------- 图片附件（原始字节交给 adam_history_attach，序列化归 Adam） ---------- */

static int fc_image_media(const unsigned char *b, size_t n, adam_media_type_t *type) {
    if (n >= 8 && b[0] == 0x89 && !memcmp(b + 1, "PNG\r\n\x1a\n", 7)) { *type = ADAM_MEDIA_IMAGE_PNG; return 1; }
    if (n >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) { *type = ADAM_MEDIA_IMAGE_JPEG; return 1; }
    if (n >= 6 && (!memcmp(b, "GIF87a", 6) || !memcmp(b, "GIF89a", 6))) { *type = ADAM_MEDIA_IMAGE_GIF; return 1; }
    if (n >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) { *type = ADAM_MEDIA_IMAGE_WEBP; return 1; }
    return 0;
}

/* 失败静默：跳过的附件由工作线程汇总成一条 imgskip NOTE（与自研一致）。 */
static int fc_image_load(const char *path, adam_media_type_t *type,
                         uint8_t **data, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long size = ftell(f);
    if (size < 12 || size > FC_AGENT_IMG_MAX_BYTES) { fclose(f); return 0; }
    rewind(f);
    uint8_t *raw = malloc((size_t)size);
    if (!raw) { fclose(f); return 0; }
    size_t got = fread(raw, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size || !fc_image_media(raw, got, type)) { free(raw); return 0; }
    *data = raw;
    *len = got;
    return 1;
}

/* ---------- 工作线程 ---------- */

static void *agent_thread_main(void *arg) {
    fc_agent_session *s = arg;
    for (;;) {
        pthread_mutex_lock(&s->lock);
        while (!s->has_user && !s->stop) pthread_cond_wait(&s->input_cond, &s->lock);
        if (s->stop) {
            pthread_mutex_unlock(&s->lock);
            break;
        }
        char user[2048];
        char paths[FC_AGENT_ATTACH_MAX][FC_PATH_CAP];
        int path_count = 0;
        bool turn_tools = s->tools_enabled;
        snprintf(user, sizeof user, "%s", s->pending_user);
        path_count = s->pending_img_count;
        for (int i = 0; i < path_count; i++)
            snprintf(paths[i], sizeof paths[i], "%s", s->pending_imgs[i]);
        s->pending_img_count = 0;
        s->has_user = false;
        bool no_key = !s->api_key[0];
        pthread_mutex_unlock(&s->lock);

        if (no_key) {
            agent_push_text(s, FC_AGENT_EV_ERROR, "no API key configured");
            continue;
        }
        adam_media_type_t types[FC_AGENT_ATTACH_MAX];
        uint8_t *blobs[FC_AGENT_ATTACH_MAX];
        size_t blens[FC_AGENT_ATTACH_MAX];
        int img_count = 0, skipped = 0;
        for (int i = 0; i < path_count; i++) {
            if (fc_image_load(paths[i], &types[i], &blobs[i], &blens[i])) img_count++;
            else skipped++;
        }
        if (skipped) {
            char note[32];
            snprintf(note, sizeof note, "imgskip:%d", skipped);
            agent_push_text(s, FC_AGENT_EV_NOTE, note);
        }
        if (!user[0] && img_count == 0) continue; /* nothing to send */

        pthread_mutex_lock(&s->lock);
        adam_history_append_user(s->h, user);
        for (int i = 0; i < img_count; i++)
            adam_history_attach(s->h, types[i], blobs[i], blens[i], NULL);
        int dropped = fc_adam_trim(s);
        pthread_mutex_unlock(&s->lock);
        for (int i = 0; i < img_count; i++) free(blobs[i]);
        if (dropped > 0) {
            char note[32];
            snprintf(note, sizeof note, "trim:%d", dropped);
            agent_push_text(s, FC_AGENT_EV_NOTE, note);
        }

        adam_sync_tools(s, turn_tools);
        adam_abort_reset(s->st); /* 上一轮的 stop 标志不能泄漏到本轮 */
        s->text_seen = false;
        adam_run_result_t res = adam_run(s->st, s->h, NULL);
        pthread_mutex_lock(&s->lock);
        bool stopping = s->stop;
        pthread_mutex_unlock(&s->lock);

        if (res.status == ADAM_OK && !stopping) {
            /* 纯 llm_fn 注入（无 HTTP 流式）时 on_stream 不触发，正文只在
               final_response 里：补一条 TEXT，保证面板看得到回复。真流式已
               逐块发过则不重复。 */
            if (!s->text_seen && res.final_response && res.final_response[0])
                agent_emit_reply(s, res.final_response);
            agent_push_text(s, FC_AGENT_EV_DONE, NULL);
        } else if (res.status != ADAM_OK && res.status != ADAM_ERR_ABORTED && !stopping) {
            /* 失败时 Adam 把 error_msg 或状态文案放进 final_response（adam.c:1335） */
            char msg[FC_AGENT_TEXT_MAX];
            if (res.http_status)
                snprintf(msg, sizeof msg, "%.300s (HTTP %d)",
                         res.final_response ? res.final_response : adam_status_string(res.status),
                         res.http_status);
            else
                snprintf(msg, sizeof msg, "%.300s",
                         res.final_response ? res.final_response : adam_status_string(res.status));
            agent_push_text(s, FC_AGENT_EV_ERROR, msg);
        }
        /* ABORTED / stop：不发事件，等下一条消息（与自研后端一致） */
        adam_run_result_free(&res);
    }
    return NULL;
}

/* ---------- 端点映射（与自研后端一致，UI 填 base URL） ---------- */

int fc_agent_endpoint(const char *base_url, const char *provider, char *out, size_t cap) {
    char t[256];
    size_t n;
    if (!base_url || !out) return 0;
    n = strlen(base_url);
    while (n && base_url[n - 1] == '/') n--;
    if (n == 0 || n >= sizeof t) return 0;
    memcpy(t, base_url, n);
    t[n] = 0;
    bool anthropic = provider && !strcmp(provider, "anthropic");
    if (anthropic) {
        if (strstr(t, "/messages")) return snprintf(out, cap, "%s", t) < (int)cap;
        return snprintf(out, cap, "%s/v1/messages", t) < (int)cap;
    }
    if (strstr(t, "/chat/completions")) return snprintf(out, cap, "%s", t) < (int)cap;
    if (n >= 3 && !strcmp(t + n - 3, "/v1")) return snprintf(out, cap, "%s/chat/completions", t) < (int)cap;
    return snprintf(out, cap, "%s/v1/chat/completions", t) < (int)cap;
}

/* ---------- 公共 API ---------- */

fc_agent_session *fc_agent_start(const char *provider, const char *base_url,
                                 const char *api_key, const char *model,
                                 const char *system_prompt, int context_window) {
    pthread_mutex_lock(&adam_init_lock);
    if (!adam_lib_inited) {
        if (adam_init() != ADAM_OK) { pthread_mutex_unlock(&adam_init_lock); return NULL; }
        adam_lib_inited = 1;
    }
    pthread_mutex_unlock(&adam_init_lock);

    fc_agent_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->input_cond, NULL);
    pthread_cond_init(&s->tool_cond, NULL);
    s->context_window = context_window > 0 ? context_window : FC_AGENT_CTX_DEFAULT;
    s->tools_enabled = true;
    snprintf(s->provider, sizeof s->provider, "%s", provider ? provider : "openai");
    snprintf(s->base_url, sizeof s->base_url, "%s", base_url ? base_url : "");
    snprintf(s->api_key, sizeof s->api_key, "%s", api_key ? api_key : "");
    snprintf(s->model, sizeof s->model, "%s", model ? model : "");
    snprintf(s->system_prompt, sizeof s->system_prompt, "%s",
             system_prompt ? system_prompt : "");

    s->st = adam_create_settings();
    s->h = adam_history_create();
    if (!s->st || !s->h) goto bail;
    bool anthropic = !strcmp(s->provider, "anthropic");
    if (adam_settings_set_provider(s->st,
            anthropic ? ADAM_API_ANTHROPIC : ADAM_API_OPENAI,
            s->api_key[0] ? s->api_key : NULL,
            s->model[0] ? s->model : "gpt-4o") != ADAM_OK) goto bail;
    {
        if (fc_agent_endpoint(s->base_url, s->provider, s->endpoint, sizeof s->endpoint))
            adam_settings_set_base_url(s->st, s->endpoint);
    }
    if (s->system_prompt[0])
        adam_settings_set_instructions(s->st, s->system_prompt);
    adam_settings_set_stream(s->st, adam_on_stream, s);
    /* 截断策略归本层：关掉 Adam 的 LLM 摘要与按条数压缩，也不自动注入日期 */
    s->st->summarize_threshold = 1u << 30;
    s->st->max_history = 1 << 30;
    s->st->inject_datetime = 0;
    if (agent_llm_hook) adam_settings_set_llm_callback(s->st, agent_llm_hook, agent_llm_hook_ctx);
    for (int i = 0; i < FC_AGENT_DEF_COUNT; i++) {
        s->tctx[i].s = s;
        s->tctx[i].name = agent_tool_defs[i * 3];
    }

    if (pthread_create(&s->thread, NULL, agent_thread_main, s) != 0) goto bail;
    s->started = true;
    return s;

bail:
    if (s->st) adam_settings_destroy(s->st);
    if (s->h) adam_history_destroy(s->h);
    pthread_mutex_destroy(&s->lock);
    pthread_cond_destroy(&s->input_cond);
    pthread_cond_destroy(&s->tool_cond);
    free(s);
    return NULL;
}

int fc_agent_pump(fc_agent_session *s, fc_agent_event *out, int max) {
    if (!s || !out || max <= 0) return 0;
    return agent_pop(s, out, max);
}

void fc_agent_set_mode(fc_agent_session *s, int tools_enabled) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    s->tools_enabled = tools_enabled != 0;
    pthread_mutex_unlock(&s->lock);
}

int fc_agent_history_count(fc_agent_session *s) {
    if (!s) return 0;
    pthread_mutex_lock(&s->lock);
    int n = (int)s->h->count;
    pthread_mutex_unlock(&s->lock);
    return n;
}

const char *fc_agent_history_role(fc_agent_session *s, int index) {
    if (!s || index < 0) return "";
    pthread_mutex_lock(&s->lock);
    const char *out = "";
    if ((size_t)index < s->h->count) {
        switch (s->h->items[index].role) {
            case ADAM_ROLE_SYSTEM: out = "system"; break;
            case ADAM_ROLE_USER: out = "user"; break;
            case ADAM_ROLE_ASSISTANT: out = "assistant"; break;
            case ADAM_ROLE_TOOL: out = "tool"; break;
            default: break;
        }
    }
    pthread_mutex_unlock(&s->lock);
    return out; /* 锁外短暂使用，仅限测试钩子（与自研后端约定相同） */
}

void fc_agent_send_attach(fc_agent_session *s, const char *user_text,
                          const char *const *images, int image_count) {
    if (!s || !user_text) return;
    if (!user_text[0] && image_count <= 0) return;
    pthread_mutex_lock(&s->lock);
    snprintf(s->pending_user, sizeof s->pending_user, "%s", user_text);
    int n = image_count > FC_AGENT_ATTACH_MAX ? FC_AGENT_ATTACH_MAX : image_count;
    for (int i = 0; i < n; i++)
        snprintf(s->pending_imgs[i], sizeof s->pending_imgs[i], "%s",
                 images && images[i] ? images[i] : "");
    s->pending_img_count = n;
    s->has_user = true;
    pthread_cond_signal(&s->input_cond);
    pthread_mutex_unlock(&s->lock);
}

void fc_agent_send(fc_agent_session *s, const char *user_text) {
    if (!s || !user_text || !user_text[0]) return;
    fc_agent_send_attach(s, user_text, NULL, 0);
}

void fc_agent_submit_tool_result(fc_agent_session *s, bool approved, const char *result) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    snprintf(s->tool_result, sizeof s->tool_result, "%s", result ? result : "");
    s->tool_approved = approved;
    s->tool_decided = true;
    pthread_cond_signal(&s->tool_cond);
    pthread_mutex_unlock(&s->lock);
}

void fc_agent_stop(fc_agent_session *s) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    s->stop = true;
    s->has_user = false;
    pthread_cond_broadcast(&s->input_cond);
    pthread_cond_broadcast(&s->tool_cond);
    pthread_mutex_unlock(&s->lock);
    if (s->st) adam_abort(s->st); /* 任意线程安全（Adam 契约） */
}

void fc_agent_destroy(fc_agent_session *s) {
    if (!s) return;
    fc_agent_stop(s);
    if (s->started) pthread_join(s->thread, NULL);
    adam_settings_destroy(s->st);
    adam_history_destroy(s->h);
    pthread_mutex_destroy(&s->lock);
    pthread_cond_destroy(&s->input_cond);
    pthread_cond_destroy(&s->tool_cond);
    free(s);
}

/* ---------- 可用性校验（走 Adam 的阻塞请求，非流式、max_tokens=1） ---------- */

int fc_agent_validate(const char *provider, const char *base_url,
                      const char *api_key, const char *model,
                      char *err, size_t cap) {
    if (!provider) provider = "openai";
    if (!api_key || !api_key[0]) { snprintf(err, cap, "no API key configured"); return 0; }
    char endpoint[320];
    if (!fc_agent_endpoint(base_url, provider, endpoint, sizeof endpoint)) {
        snprintf(err, cap, "invalid base URL");
        return 0;
    }
    if (adam_init() != ADAM_OK) { snprintf(err, cap, "adam init failed"); return 0; }
    adam_settings_t *st = adam_create_settings();
    adam_history_t *h = adam_history_create();
    if (!st || !h) {
        snprintf(err, cap, "out of memory");
        if (st) adam_settings_destroy(st);
        if (h) adam_history_destroy(h);
        return 0;
    }
    bool anthropic = !strcmp(provider, "anthropic");
    adam_settings_set_provider(st, anthropic ? ADAM_API_ANTHROPIC : ADAM_API_OPENAI,
                               api_key, model && model[0] ? model : "gpt-4o");
    adam_settings_set_base_url(st, endpoint);
    st->max_tokens = 1;
    st->timeout_ms = 20000;
    st->retry_max = 0;
    st->summarize_threshold = 1u << 30;
    st->max_history = 1 << 30;
    st->inject_datetime = 0;
    if (agent_llm_hook) adam_settings_set_llm_callback(st, agent_llm_hook, agent_llm_hook_ctx);
    adam_run_result_t r = adam_run(st, h, "ping");
    int ok = r.status == ADAM_OK;
    if (!ok) {
        if (r.http_status)
            snprintf(err, cap, "HTTP %d: %.200s", r.http_status,
                     r.final_response ? r.final_response : "");
        else
            snprintf(err, cap, "%s: %.200s", adam_status_string(r.status),
                     r.final_response ? r.final_response : "");
    }
    adam_run_result_free(&r);
    adam_settings_destroy(st);
    adam_history_destroy(h);
    return ok;
}

/* ---------- 异步校验包装（与自研后端一致） ---------- */

struct fc_agent_check {
    char provider[16], base_url[256], api_key[256], model[128];
    char err[256];
    volatile int done;     /* 0 running, 1 usable, 2 failed */
    volatile int orphaned; /* UI 先释放句柄时由线程收尾 */
};

static void *agent_check_thread(void *arg) {
    fc_agent_check *c = arg;
    c->err[0] = 0;
    c->done = fc_agent_validate(c->provider, c->base_url, c->api_key, c->model,
                                c->err, sizeof c->err) ? 1 : 2;
    if (c->orphaned) free(c);
    return NULL;
}

fc_agent_check *fc_agent_check_start(const char *provider, const char *base_url,
                                     const char *api_key, const char *model) {
    fc_agent_check *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    snprintf(c->provider, sizeof c->provider, "%s", provider ? provider : "openai");
    snprintf(c->base_url, sizeof c->base_url, "%s", base_url ? base_url : "");
    snprintf(c->api_key, sizeof c->api_key, "%s", api_key ? api_key : "");
    snprintf(c->model, sizeof c->model, "%s", model ? model : "");
    pthread_t th;
    if (pthread_create(&th, NULL, agent_check_thread, c) != 0) { free(c); return NULL; }
    pthread_detach(th);
    return c;
}

int fc_agent_check_poll(fc_agent_check *c, char *err, size_t cap) {
    if (!c || !c->done) return 0;
    if (err && cap) snprintf(err, cap, "%s", c->err);
    return c->done;
}

void fc_agent_check_free(fc_agent_check *c) {
    if (!c) return;
    if (c->done) free(c);
    else c->orphaned = 1;
}
