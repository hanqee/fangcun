#include "agent.h"
#include "cJSON.h"
#include <pthread.h>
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
}

static void agent_propose_tool(fc_agent_session *s, int idx) {
    /* caller (agent_feed_sse_locked) already holds the lock */
    fc_agent_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = FC_AGENT_EV_TOOL;
    snprintf(ev.tool, sizeof ev.tool, "%s", s->tool_acc_name[idx]);
    snprintf(ev.args, sizeof ev.args, "%s", s->tool_acc_args[idx]);
    agent_push_locked(s, &ev);
    snprintf(s->tool_id, sizeof s->tool_id, "%s", s->tool_acc_id[idx]);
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
        if (!strcmp(rest, "[DONE]")) { s->stream_done = true; s->sse_len = 0; continue; }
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
                        const cJSON *id = cJSON_GetObjectItem(tc, "id");
                        const cJSON *fn = cJSON_GetObjectItem(tc, "function");
                        if (!fn) continue;
                        const cJSON *name = cJSON_GetObjectItem(fn, "name");
                        const cJSON *args = cJSON_GetObjectItem(fn, "arguments");
                        const char *id_s = (id && cJSON_IsString(id)) ? id->valuestring : "";
                        int idx = -1;
                        for (int k = 0; k < s->tool_acc_count; k++)
                            if (!strcmp(s->tool_acc_id[k], id_s)) { idx = k; break; }
                        if (idx < 0 && s->tool_acc_count < FC_AGENT_TOOL_MAX) {
                            idx = s->tool_acc_count++;
                            snprintf(s->tool_acc_name[idx], sizeof s->tool_acc_name[idx],
                                     "%s", (name && cJSON_IsString(name)) ? name->valuestring : "");
                            s->tool_acc_args[idx][0] = 0;
                            snprintf(s->tool_acc_id[idx], sizeof s->tool_acc_id[idx], "%s", id_s);
                        }
                        if (idx >= 0 && args && cJSON_IsString(args))
                            snprintf(s->tool_acc_args[idx] + strlen(s->tool_acc_args[idx]),
                                 sizeof s->tool_acc_args[idx] - strlen(s->tool_acc_args[idx]),
                                 "%s", args->valuestring);
                    }
                }
            }
            const cJSON *finish = cJSON_GetObjectItem(choice, "finish_reason");
            if (finish && cJSON_IsString(finish) && !strcmp(finish->valuestring, "tool_calls") &&
                s->tool_acc_count > 0) {
                int first = 0;
                for (int k = 1; k < s->tool_acc_count; k++)
                    if (strlen(s->tool_acc_args[k]) > strlen(s->tool_acc_args[first])) first = k;
                agent_propose_tool(s, first);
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

/* ---------- request building ---------- */

static const char *const agent_tool_defs[] = {
    /* name, description, parameters JSON (shared shape) */
    "ide_read_file", "Read a file from the current workspace", "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"}},\"required\":[\"path\"]}",
    "ide_build_run", "Build and run the current project or single file", "{\"type\":\"object\",\"properties\":{},\"required\":[]}",
    "ide_apply_patch", "Propose edits to a file as a patch", "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"},\"old\":{\"type\":\"string\"},\"new\":{\"type\":\"string\"}},\"required\":[\"path\",\"old\",\"new\"]}"
};
#define FC_AGENT_DEF_COUNT 3

static char *agent_build_body(fc_agent_session *s) {
    bool anthropic = !strcmp(s->provider, "anthropic");
    cJSON *root = cJSON_CreateObject();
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

static void agent_append_user(fc_agent_session *s, const char *text) {
    cJSON *msg = cJSON_CreateObject();
    if (!strcmp(s->provider, "anthropic")) {
        cJSON *content = cJSON_CreateArray();
        cJSON *block = cJSON_CreateObject();
        cJSON_AddStringToObject(block, "type", "text");
        cJSON_AddStringToObject(block, "text", text);
        cJSON_AddItemToArray(content, block);
        cJSON_AddStringToObject(msg, "role", "user");
        cJSON_AddItemToObject(msg, "content", content);
    } else {
        cJSON_AddStringToObject(msg, "role", "user");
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

#ifdef _WIN32
/* Blocking WinHTTP stream: feeds SSE chunks into the normalizer. */
static bool agent_http_stream(fc_agent_session *s, const char *body) {
    bool ok = false;
    /* parse base_url (http(s)://host[:port]/path) */
    char scheme[16], host8[256], path8[512] = "";
    int port = 443;
    if (sscanf(s->base_url, "%15[a-z]://%255[^:/]%511[^\n]", scheme, host8, path8) < 2 ||
        !host8[0]) return false;
    if (!strcmp(scheme, "http")) port = 80;
    if (!path8[0]) snprintf(path8, sizeof path8, "/");
    wchar_t host[256], path[512];
    int n = MultiByteToWideChar(CP_UTF8, 0, host8, -1, host, 256);
    int m = MultiByteToWideChar(CP_UTF8, 0, path8, -1, path, 512);
    if (!n || !m) return false;
    HINTERNET ses = WinHttpOpen(L"FangcunAgent/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, host, (INTERNET_PORT)port, 0);
    if (!con) goto done;
    HINTERNET req = WinHttpOpenRequest(con, L"POST", path, NULL, WINHTTP_NO_REFERER,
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
                            (DWORD)strlen(body), 0))
        goto done;
    if (!WinHttpReceiveResponse(req, NULL)) goto done;
    DWORD status = 0;
    DWORD len = sizeof status;
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        NULL, &status, &len, NULL);
    if (status != 200) {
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
@end
@implementation FCAgentDelegate
- (void)URLSession:(NSURLSession *)session
        dataTask:(NSURLSessionDataTask *)task
didReceiveResponse:(NSURLResponse *)response
 completionHandler:(void (^)(NSURLSessionResponseDisposition))handler {
    handler(NSURLSessionResponseAllow);
}
- (void)URLSession:(NSURLSession *)session
        dataTask:(NSURLSessionDataTask *)task
    didReceiveData:(NSData *)data {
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
    }
    pthread_mutex_lock(self.done_lock);
    s->request_done = true;
    pthread_cond_signal(self.done_cond);
    pthread_mutex_unlock(self.done_lock);
}
@end

static bool agent_http_stream(fc_agent_session *s, const char *body) {
    bool ok = false;
    NSString *url = [NSString stringWithUTF8String:s->base_url];
    NSURL *nsurl = [NSURL URLWithString:url];
    if (!nsurl) return false;
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:nsurl];
    [request setHTTPMethod:@"POST"];
    [request setValue:[NSString stringWithUTF8String:s->api_key]
      forHTTPHeaderField:!strcmp(s->provider, "anthropic") ? @"x-api-key" : @"Authorization"];
    if (!strcmp(s->provider, "anthropic"))
        [request setValue:@"2023-06-01" forHTTPHeaderField:@"anthropic-version"];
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
    ok = !stopped;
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
        snprintf(user, sizeof user, "%s", s->pending_user);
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
        agent_append_user(s, user);

        bool turn_over = false;
        while (!turn_over && !s->stop) {
            s->tool_acc_count = 0;
            s->sse_len = 0;
            s->stream_done = false;
            char *body = agent_build_body(s);
            bool http_ok = agent_http_stream(s, body);
            free(body);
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
                                 const char *system_prompt) {
    fc_agent_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->input_cond, NULL);
    pthread_cond_init(&s->tool_cond, NULL);
    pthread_cond_init(&s->done_cond, NULL);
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

void fc_agent_send(fc_agent_session *s, const char *user_text) {
    if (!s || !user_text || !user_text[0]) return;
    pthread_mutex_lock(&s->lock);
    snprintf(s->pending_user, sizeof s->pending_user, "%s", user_text);
    s->has_user = true;
    pthread_cond_signal(&s->input_cond);
    pthread_mutex_unlock(&s->lock);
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
