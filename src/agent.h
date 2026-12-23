#ifndef FANGCUN_AGENT_H
#define FANGCUN_AGENT_H

#include "single_file.h"
#include <stdbool.h>

/* BYOK Agent session. The UI thread never touches the network: a worker
   thread runs the request loop, events go through a mutex queue, and tool
   proposals wait for the user's approve/reject decision. */

typedef enum {
    FC_AGENT_EV_TEXT,   /* streaming reply fragment: event->text */
    FC_AGENT_EV_TOOL,   /* tool proposal: event->tool (name), event->args (JSON) */
    FC_AGENT_EV_DONE,   /* the turn finished normally */
    FC_AGENT_EV_ERROR,  /* network or protocol failure: event->text */
    FC_AGENT_EV_NOTE    /* informational: event->text "trim:<n>" */
} fc_agent_event_type;

#define FC_AGENT_TOOL_MAX 8
#define FC_AGENT_TEXT_MAX 512
#define FC_AGENT_ARGS_MAX 2048
#define FC_AGENT_CTX_DEFAULT 200000
#define FC_AGENT_ATTACH_MAX 3
#define FC_AGENT_IMG_MAX_BYTES (4 * 1024 * 1024)

typedef struct {
    fc_agent_event_type type;
    char text[FC_AGENT_TEXT_MAX];   /* TEXT fragment or ERROR message */
    char tool[64];                  /* TOOL: tool name */
    char args[FC_AGENT_ARGS_MAX];   /* TOOL: JSON arguments */
} fc_agent_event;

typedef struct fc_agent_session fc_agent_session;

/* provider: "anthropic" or "openai" (covers OpenAI-compatible endpoints).
   api_key may be empty; the session then emits FC_AGENT_EV_ERROR on send.
   context_window is the token budget for the sent history; <=0 uses
   FC_AGENT_CTX_DEFAULT. */
fc_agent_session *fc_agent_start(const char *provider, const char *base_url,
                                 const char *api_key, const char *model,
                                 const char *system_prompt, int context_window);
/* UI thread: drain queued events, at most max. Returns the count. */
int fc_agent_pump(fc_agent_session *s, fc_agent_event *out, int max);
/* UI thread: start a turn with the user's message. Safe to call once per turn. */
void fc_agent_send(fc_agent_session *s, const char *user_text);
/* As fc_agent_send, with up to FC_AGENT_ATTACH_MAX image file paths sent as
   multimodal content (png/jpeg/gif/webp, each ≤FC_AGENT_IMG_MAX_BYTES).
   Paths are read and base64-encoded on the worker; unreadable images are
   skipped and reported as an FC_AGENT_EV_NOTE "imgskip:<n>" event. Empty text
   with at least one image is allowed. The images stay in the conversation
   history, so later requests re-attach them until trimmed away. */
void fc_agent_send_attach(fc_agent_session *s, const char *user_text,
                          const char *const *images, int image_count);
/* UI thread: answer a TOOL proposal (approved with the tool's result text,
   rejected with an empty result). Unblocks the worker's next request. */
void fc_agent_submit_tool_result(fc_agent_session *s, bool approved,
                                 const char *result);
/* UI thread: switch between tool-enabled (1, Agent mode) and plain chat
   (0, Chat mode). Applies to the next request; the conversation is kept.
   In Chat mode the request carries no tools and a tool call in the reply
   is dropped instead of proposed. */
void fc_agent_set_mode(fc_agent_session *s, int tools_enabled);
/* UI thread: abort the current turn; the worker unwinds after the in-flight
   request. */
void fc_agent_stop(fc_agent_session *s);
void fc_agent_destroy(fc_agent_session *s);

/* Test hook: split raw SSE bytes into events without any network. */
int fc_agent_feed_sse(fc_agent_session *s, const char *data, size_t length);

/* Test hook: read one image file, base64-encode it and return the
   provider-shaped content block as printed JSON in out. 1 on success;
   0 when the file is missing, too large, or not a png/jpeg/gif/webp. */
int fc_agent_image_block_test(const char *provider, const char *path,
                              char *out, size_t cap);

/* Test hooks: inspect the conversation history (roles are "system", "user",
   "assistant", "tool"). */
int fc_agent_history_count(fc_agent_session *s);
const char *fc_agent_history_role(fc_agent_session *s, int index);

/* ---------- 会话持久化（决策 0002 一期；仅 Adam 后端实现，自研后端为 stub） ----------
   存储位置：<安装目录>/config/agent/sessions.db（Adam 记忆库，含会话表）
   ＋同目录 index.json（方寸自维护的 id→标题/模型 索引，Adam 表结构没有标题列）。 */
typedef struct fc_agent_store fc_agent_store;

fc_agent_store *fc_agent_store_open(void);   /* 失败返回 NULL */
void fc_agent_store_close(fc_agent_store *st);

/* 把会话当前历史存到 id 之下；id 为空串时生成新 id 并写回（容量 ≥40）。
   title 可为 NULL（索引用首条用户消息截取）。返回 1 成功。 */
int fc_agent_store_save(fc_agent_store *st, fc_agent_session *s,
                        char *id, size_t id_cap, const char *title);
/* 载入会话历史替换 s 的当前历史（不含图片附件：Adam 会话表不存 attachments）。
   返回 1 成功；会话里的 system 轮由 s 自身设置恢复，不重复堆积。 */
int fc_agent_store_load(fc_agent_store *st, fc_agent_session *s, const char *id);
int fc_agent_store_remove(fc_agent_store *st, const char *id);
/* 列表按最近更新倒序。ids/titles 为 malloc 数组（titles 缺省空串），用
   fc_agent_store_list_free 释放。返回条数，0 无会话，-1 失败。 */
int fc_agent_store_list(fc_agent_store *st, char ***ids, char ***titles);
void fc_agent_store_list_free(char **ids, char **titles, int count);
/* 会话历史的 JSON 快照：malloc 出 [{"role":"user","text":"..."},
   {"role":"assistant","text":"...","tool":"名","args":"JSON"},...]（tool 轮与
   system 省略，assistant 仅有 tool_calls 时 text 为空串）。失败或自研后端返回
   NULL，调用方 free。恢复会话后 UI 用它重建消息块。 */
char *fc_agent_history_json(fc_agent_session *s);

/* Map a configured base URL to the chat endpoint for the provider
   ("anthropic" or anything else = OpenAI-compatible). Returns 0 on overflow. */
int fc_agent_endpoint(const char *base_url, const char *provider, char *out, size_t cap);

/* Blocking availability check before a model is saved: one non-streaming
   chat request with max_tokens=1. Returns 1 when the endpoint answers
   HTTP 200; otherwise writes a short human-readable reason into err.
   Call off the render hot path or accept a brief UI stall. */
int fc_agent_validate(const char *provider, const char *base_url,
                      const char *api_key, const char *model,
                      char *err, size_t cap);

/* Non-blocking wrapper around fc_agent_validate for UI use: the check runs on
   a detached thread. fc_agent_check_start returns NULL on allocation or
   thread-spawn failure. fc_agent_check_poll returns 0 while running, 1 when
   the model is usable, 2 when it failed (reason copied into err).
   fc_agent_check_free is safe to call at any time; if the thread is still
   running the job frees itself on completion. */
typedef struct fc_agent_check fc_agent_check;
fc_agent_check *fc_agent_check_start(const char *provider, const char *base_url,
                                     const char *api_key, const char *model);
int fc_agent_check_poll(fc_agent_check *c, char *err, size_t cap);
void fc_agent_check_free(fc_agent_check *c);

/* Drop the oldest non-system messages until the estimated size fits
   budget_tokens (text at 4 bytes per token; each image block counts as a flat
   1600 tokens, its base64 payload excluded); orphaned tool results at the head
   are dropped with them. Keeps at least the newest message. Returns the
   dropped count. */
struct cJSON;
int fc_agent_trim_json(struct cJSON *messages, int budget_tokens);

#endif
