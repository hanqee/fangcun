#include "agent.h"
#include "log.h"
#include "cJSON.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#else
#import <Foundation/Foundation.h>
#endif

#define FC_AGENT_QUEUE_MAX 256
#define FC_AGENT_SSE_MAX 8192
#define FC_AGENT_TOOL_NONE (-1)

typedef struct { fc_agent_event ev; } agent_queue_item;

struct fc_agent_session {
    /* shared state, mutex-guarded */
    pthread_mutex_t lock;
    pthread_cond_t input_cond;      /* worker waits for send() */
    pthread_cond_t tool_cond;       /* worker waits for a tool decision */
    pthread_cond_t done_cond;       /* destroy waits for worker exit */
    agent_queue_item events[FC_AGENT_QUEUE_MAX];
    int event_count;
    char pending_user[2048];        /* user message posted by send() */
    char pending_imgs[FC_AGENT_ATTACH_MAX][FC_PATH_CAP]; /* image paths from send_attach() */
    int pending_img_count;
    bool has_user;
    bool stop;
    /* tool proposal under review */
    bool tool_pending;             /* a TOOL event waits for a decision */
    bool tool_decided;
    bool tool_approved;
    char tool_result[FC_AGENT_ARGS_MAX];
    char tool_id[128];             /* id of the tool proposal under review */
    /* request parameters (immutable after start) */
    char provider[16], base_url[256], api_key[256], model[128], system_prompt[4096];
    int context_window;
    /* Agent mode (1) sends tools and proposes calls; Chat mode (0) is
       plain conversation. Guarded by the lock; read per request. */
    bool tools_enabled;
    /* the stream being received (guarded by the lock; flushed into the
       history when the completion marker arrives) */
    char reply_acc[8192];
    bool has_proposal;
    char prop_id[128], prop_name[64], prop_args[FC_AGENT_ARGS_MAX];
    /* conversation; touched by the worker while it runs, and by
       submit_tool_result under the lock before signaling */
    cJSON *messages;
    /* SSE line buffer and tool-fragment accumulators (worker-local) */
    char sse_buf[FC_AGENT_SSE_MAX];
    size_t sse_len;
    bool request_done;          /* macOS: the in-flight request finished */
    char tool_acc_name[FC_AGENT_TOOL_MAX][64];
    char tool_acc_args[FC_AGENT_TOOL_MAX][FC_AGENT_ARGS_MAX];
    char tool_acc_id[FC_AGENT_TOOL_MAX][128];
    int tool_acc_count;
    bool stream_done;
    pthread_t thread;
    bool started;
};

/* ---------- queue ---------- */

static void agent_push_locked(fc_agent_session *s, const fc_agent_event *ev) {
    /* caller holds the lock */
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

static int agent_pop(fc_agent_session *s, fc_agent_event *out, int max) {
    pthread_mutex_lock(&s->lock);
    int n = s->event_count < max ? s->event_count : max;
    for (int i = 0; i < n; i++) out[i] = s->events[i].ev;
    for (int i = 0; i < s->event_count - n; i++) s->events[i] = s->events[i + n];
    s->event_count -= n;
    pthread_mutex_unlock(&s->lock);
    return n;
}

/* ---------- SSE normalization (pure; testable via fc_agent_feed_sse) ---------- */

static void agent_emit_text(fc_agent_session *s, const char *text) {
    fc_agent_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = FC_AGENT_EV_TEXT;
    snprintf(ev.text, sizeof ev.text, "%s", text);
    agent_push_locked(s, &ev);
    size_t used = strlen(s->reply_acc);
    if (used < sizeof s->reply_acc - 1)
        snprintf(s->reply_acc + used, sizeof s->reply_acc - used, "%s", text);
}

/* Flush the finished stream into the conversation history: an assistant
   message carrying the tool call when one was proposed (Agent mode only),
   otherwise the plain text reply. Keeps multi-turn context coherent: the
   tool result appended later must follow its assistant tool_calls. */
static void agent_finalize_stream(fc_agent_session *s) {
    /* caller holds the lock */
    bool anthropic = !strcmp(s->provider, "anthropic");
    if (s->has_proposal) {
        cJSON *msg = cJSON_CreateObject();
        if (anthropic) {
            cJSON_AddStringToObject(msg, "role", "assistant");
            cJSON *content = cJSON_CreateArray();
            if (s->reply_acc[0]) {
                cJSON *tb = cJSON_CreateObject();
                cJSON_AddStringToObject(tb, "type", "text");
                cJSON_AddStringToObject(tb, "text", s->reply_acc);
                cJSON_AddItemToArray(content, tb);
            }
            cJSON *blk = cJSON_CreateObject();
            cJSON_AddStringToObject(blk, "type", "tool_use");
            cJSON_AddStringToObject(blk, "id", s->prop_id);
            cJSON_AddStringToObject(blk, "name", s->prop_name);
            cJSON *input = cJSON_Parse(s->prop_args);
            cJSON_AddItemToObject(blk, "input", input ? input : cJSON_CreateObject());
            cJSON_AddItemToArray(content, blk);
            cJSON_AddItemToObject(msg, "content", content);
        } else {
            cJSON_AddStringToObject(msg, "role", "assistant");
            cJSON_AddStringToObject(msg, "content", "");
            cJSON *tcs = cJSON_CreateArray();
            cJSON *tc = cJSON_CreateObject();
            cJSON_AddStringToObject(tc, "id", s->prop_id);
            cJSON_AddStringToObject(tc, "type", "function");
            cJSON *fn = cJSON_CreateObject();
            cJSON_AddStringToObject(fn, "name", s->prop_name);
            cJSON_AddStringToObject(fn, "arguments", s->prop_args);
            cJSON_AddItemToObject(tc, "function", fn);
            cJSON_AddItemToArray(tcs, tc);
            cJSON_AddItemToObject(msg, "tool_calls", tcs);
        }
        cJSON_AddItemToArray(s->messages, msg);
    } else if (s->reply_acc[0]) {
        cJSON *msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "role", "assistant");
        if (anthropic) {
            cJSON *content = cJSON_CreateArray();
            cJSON *tb = cJSON_CreateObject();
            cJSON_AddStringToObject(tb, "type", "text");
            cJSON_AddStringToObject(tb, "text", s->reply_acc);
            cJSON_AddItemToArray(content, tb);
            cJSON_AddItemToObject(msg, "content", content);
        } else {
            cJSON_AddStringToObject(msg, "content", s->reply_acc);
        }
        cJSON_AddItemToArray(s->messages, msg);
    }
    s->reply_acc[0] = 0;
    s->has_proposal = false;
    s->prop_id[0] = s->prop_name[0] = s->prop_args[0] = 0;
}

static void agent_propose_tool(fc_agent_session *s, int idx) {
    /* caller (agent_feed_sse_locked) already holds the lock */
    if (!s->tools_enabled) return; /* Chat mode: drop the call silently */
    fc_agent_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = FC_AGENT_EV_TOOL;
    snprintf(ev.tool, sizeof ev.tool, "%s", s->tool_acc_name[idx]);
    snprintf(ev.args, sizeof ev.args, "%s", s->tool_acc_args[idx]);
    agent_push_locked(s, &ev);
    snprintf(s->tool_id, sizeof s->tool_id, "%s", s->tool_acc_id[idx]);
    snprintf(s->prop_id, sizeof s->prop_id, "%s", s->tool_acc_id[idx]);
    snprintf(s->prop_name, sizeof s->prop_name, "%s", s->tool_acc_name[idx]);
    snprintf(s->prop_args, sizeof s->prop_args, "%s", s->tool_acc_args[idx]);
    s->has_proposal = true;
    s->tool_pending = true;
}

/* Feed one SSE chunk; may contain partial events. Emits normalized events
   and arms tool_pending when a proposal is complete. */
static void agent_feed_sse_locked(fc_agent_session *s, const char *data, size_t length) {
    for (size_t i = 0; i < length; i++) {
        char c = data[i];
        if (c != '\n') {
            if (s->sse_len < sizeof s->sse_buf - 1) s->sse_buf[s->sse_len++] = c;
            continue;
        }
        s->sse_buf[s->sse_len] = 0;
        char *payload = s->sse_buf;
        char *colon = strchr(payload, ':');
        if (!colon || strncmp(payload, "data", 4)) { s->sse_len = 0; continue; }
        char *rest = colon + 1;
        while (*rest == ' ' || *rest == '\r') rest++;
        if (!strcmp(rest, "[DONE]")) {
            if (!s->stream_done) agent_finalize_stream(s);
            s->stream_done = true; s->sse_len = 0; continue;
        }
        cJSON *obj = cJSON_Parse(rest);
        if (!obj) { s->sse_len = 0; continue; }
        const cJSON *choices = cJSON_GetObjectItem(obj, "choices");
        if (choices && cJSON_IsArray(choices) && cJSON_GetArraySize(choices) > 0) {
            /* OpenAI-compatible: text deltas and tool_calls fragments */
            const cJSON *choice = cJSON_GetArrayItem(choices, 0);
            const cJSON *delta = cJSON_GetObjectItem(choice, "delta");
            if (delta) {
                const cJSON *content = cJSON_GetObjectItem(delta, "content");
                if (content && cJSON_IsString(content) && content->valuestring[0])
                    agent_emit_text(s, content->valuestring);
                const cJSON *tool_calls = cJSON_GetObjectItem(delta, "tool_calls");
                if (tool_calls && cJSON_IsArray(tool_calls)) {
                    int n = cJSON_GetArraySize(tool_calls);
                    for (int t = 0; t < n; t++) {
                        const cJSON *tc = cJSON_GetArrayItem(tool_calls, t);
                        /* Fragments are keyed by "index" (OpenAI streaming
                           convention): only the first carries id and name. */
                        const cJSON *jidx = cJSON_GetObjectItem(tc, "index");
                        int slot = (jidx && cJSON_IsNumber(jidx)) ? jidx->valueint : t;
                        if (slot < 0 || slot >= FC_AGENT_TOOL_MAX) continue;
                        while (s->tool_acc_count <= slot) {
                            int k = s->tool_acc_count++;
                            s->tool_acc_id[k][0] = 0;
                            s->tool_acc_name[k][0] = 0;
                            s->tool_acc_args[k][0] = 0;
                        }
                        const cJSON *id = cJSON_GetObjectItem(tc, "id");
                        if (id && cJSON_IsString(id) && id->valuestring[0])
                            snprintf(s->tool_acc_id[slot], sizeof s->tool_acc_id[slot],
                                     "%s", id->valuestring);
                        const cJSON *fn = cJSON_GetObjectItem(tc, "function");
                        if (!fn) continue;
                        const cJSON *name = cJSON_GetObjectItem(fn, "name");
                        if (name && cJSON_IsString(name) && name->valuestring[0])
                            snprintf(s->tool_acc_name[slot], sizeof s->tool_acc_name[slot],
                                     "%s", name->valuestring);
                        const cJSON *args = cJSON_GetObjectItem(fn, "arguments");
                        if (args && cJSON_IsString(args))
                            snprintf(s->tool_acc_args[slot] + strlen(s->tool_acc_args[slot]),
                                 sizeof s->tool_acc_args[slot] - strlen(s->tool_acc_args[slot]),
                                 "%s", args->valuestring);
                    }
                }
            }
            const cJSON *finish = cJSON_GetObjectItem(choice, "finish_reason");
            if (finish && cJSON_IsString(finish) && !strcmp(finish->valuestring, "tool_calls") &&
                s->tool_acc_count > 0) {
                int first = -1;
                for (int k = 0; k < s->tool_acc_count; k++)
                    if (s->tool_acc_name[k][0] &&
                        (first < 0 || strlen(s->tool_acc_args[k]) > strlen(s->tool_acc_args[first])))
                        first = k;
                if (first >= 0) agent_propose_tool(s, first);
                s->tool_acc_count = 0;
            }
        } else {
            /* Anthropic event stream */
            const cJSON *type = cJSON_GetObjectItem(obj, "type");
            if (type && cJSON_IsString(type)) {
                if (!strcmp(type->valuestring, "content_block_delta")) {
                    const cJSON *d = cJSON_GetObjectItem(obj, "delta");
                    const cJSON *dt = d ? cJSON_GetObjectItem(d, "type") : NULL;
                    if (dt && cJSON_IsString(dt)) {
                        if (!strcmp(dt->valuestring, "text_delta")) {
                            const cJSON *text = d ? cJSON_GetObjectItem(d, "text") : NULL;
                            if (text && cJSON_IsString(text) && text->valuestring[0])
                                agent_emit_text(s, text->valuestring);
                        } else if (!strcmp(dt->valuestring, "input_json_delta") &&
                                   s->tool_acc_count > 0) {
                            const cJSON *pj = d ? cJSON_GetObjectItem(d, "partial_json") : NULL;
                            if (pj && cJSON_IsString(pj) && pj->valuestring[0]) {
                                int last = s->tool_acc_count - 1;
                                snprintf(s->tool_acc_args[last] + strlen(s->tool_acc_args[last]),
                                         sizeof s->tool_acc_args[last] - strlen(s->tool_acc_args[last]),
                                         "%s", pj->valuestring);
                            }
                        }
                    }
                } else if (!strcmp(type->valuestring, "content_block_start")) {
                    const cJSON *block = cJSON_GetObjectItem(obj, "content_block");
                    const cJSON *bt = block ? cJSON_GetObjectItem(block, "type") : NULL;
                    const cJSON *name = block ? cJSON_GetObjectItem(block, "name") : NULL;
                    if (bt && cJSON_IsString(bt) && !strcmp(bt->valuestring, "tool_use") &&
                        name && cJSON_IsString(name) && name->valuestring[0] &&
                        s->tool_acc_count < FC_AGENT_TOOL_MAX) {
                        int idx = s->tool_acc_count++;
                        snprintf(s->tool_acc_name[idx], sizeof s->tool_acc_name[idx],
                                 "%s", name->valuestring);
                        s->tool_acc_args[idx][0] = 0;
                        const cJSON *id = cJSON_GetObjectItem(block, "id");
                        snprintf(s->tool_acc_id[idx], sizeof s->tool_acc_id[idx], "%s",
                                 (id && cJSON_IsString(id)) ? id->valuestring : "");
                    }
                } else if (!strcmp(type->valuestring, "message_stop")) {
                    if (s->tool_acc_count > 0) agent_propose_tool(s, s->tool_acc_count - 1);
                    s->tool_acc_count = 0;
                    if (!s->stream_done) agent_finalize_stream(s);
                    s->stream_done = true;
                }
            }
        }
        cJSON_Delete(obj);
        s->sse_len = 0;
    }
}

int fc_agent_feed_sse(fc_agent_session *s, const char *data, size_t length) {
    if (!s || !data) return 0;
    pthread_mutex_lock(&s->lock);
    agent_feed_sse_locked(s, data, length);
    int done = (int)s->stream_done;
    pthread_mutex_unlock(&s->lock);
    return done;
}

/* ---------- images (base64 + multimodal blocks) ---------- */

static const char b64_alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/* Standard base64 with padding; returns the encoded length (excludes NUL). */
static size_t agent_b64_encode(const unsigned char *in, size_t n, char *out, size_t cap) {
    size_t need = (n + 2) / 3 * 4 + 1;
    if (cap < need) return 0;
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)in[i] << 16;
        if (i + 1 < n) v |= (unsigned)in[i + 1] << 8;
        if (i + 2 < n) v |= (unsigned)in[i + 2];
        out[o++] = b64_alphabet[(v >> 18) & 63];
        out[o++] = b64_alphabet[(v >> 12) & 63];
        out[o++] = i + 1 < n ? b64_alphabet[(v >> 6) & 63] : '=';
        out[o++] = i + 2 < n ? b64_alphabet[v & 63] : '=';
    }
    out[o] = 0;
    return o;
}

typedef struct {
    char mime[16];      /* e.g. "image/png" */
    char *b64;          /* malloc'd payload */
} agent_image;

/* Magic-number sniff only: the providers validate the real image content. */
static int agent_image_mime(const unsigned char *b, size_t n, const char **mime) {
    if (n >= 8 && b[0] == 0x89 && !memcmp(b + 1, "PNG\r\n\x1a\n", 7)) { *mime = "image/png"; return 1; }
    if (n >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) { *mime = "image/jpeg"; return 1; }
    if (n >= 6 && !memcmp(b, "GIF87a", 6)) { *mime = "image/gif"; return 1; }
    if (n >= 6 && !memcmp(b, "GIF89a", 6)) { *mime = "image/gif"; return 1; }
    if (n >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) { *mime = "image/webp"; return 1; }
    return 0;
}

/* Read one image file; *b64 is malloc'd on success. Failures are silent here:
   the worker reports skipped attachments as one NOTE event. */
static int agent_encode_image(const char *path, agent_image *out) {
    const char *mime;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long size = ftell(f);
    if (size < 12 || size > FC_AGENT_IMG_MAX_BYTES) { fclose(f); return 0; }
    rewind(f);
    unsigned char *raw = malloc((size_t)size);
    if (!raw) { fclose(f); return 0; }
    size_t got = fread(raw, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size || !agent_image_mime(raw, got, &mime)) { free(raw); return 0; }
    size_t b64_cap = ((size_t)size + 2) / 3 * 4 + 1;
    char *b64 = malloc(b64_cap);
    if (!b64 || !agent_b64_encode(raw, got, b64, b64_cap)) { free(b64); free(raw); return 0; }
    free(raw);
    snprintf(out->mime, sizeof out->mime, "%s", mime);
    out->b64 = b64;
    return 1;
}

/* ---------- request building ---------- */

static const char *const agent_tool_defs[] = {
    /* name, description, parameters JSON (shared shape) */
    "ide_read_file", "Read a file from the current workspace", "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"}},\"required\":[\"path\"]}",
    "ide_build_run", "Build and run the current project or single file", "{\"type\":\"object\",\"properties\":{},\"required\":[]}",
    "ide_apply_patch", "Propose edits to a file as a patch; pass empty old to create a new file with the new content", "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"},\"old\":{\"type\":\"string\"},\"new\":{\"type\":\"string\"}},\"required\":[\"path\",\"old\",\"new\"]}"
};
#define FC_AGENT_DEF_COUNT 3

/* One image content block in the provider's wire shape. Anthropic nests the
   base64 under source; OpenAI-compatible endpoints take a data URL. */
static cJSON *agent_make_image_block(bool anthropic, const agent_image *img) {
    cJSON *blk = cJSON_CreateObject();
    if (!blk) return NULL;
    if (anthropic) {
        cJSON_AddStringToObject(blk, "type", "image");
        cJSON *src = cJSON_CreateObject();
        cJSON_AddStringToObject(src, "type", "base64");
        cJSON_AddStringToObject(src, "media_type", img->mime);
        cJSON_AddStringToObject(src, "data", img->b64);
        cJSON_AddItemToObject(blk, "source", src);
    } else {
        char *url = malloc(strlen(img->b64) + strlen(img->mime) + 16);
        if (!url) { cJSON_Delete(blk); return NULL; }
        sprintf(url, "data:%s;base64,%s", img->mime, img->b64);
        cJSON_AddStringToObject(blk, "type", "image_url");
        cJSON *iu = cJSON_CreateObject();
        cJSON_AddStringToObject(iu, "url", url);
        free(url);
        cJSON_AddItemToObject(blk, "image_url", iu);
    }
    return blk;
}

/* Message size for the token budget: text stays 4 bytes/token, but an image
   block counts as a flat 1600 tokens with its base64 payload excluded (the
   raw bytes would otherwise dominate the estimate and over-trim history). */
static int agent_msg_tokens(cJSON *m) {
    cJSON *content = m ? cJSON_GetObjectItemCaseSensitive(m, "content") : NULL;
    cJSON *saved[FC_AGENT_ATTACH_MAX];
    char *original[FC_AGENT_ATTACH_MAX];
    int detached = 0, images = 0;
    if (content && cJSON_IsArray(content)) {
        cJSON *blk = NULL;
        cJSON_ArrayForEach(blk, content) {
            cJSON *t = cJSON_GetObjectItemCaseSensitive(blk, "type");
            if (!(t && cJSON_IsString(t))) continue;
            cJSON *payload = NULL;
            if (!strcmp(t->valuestring, "image")) {
                cJSON *src = cJSON_GetObjectItemCaseSensitive(blk, "source");
                payload = src ? cJSON_GetObjectItemCaseSensitive(src, "data") : NULL;
            } else if (!strcmp(t->valuestring, "image_url")) {
                cJSON *iu = cJSON_GetObjectItemCaseSensitive(blk, "image_url");
                payload = iu ? cJSON_GetObjectItemCaseSensitive(iu, "url") : NULL;
            }
            if (!payload || !cJSON_IsString(payload)) continue;
            images++;
            if (detached < FC_AGENT_ATTACH_MAX) {
                saved[detached] = payload;
                original[detached] = payload->valuestring;
                payload->valuestring = "";
                detached++;
            }
        }
    }
    char *js = m ? cJSON_PrintUnformatted(m) : NULL;
    int t = js ? (int)((strlen(js) + 3) / 4) : 0;
    free(js);
    for (int i = 0; i < detached; i++) saved[i]->valuestring = original[i];
    return t + images * 1600;
}

/* True when a head message would be an orphaned tool result: OpenAI packs it
   as role "tool"; Anthropic nests tool_result blocks inside a user message. */
static int agent_msg_is_orphan_tool_result(cJSON *m) {
    cJSON *role = m ? cJSON_GetObjectItemCaseSensitive(m, "role") : NULL;
    if (!role || !cJSON_IsString(role)) return 0;
    if (!strcmp(role->valuestring, "tool")) return 1;
    cJSON *content = cJSON_GetObjectItemCaseSensitive(m, "content");
    if (strcmp(role->valuestring, "user") || !content || !cJSON_IsArray(content)) return 0;
    bool has_tool_result = false, has_other = false;
    cJSON *blk = NULL;
    cJSON_ArrayForEach(blk, content) {
        cJSON *t = cJSON_GetObjectItemCaseSensitive(blk, "type");
        if (t && cJSON_IsString(t) && !strcmp(t->valuestring, "tool_result"))
            has_tool_result = true;
        else
            has_other = true;
    }
    return has_tool_result && !has_other;
}

/* A trimmed history must start on a plain user turn: orphaned tool results
   are invalid on both formats, and Anthropic rejects a leading assistant. */
static int agent_msg_unsafe_head(cJSON *m) {
    if (agent_msg_is_orphan_tool_result(m)) return 1;
    cJSON *role = m ? cJSON_GetObjectItemCaseSensitive(m, "role") : NULL;
    return role && cJSON_IsString(role) && !strcmp(role->valuestring, "assistant");
}

int fc_agent_trim_json(struct cJSON *array, int budget_tokens) {
    cJSON *messages = array;
    if (!messages || budget_tokens <= 0) return 0;
    int head = 0;
    cJSON *first = cJSON_GetArrayItem(messages, 0);
    cJSON *first_role = first ? cJSON_GetObjectItemCaseSensitive(first, "role") : NULL;
    if (first_role && cJSON_IsString(first_role) &&
        !strcmp(first_role->valuestring, "system")) head = 1;
    int total = 0, n = cJSON_GetArraySize(messages);
    for (int i = 0; i < n; i++) total += agent_msg_tokens(cJSON_GetArrayItem(messages, i));
    int dropped = 0;
    while (total > budget_tokens && cJSON_GetArraySize(messages) - head > 1) {
        cJSON *m = cJSON_GetArrayItem(messages, head);
        total -= agent_msg_tokens(m);
        cJSON_DeleteItemFromArray(messages, head);
        dropped++;
        while (cJSON_GetArraySize(messages) - head > 1 &&
               agent_msg_unsafe_head(cJSON_GetArrayItem(messages, head))) {
            cJSON *orphan = cJSON_GetArrayItem(messages, head);
            total -= agent_msg_tokens(orphan);
            cJSON_DeleteItemFromArray(messages, head);
            dropped++;
        }
    }
    return dropped;
}

static char *agent_build_body(fc_agent_session *s) {
    bool anthropic = !strcmp(s->provider, "anthropic");
    int dropped = fc_agent_trim_json(s->messages, s->context_window);
    if (dropped > 0) {
        fc_agent_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = FC_AGENT_EV_NOTE;
        snprintf(ev.text, sizeof ev.text, "trim:%d", dropped);
        agent_push(s, &ev);
    }
    cJSON *root = cJSON_CreateObject();
    bool tools_enabled;
    pthread_mutex_lock(&s->lock);
    tools_enabled = s->tools_enabled;
    pthread_mutex_unlock(&s->lock);
    if (tools_enabled) {
        cJSON *tools = cJSON_CreateArray();
        for (int i = 0; i < FC_AGENT_DEF_COUNT; i++) {
            cJSON *tool = cJSON_CreateObject();
            if (anthropic) {
                cJSON_AddStringToObject(tool, "name", agent_tool_defs[i * 3]);
                cJSON_AddStringToObject(tool, "description", agent_tool_defs[i * 3 + 1]);
                cJSON *schema = cJSON_Parse(agent_tool_defs[i * 3 + 2]);
                cJSON_AddItemToObject(tool, "input_schema", schema);
            } else {
                cJSON *fn = cJSON_CreateObject();
                cJSON_AddStringToObject(fn, "name", agent_tool_defs[i * 3]);
                cJSON_AddStringToObject(fn, "description", agent_tool_defs[i * 3 + 1]);
                cJSON *params = cJSON_Parse(agent_tool_defs[i * 3 + 2]);
                cJSON_AddItemToObject(fn, "parameters", params);
                cJSON_AddItemToObject(tool, "function", fn);
                cJSON_AddStringToObject(tool, "type", "function");
            }
            cJSON_AddItemToArray(tools, tool);
        }
        cJSON_AddItemToObject(root, "tools", tools);
    }
    cJSON_AddBoolToObject(root, "stream", 1);
    cJSON_AddStringToObject(root, "model", s->model[0] ? s->model : "gpt-4o");
    if (anthropic) {
        if (s->system_prompt[0]) cJSON_AddStringToObject(root, "system", s->system_prompt);
        cJSON *msgs = cJSON_Duplicate(s->messages, 1);
        cJSON_AddItemToObject(root, "messages", msgs);
    } else {
        cJSON *msgs = cJSON_Duplicate(s->messages, 1);
        cJSON_AddItemToObject(root, "messages", msgs);
    }
    char *printed = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return printed;
}

static void agent_append_user(fc_agent_session *s, const char *text,
                              const agent_image *imgs, int img_count) {
    bool anthropic = !strcmp(s->provider, "anthropic");
    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "role", "user");
    if (anthropic) {
        cJSON *content = cJSON_CreateArray();
        if (text && text[0]) {
            cJSON *block = cJSON_CreateObject();
            cJSON_AddStringToObject(block, "type", "text");
            cJSON_AddStringToObject(block, "text", text);
            cJSON_AddItemToArray(content, block);
        }
        for (int i = 0; i < img_count; i++) {
            cJSON *blk = agent_make_image_block(1, &imgs[i]);
            if (blk) cJSON_AddItemToArray(content, blk);
        }
        cJSON_AddItemToObject(msg, "content", content);
    } else if (img_count > 0) {
        /* OpenAI-compatible: a content array only when images are present;
           plain string content keeps older endpoints happy. */
        cJSON *content = cJSON_CreateArray();
        if (text && text[0]) {
            cJSON *block = cJSON_CreateObject();
            cJSON_AddStringToObject(block, "type", "text");
            cJSON_AddStringToObject(block, "text", text);
            cJSON_AddItemToArray(content, block);
        }
        for (int i = 0; i < img_count; i++) {
            cJSON *blk = agent_make_image_block(0, &imgs[i]);
            if (blk) cJSON_AddItemToArray(content, blk);
        }
        cJSON_AddItemToObject(msg, "content", content);
    } else {
        cJSON_AddStringToObject(msg, "content", text);
    }
    cJSON_AddItemToArray(s->messages, msg);
}

static void agent_append_tool_result(fc_agent_session *s, bool anthropic,
                                    const char *id, const char *result) {
    cJSON *msg = cJSON_CreateObject();
    if (anthropic) {
        cJSON *content = cJSON_CreateArray();
        cJSON *block = cJSON_CreateObject();
        cJSON_AddStringToObject(block, "type", "tool_result");
        cJSON_AddStringToObject(block, "tool_use_id", id);
        cJSON_AddStringToObject(block, "content", result);
        cJSON_AddItemToArray(content, block);
        cJSON_AddStringToObject(msg, "role", "user");
        cJSON_AddItemToObject(msg, "content", content);
    } else {
        cJSON_AddStringToObject(msg, "role", "tool");
        cJSON_AddStringToObject(msg, "tool_call_id", id);
        cJSON_AddStringToObject(msg, "content", result);
    }
    cJSON_AddItemToArray(s->messages, msg);
}

/* ---------- platform HTTP ---------- */

/* Map a configured base URL to the chat endpoint. Tolerates bases that already
   carry the full endpoint, end with /v1 (OpenAI SDK convention), or are bare
   hosts (Anthropic SDK convention). Returns 0 when the result would overflow. */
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

/* ---------- availability check ---------- */

static char *agent_validate_body(const char *provider, const char *model) {
    bool anthropic = provider && !strcmp(provider, "anthropic");
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", model);
    cJSON_AddNumberToObject(root, "max_tokens", 1);
    cJSON *msgs = cJSON_CreateArray();
    cJSON *m = cJSON_CreateObject();
    cJSON_AddStringToObject(m, "role", "user");
    if (anthropic) {
        cJSON *content = cJSON_CreateArray();
        cJSON *blk = cJSON_CreateObject();
        cJSON_AddStringToObject(blk, "type", "text");
        cJSON_AddStringToObject(blk, "text", "ping");
        cJSON_AddItemToArray(content, blk);
        cJSON_AddItemToObject(m, "content", content);
    } else {
        cJSON_AddStringToObject(m, "content", "ping");
    }
    cJSON_AddItemToArray(msgs, m);
    cJSON_AddItemToObject(root, "messages", msgs);
    char *printed = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return printed;
}

#ifdef _WIN32
int fc_agent_validate(const char *provider, const char *base_url,
                      const char *api_key, const char *model,
                      char *err, size_t cap) {
    if (!provider) provider = "openai";
    char endpoint[320];
    char scheme[16], host8[256], path8[512] = "";
    int port = 443;
    if (!fc_agent_endpoint(base_url, provider, endpoint, sizeof endpoint) ||
        sscanf(endpoint, "%15[a-z]://%255[^:/]%511[^\n]", scheme, host8, path8) < 2 ||
        !host8[0]) {
        snprintf(err, cap, "invalid base URL");
        return 0;
    }
    if (!strcmp(scheme, "http")) port = 80;
    if (!path8[0]) snprintf(path8, sizeof path8, "/");
    wchar_t host[256], path[512];
    if (!MultiByteToWideChar(CP_UTF8, 0, host8, -1, host, 256) ||
        !MultiByteToWideChar(CP_UTF8, 0, path8, -1, path, 512)) {
        snprintf(err, cap, "invalid base URL");
        return 0;
    }
    char *body = agent_validate_body(provider, model);
    if (!body) { snprintf(err, cap, "out of memory"); return 0; }
    int rc = 0;
    HINTERNET ses = WinHttpOpen(L"FangcunAgent/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { free(body); snprintf(err, cap, "WinHttpOpen failed"); return 0; }
    WinHttpSetTimeouts(ses, 5000, 8000, 8000, 15000);
    HINTERNET con = WinHttpConnect(ses, host, (INTERNET_PORT)port, 0);
    if (!con) { WinHttpCloseHandle(ses); free(body); snprintf(err, cap, "cannot reach host"); return 0; }
    HINTERNET req = WinHttpOpenRequest(con, L"POST", path, NULL, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       !strcmp(scheme, "https") ? WINHTTP_FLAG_SECURE : 0);
    if (!req) goto wdone;
    {
        char auth_hdr[320];
        if (!strcmp(provider, "anthropic"))
            snprintf(auth_hdr, sizeof auth_hdr, "x-api-key: %s\r\nanthropic-version: 2023-06-01", api_key);
        else
            snprintf(auth_hdr, sizeof auth_hdr, "Authorization: Bearer %s", api_key);
        wchar_t wauth[640], wct[64];
        MultiByteToWideChar(CP_UTF8, 0, auth_hdr, -1, wauth, 640);
        MultiByteToWideChar(CP_UTF8, 0, "content-type: application/json", -1, wct, 64);
        if (!WinHttpSendRequest(req, wauth, 0, (LPVOID)body, (DWORD)strlen(body),
                                (DWORD)strlen(body), 0) ||
            !WinHttpReceiveResponse(req, NULL)) {
            snprintf(err, cap, "request failed or timed out");
            goto wdone;
        }
        DWORD status = 0, len = sizeof status;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            NULL, &status, &len, NULL);
        if (status == 200) { rc = 1; goto wdone; }
        char resp[256];
        size_t got = 0;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0) break;
            DWORD read = 0;
            if (got < sizeof resp - 1 &&
                WinHttpReadData(req, resp + got, (DWORD)(sizeof resp - 1 - got), &read))
                got += read;
            else break;
        }
        resp[got] = 0;
        snprintf(err, cap, "HTTP %lu: %s", (unsigned long)status, resp);
    }
wdone:
    if (req) WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    free(body);
    return rc;
}
#else
int fc_agent_validate(const char *provider, const char *base_url,
                      const char *api_key, const char *model,
                      char *err, size_t cap) {
    if (!provider) provider = "openai";
    char endpoint[320];
    if (!fc_agent_endpoint(base_url, provider, endpoint, sizeof endpoint)) {
        snprintf(err, cap, "invalid base URL");
        return 0;
    }
    NSURL *nsurl = [NSURL URLWithString:[NSString stringWithUTF8String:endpoint]];
    if (!nsurl) { snprintf(err, cap, "invalid base URL"); return 0; }
    char *body = agent_validate_body(provider, model);
    if (!body) { snprintf(err, cap, "out of memory"); return 0; }
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:nsurl];
    [request setHTTPMethod:@"POST"];
    [request setTimeoutInterval:20];
    if (!strcmp(provider, "anthropic")) {
        [request setValue:[NSString stringWithUTF8String:api_key]
          forHTTPHeaderField:@"x-api-key"];
        [request setValue:@"2023-06-01" forHTTPHeaderField:@"anthropic-version"];
    } else {
        NSString *bearer = [NSString stringWithFormat:@"Bearer %s", api_key];
        [request setValue:bearer forHTTPHeaderField:@"Authorization"];
    }
    [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    [request setHTTPBody:[NSData dataWithBytes:body length:strlen(body)]];
    free(body);
    NSURLSessionConfiguration *cfg = [NSURLSessionConfiguration defaultSessionConfiguration];
    cfg.timeoutIntervalForRequest = 20;
    NSURLSession *session = [NSURLSession sessionWithConfiguration:cfg];
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block NSInteger status = 0;
    __block NSData *rdata = nil;
    __block NSError *nserr = nil;
    NSURLSessionDataTask *task = [session
        dataTaskWithRequest:request
        completionHandler:^(NSData *d, NSURLResponse *r, NSError *e) {
            rdata = d; nserr = e;
            if ([r isKindOfClass:[NSHTTPURLResponse class]])
                status = [(NSHTTPURLResponse *)r statusCode];
            dispatch_semaphore_signal(sem);
        }];
    [task resume];
    long timed = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW,
                                                            (int64_t)25 * NSEC_PER_SEC));
    [session finishTasksAndInvalidate];
    if (timed) { snprintf(err, cap, "request timed out"); return 0; }
    if (nserr) {
        snprintf(err, cap, "%s", [[nserr localizedDescription] UTF8String]);
        return 0;
    }
    if (status == 200) return 1;
    NSString *text = rdata
        ? [[NSString alloc] initWithData:rdata encoding:NSUTF8StringEncoding] : nil;
    snprintf(err, cap, "HTTP %ld: %.200s", (long)status, text ? [text UTF8String] : "");
    return 0;
}
#endif

/* ---------- async availability check (shared, runs fc_agent_validate off-thread) ---------- */

struct fc_agent_check {
    char provider[16], base_url[256], api_key[256], model[128];
    char err[256];
    volatile int done;     /* 0 running, 1 usable, 2 failed */
    volatile int orphaned; /* UI released the handle before done; thread frees */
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
    else c->orphaned = 1; /* the worker thread frees it when the request lands */
}

#ifdef _WIN32
/* Blocking WinHTTP stream: feeds SSE chunks into the normalizer. */
static bool agent_http_stream(fc_agent_session *s, const char *body) {
    bool ok = false;
    /* parse the chat endpoint URL (scheme://host[:port]/path) */
    char endpoint[320];
    char scheme[16], host8[256], path8[512] = "";
    int port = 443;
    if (!fc_agent_endpoint(s->base_url, s->provider, endpoint, sizeof endpoint) ||
        sscanf(endpoint, "%15[a-z]://%255[^:/]%511[^\n]", scheme, host8, path8) < 2 ||
        !host8[0]) return false;
    if (!strcmp(scheme, "http")) port = 80;
    if (!path8[0]) snprintf(path8, sizeof path8, "/");
    FC_LOGI("agent", "stream %s://%s:%d%s", scheme, host8, port, path8);
    wchar_t host[256], path[512];
    int n = MultiByteToWideChar(CP_UTF8, 0, host8, -1, host, 256);
    int m = MultiByteToWideChar(CP_UTF8, 0, path8, -1, path, 512);
    if (!n || !m) return false;
    HINTERNET ses = WinHttpOpen(L"FangcunAgent/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, host, (INTERNET_PORT)port, 0);
    HINTERNET req = NULL; /* done: closes it unconditionally if set below */
    if (!con) goto done;
    req = WinHttpOpenRequest(con, L"POST", path, NULL, WINHTTP_NO_REFERER,
                             WINHTTP_DEFAULT_ACCEPT_TYPES,
                             !strcmp(scheme, "https") ? WINHTTP_FLAG_SECURE : 0);
    if (!req) goto done;
    /* auth + content type: Anthropic uses x-api-key, OpenAI-compatible uses Bearer. */
    char auth_hdr[320], ctype[64];
    if (!strcmp(s->provider, "anthropic")) {
        snprintf(auth_hdr, sizeof auth_hdr, "x-api-key: %s", s->api_key);
        snprintf(ctype, sizeof ctype, "content-type: application/json");
    } else {
        snprintf(auth_hdr, sizeof auth_hdr, "Authorization: Bearer %s", s->api_key);
        snprintf(ctype, sizeof ctype, "content-type: application/json");
    }
    wchar_t wauth[512], wct[128];
    int aw = MultiByteToWideChar(CP_UTF8, 0, auth_hdr, -1, wauth, 512);
    int cw = MultiByteToWideChar(CP_UTF8, 0, ctype, -1, wct, 128);
    if (!aw || !cw) goto done;
    if (!WinHttpSendRequest(req, wauth, 0, (LPVOID)body, (DWORD)strlen(body),
                            (DWORD)strlen(body), 0)) {
        FC_LOGE("agent", "stream send failed gle=%lu", (unsigned long)GetLastError());
        goto done;
    }
    if (!WinHttpReceiveResponse(req, NULL)) {
        FC_LOGE("agent", "stream receive failed gle=%lu", (unsigned long)GetLastError());
        goto done;
    }
    DWORD status = 0;
    DWORD len = sizeof status;
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        NULL, &status, &len, NULL);
    if (status != 200) {
        FC_LOGW("agent", "stream HTTP %lu", (unsigned long)status);
        fc_agent_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = FC_AGENT_EV_ERROR;
        snprintf(ev.text, sizeof ev.text, "HTTP %lu", (unsigned long)status);
        agent_push(s, &ev);
        goto done;
    }
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0) break;
        char *buf = malloc(avail + 1);
        if (!buf) break;
        DWORD read = 0;
        if (!WinHttpReadData(req, buf, avail, &read) || read == 0) { free(buf); break; }
        buf[read] = 0;
        pthread_mutex_lock(&s->lock);
        agent_feed_sse_locked(s, buf, read);
        pthread_mutex_unlock(&s->lock);
        free(buf);
    }
    ok = true;
done:
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}
#else
/* macOS: NSURLSession with a data delegate; the worker thread blocks on a
   semaphore while the delegate queue feeds SSE chunks. */
@interface FCAgentDelegate : NSObject <NSURLSessionDataDelegate>
@property void *session;
@property pthread_mutex_t *done_lock;
@property pthread_cond_t *done_cond;
@property NSInteger status;
@property NSMutableData *errBody;
@property BOOL failed;
@end
@implementation FCAgentDelegate
- (void)URLSession:(NSURLSession *)session
        dataTask:(NSURLSessionDataTask *)task
didReceiveResponse:(NSURLResponse *)response
 completionHandler:(void (^)(NSURLSessionResponseDisposition))handler {
    if ([response isKindOfClass:[NSHTTPURLResponse class]])
        self.status = [(NSHTTPURLResponse *)response statusCode];
    if (self.status != 0 && self.status != 200) self.errBody = [NSMutableData data];
    handler(NSURLSessionResponseAllow);
}
- (void)URLSession:(NSURLSession *)session
        dataTask:(NSURLSessionDataTask *)task
    didReceiveData:(NSData *)data {
    if (self.errBody) {
        if (self.errBody.length < 1024) [self.errBody appendData:data];
        return;
    }
    fc_agent_session *s = (fc_agent_session *)self.session;
    const char *bytes = (const char *)[data bytes];
    pthread_mutex_lock(&s->lock);
    agent_feed_sse_locked(s, bytes, [data length]);
    pthread_mutex_unlock(&s->lock);
}
- (void)URLSession:(NSURLSession *)session
              task:(NSURLSessionTask *)task
didCompleteWithError:(NSError *)error {
    fc_agent_session *s = (fc_agent_session *)self.session;
    if (error) {
        fc_agent_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = FC_AGENT_EV_ERROR;
        snprintf(ev.text, sizeof ev.text, "%s", [[error localizedDescription] UTF8String]);
        agent_push(s, &ev);
        self.failed = YES;
    } else if (self.status != 0 && self.status != 200) {
        fc_agent_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = FC_AGENT_EV_ERROR;
        NSString *body = self.errBody.length
            ? [[NSString alloc] initWithData:self.errBody encoding:NSUTF8StringEncoding] : nil;
        snprintf(ev.text, sizeof ev.text, "HTTP %ld: %s", (long)self.status,
                 body ? [body UTF8String] : "");
        agent_push(s, &ev);
        self.failed = YES;
    }
    pthread_mutex_lock(self.done_lock);
    s->request_done = true;
    pthread_cond_signal(self.done_cond);
    pthread_mutex_unlock(self.done_lock);
}
@end

static bool agent_http_stream(fc_agent_session *s, const char *body) {
    bool ok = false;
    char endpoint[320];
    if (!fc_agent_endpoint(s->base_url, s->provider, endpoint, sizeof endpoint)) return false;
    NSString *url = [NSString stringWithUTF8String:endpoint];
    NSURL *nsurl = [NSURL URLWithString:url];
    if (!nsurl) return false;
    FC_LOGI("agent", "stream %s", endpoint);
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:nsurl];
    [request setHTTPMethod:@"POST"];
    if (!strcmp(s->provider, "anthropic")) {
        [request setValue:[NSString stringWithUTF8String:s->api_key]
          forHTTPHeaderField:@"x-api-key"];
        [request setValue:@"2023-06-01" forHTTPHeaderField:@"anthropic-version"];
    } else {
        NSString *bearer = [NSString stringWithFormat:@"Bearer %s", s->api_key];
        [request setValue:bearer forHTTPHeaderField:@"Authorization"];
    }
    [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    [request setHTTPBody:[NSData dataWithBytes:body length:strlen(body)]];
    FCAgentDelegate *delegate = [[FCAgentDelegate alloc] init];
    delegate.session = s;
    delegate.done_lock = &s->lock;
    delegate.done_cond = &s->done_cond;
    NSOperationQueue *queue = [[NSOperationQueue alloc] init];
    NSURLSession *session = [NSURLSession sessionWithConfiguration:
        [NSURLSessionConfiguration defaultSessionConfiguration]
        delegate:delegate delegateQueue:queue];
    NSURLSessionDataTask *task = [session dataTaskWithRequest:request];
    s->sse_len = 0;
    s->request_done = false;
    [task resume];
    pthread_mutex_lock(&s->lock);
    while (!s->request_done && !s->stop)
        pthread_cond_wait(&s->done_cond, &s->lock);
    bool stopped = s->stop;
    pthread_mutex_unlock(&s->lock);
    ok = !stopped && !delegate.failed;
    if (!ok) FC_LOGW("agent", "stream finished stopped=%d failed=%d", (int)stopped, (int)delegate.failed);
    return ok;
}
#endif

/* ---------- worker loop ---------- */

static void *agent_thread_main(void *arg) {
    fc_agent_session *s = arg;
    for (;;) {
        pthread_mutex_lock(&s->lock);
        while (!s->has_user && !s->stop) pthread_cond_wait(&s->input_cond, &s->lock);
        if (s->stop) { pthread_mutex_unlock(&s->lock); break; }
        char user[2048];
        char paths[FC_AGENT_ATTACH_MAX][FC_PATH_CAP];
        int path_count = 0;
        /* the lock is held from the wait above: copy the pending turn, release */
        snprintf(user, sizeof user, "%s", s->pending_user);
        path_count = s->pending_img_count;
        for (int i = 0; i < path_count; i++)
            snprintf(paths[i], sizeof paths[i], "%s", s->pending_imgs[i]);
        s->pending_img_count = 0;
        s->has_user = false;
        pthread_mutex_unlock(&s->lock);

        if (!s->api_key[0]) {
            fc_agent_event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = FC_AGENT_EV_ERROR;
            snprintf(ev.text, sizeof ev.text, "%s", "no API key configured");
            agent_push(s, &ev);
            continue;
        }
        agent_image imgs[FC_AGENT_ATTACH_MAX];
        int img_count = 0, skipped = 0;
        for (int i = 0; i < path_count; i++) {
            if (agent_encode_image(paths[i], &imgs[img_count])) img_count++;
            else skipped++;
        }
        if (skipped) {
            fc_agent_event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = FC_AGENT_EV_NOTE;
            snprintf(ev.text, sizeof ev.text, "imgskip:%d", skipped);
            agent_push(s, &ev);
        }
        if (!user[0] && img_count == 0) continue; /* nothing to send */
        agent_append_user(s, user, imgs, img_count);
        for (int i = 0; i < img_count; i++) free(imgs[i].b64);

        bool turn_over = false;
        while (!turn_over && !s->stop) {
            pthread_mutex_lock(&s->lock);
            s->tool_acc_count = 0;
            s->sse_len = 0;
            s->stream_done = false;
            s->reply_acc[0] = 0;
            s->has_proposal = false;
            pthread_mutex_unlock(&s->lock);
            char *body = agent_build_body(s);
            bool http_ok = agent_http_stream(s, body);
            free(body);
            if (!s->stop) {
                /* force the last buffered line (e.g. "data: [DONE]" without a
                   trailing newline) through the normalizer */
                pthread_mutex_lock(&s->lock);
                agent_feed_sse_locked(s, "\n", 1);
                pthread_mutex_unlock(&s->lock);
            }
            if (s->stop) break;
            if (!http_ok && !s->stream_done) {
                /* the HTTP layer already pushed an ERROR event on failure */
                turn_over = true;
                break;
            }
            bool proposed_tool = false;
            pthread_mutex_lock(&s->lock);
            proposed_tool = s->tool_pending;
            pthread_mutex_unlock(&s->lock);
            if (proposed_tool) {
                /* wait for the UI's approve/reject decision */
                pthread_mutex_lock(&s->lock);
                while (!s->tool_decided && !s->stop)
                    pthread_cond_wait(&s->tool_cond, &s->lock);
                bool approved = s->tool_approved;
                char result[FC_AGENT_ARGS_MAX];
                snprintf(result, sizeof result, "%s", s->tool_result);
                s->tool_decided = false;
                s->tool_pending = false;
                pthread_mutex_unlock(&s->lock);
                if (s->stop) break;
                /* the UI executed the tool (or rejected it); append the result
                   and let the loop issue the follow-up request */
                pthread_mutex_lock(&s->lock);
                char id[128];
                snprintf(id, sizeof id, "%s", s->tool_id);
                pthread_mutex_unlock(&s->lock);
                agent_append_tool_result(s, !strcmp(s->provider, "anthropic"),
                                         id, approved ? result : "rejected by user");
                continue;
            }
            pthread_mutex_lock(&s->lock);
            turn_over = s->stream_done;
            bool done = s->stream_done;
            pthread_mutex_unlock(&s->lock);
            if (!done) {
                /* stream ended without [DONE]/message_stop: protocol error */
                fc_agent_event ev;
                memset(&ev, 0, sizeof ev);
                ev.type = FC_AGENT_EV_ERROR;
                snprintf(ev.text, sizeof ev.text, "%s", "stream ended without a completion marker");
                agent_push(s, &ev);
                turn_over = true;
            }
        }
        if (!s->stop) {
            fc_agent_event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = FC_AGENT_EV_DONE;
            agent_push(s, &ev);
        }
    }
    pthread_mutex_lock(&s->lock);
    pthread_cond_signal(&s->done_cond);
    pthread_mutex_unlock(&s->lock);
    return NULL;
}

/* ---------- public API ---------- */

fc_agent_session *fc_agent_start(const char *provider, const char *base_url,
                                 const char *api_key, const char *model,
                                 const char *system_prompt, int context_window) {
    fc_agent_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->input_cond, NULL);
    pthread_cond_init(&s->tool_cond, NULL);
    pthread_cond_init(&s->done_cond, NULL);
    s->context_window = context_window > 0 ? context_window : FC_AGENT_CTX_DEFAULT;
    s->tools_enabled = true;
    snprintf(s->provider, sizeof s->provider, "%s", provider ? provider : "openai");
    snprintf(s->base_url, sizeof s->base_url, "%s", base_url ? base_url : "");
    snprintf(s->api_key, sizeof s->api_key, "%s", api_key ? api_key : "");
    snprintf(s->model, sizeof s->model, "%s", model ? model : "");
    snprintf(s->system_prompt, sizeof s->system_prompt, "%s",
             system_prompt ? system_prompt : "");
    s->messages = cJSON_CreateArray();
    if (!s->messages) { free(s); return NULL; }
    /* OpenAI-compatible wire format carries the system prompt as a message;
       add it once, not per request. */
    if (strcmp(s->provider, "anthropic") && s->system_prompt[0]) {
        cJSON *sys = cJSON_CreateObject();
        cJSON_AddStringToObject(sys, "role", "system");
        cJSON_AddStringToObject(sys, "content", s->system_prompt);
        cJSON_AddItemToArray(s->messages, sys);
    }
    if (pthread_create(&s->thread, NULL, agent_thread_main, s) != 0) {
        cJSON_Delete(s->messages);
        free(s);
        return NULL;
    }
    s->started = true;
    return s;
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
    int n = s->messages ? cJSON_GetArraySize(s->messages) : 0;
    pthread_mutex_unlock(&s->lock);
    return n;
}

const char *fc_agent_history_role(fc_agent_session *s, int index) {
    if (!s) return "";
    pthread_mutex_lock(&s->lock);
    const cJSON *m = cJSON_GetArrayItem(s->messages, index);
    const cJSON *r = m ? cJSON_GetObjectItem(m, "role") : NULL;
    /* The string lives in the tree; headless tests read it while the worker
       is idle, which is the only supported use. */
    const char *out = (r && cJSON_IsString(r)) ? r->valuestring : "";
    pthread_mutex_unlock(&s->lock);
    return out;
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

int fc_agent_image_block_test(const char *provider, const char *path,
                              char *out, size_t cap) {
    agent_image img;
    if (!out || cap < 4 || !agent_encode_image(path, &img)) return 0;
    cJSON *blk = agent_make_image_block(!strcmp(provider ? provider : "", "anthropic"), &img);
    free(img.b64);
    if (!blk) return 0;
    char *printed = cJSON_PrintUnformatted(blk);
    cJSON_Delete(blk);
    if (!printed) return 0;
    int fits = strlen(printed) < cap;
    if (fits) snprintf(out, cap, "%s", printed);
    free(printed);
    return fits;
}

void fc_agent_submit_tool_result(fc_agent_session *s, bool approved, const char *result) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    snprintf(s->tool_result, sizeof s->tool_result, "%s", result ? result : "");
    s->tool_approved = approved;
    s->tool_decided = true;
    pthread_mutex_unlock(&s->lock);
    pthread_mutex_lock(&s->lock);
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
}

void fc_agent_destroy(fc_agent_session *s) {
    if (!s) return;
    fc_agent_stop(s);
    if (s->started) pthread_join(s->thread, NULL);
    cJSON_Delete(s->messages);
    pthread_mutex_destroy(&s->lock);
    pthread_cond_destroy(&s->input_cond);
    pthread_cond_destroy(&s->tool_cond);
    pthread_cond_destroy(&s->done_cond);
    free(s);
}

/* ---------- 会话持久化：仅 Adam 后端提供（决策 0002），自研后端一律不支持 ---------- */
fc_agent_store *fc_agent_store_open(void) { return NULL; }
void fc_agent_store_close(fc_agent_store *st) { (void)st; }
int fc_agent_store_save(fc_agent_store *st, fc_agent_session *s,
                        char *id, size_t id_cap, const char *title) {
    (void)st; (void)s; (void)id; (void)id_cap; (void)title; return 0;
}
int fc_agent_store_load(fc_agent_store *st, fc_agent_session *s, const char *id) {
    (void)st; (void)s; (void)id; return 0;
}
int fc_agent_store_remove(fc_agent_store *st, const char *id) {
    (void)st; (void)id; return 0;
}
int fc_agent_store_list(fc_agent_store *st, char ***ids, char ***titles) {
    (void)st;
    if (ids) *ids = NULL;
    if (titles) *titles = NULL;
    return -1;
}
void fc_agent_store_list_free(char **ids, char **titles, int count) {
    (void)ids; (void)titles; (void)count;
}
char *fc_agent_history_json(fc_agent_session *s) { (void)s; return NULL; }
