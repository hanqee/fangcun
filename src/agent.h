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
    FC_AGENT_EV_ERROR   /* network or protocol failure: event->text */
} fc_agent_event_type;

#define FC_AGENT_TOOL_MAX 8
#define FC_AGENT_TEXT_MAX 512
#define FC_AGENT_ARGS_MAX 2048

typedef struct {
    fc_agent_event_type type;
    char text[FC_AGENT_TEXT_MAX];   /* TEXT fragment or ERROR message */
    char tool[64];                  /* TOOL: tool name */
    char args[FC_AGENT_ARGS_MAX];   /* TOOL: JSON arguments */
} fc_agent_event;

typedef struct fc_agent_session fc_agent_session;

/* provider: "anthropic" or "openai" (covers OpenAI-compatible endpoints).
   api_key may be empty; the session then emits FC_AGENT_EV_ERROR on send. */
fc_agent_session *fc_agent_start(const char *provider, const char *base_url,
                                 const char *api_key, const char *model,
                                 const char *system_prompt);
/* UI thread: drain queued events, at most max. Returns the count. */
int fc_agent_pump(fc_agent_session *s, fc_agent_event *out, int max);
/* UI thread: start a turn with the user's message. Safe to call once per turn. */
void fc_agent_send(fc_agent_session *s, const char *user_text);
/* UI thread: answer a TOOL proposal (approved with the tool's result text,
   rejected with an empty result). Unblocks the worker's next request. */
void fc_agent_submit_tool_result(fc_agent_session *s, bool approved,
                                 const char *result);
/* UI thread: abort the current turn; the worker unwinds after the in-flight
   request. */
void fc_agent_stop(fc_agent_session *s);
void fc_agent_destroy(fc_agent_session *s);

/* Test hook: split raw SSE bytes into events without any network. */
int fc_agent_feed_sse(fc_agent_session *s, const char *data, size_t length);

#endif
