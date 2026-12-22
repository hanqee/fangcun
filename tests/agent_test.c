#include "../src/agent.h"
#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Build SSE data lines with cJSON so the payloads are always valid JSON. */
static char *sse_line(const char *json) {
    size_t n = strlen(json) + 16;
    char *out = malloc(n);
    assert(out);
    snprintf(out, n, "data: %s\n\n", json);
    return out;
}

static char *tool_call_fragment(const char *id, const char *name,
                                const char *args_fragment) {
    cJSON *root = cJSON_CreateObject();
    cJSON *choices = cJSON_CreateArray();
    cJSON *choice = cJSON_CreateObject();
    cJSON *delta = cJSON_CreateObject();
    cJSON *tcs = cJSON_CreateArray();
    cJSON *tc = cJSON_CreateObject();
    cJSON *fn = cJSON_CreateObject();
    cJSON_AddItemToObject(delta, "tool_calls", tcs);
    if (name) cJSON_AddStringToObject(fn, "name", name);
    if (args_fragment) cJSON_AddStringToObject(fn, "arguments", args_fragment);
    cJSON_AddItemToObject(tc, "id", cJSON_CreateString(id));
    cJSON_AddItemToObject(tc, "function", fn);
    cJSON_AddItemToArray(tcs, tc);
    cJSON_AddItemToObject(choice, "delta", delta);
    cJSON_AddItemToArray(choices, choice);
    cJSON_AddItemToObject(root, "choices", choices);
    char *printed = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return sse_line(printed);
}

static char *finish_line(const char *reason) {
    cJSON *root = cJSON_CreateObject();
    cJSON *choices = cJSON_CreateArray();
    cJSON *choice = cJSON_CreateObject();
    cJSON *delta = cJSON_CreateObject();
    cJSON_AddItemToObject(choice, "delta", delta);
    if (reason) cJSON_AddStringToObject(choice, "finish_reason", reason);
    cJSON_AddItemToArray(choices, choice);
    cJSON_AddItemToObject(root, "choices", choices);
    char *printed = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return sse_line(printed);
}

static fc_agent_session *start(const char *provider) {
    fc_agent_session *s = fc_agent_start(provider, "https://example.invalid/v1",
                                         "sk-test", "test-model", "sys", 0);
    assert(s);
    return s;
}

static int count_type(fc_agent_session *s, fc_agent_event_type t) {
    fc_agent_event evs[64];
    int n = fc_agent_pump(s, evs, 64);
    int c = 0;
    for (int i = 0; i < n; i++) if (evs[i].type == t) c++;
    return c;
}

int main(void) {
    /* OpenAI text stream, split mid-line across feeds. */
    {
        fc_agent_session *s = start("openai");
        const char *part1 = "data: {\"choices\":[{\"delta\":{\"content\":\"Hel\"}}"
                            "]}\n\n";
        const char *part2 = "data: {\"choices\":[{\"delta\":{\"content\":\"lo\"}"
                            ", \"finish_reason\":null}]}\ndata: [DONE]\n\n";
        assert(fc_agent_feed_sse(s, part1, strlen(part1)) == 0);
        assert(fc_agent_feed_sse(s, part2, strlen(part2)) == 1);
        char text[FC_AGENT_TEXT_MAX];
        fc_agent_event evs[64];
        int n = fc_agent_pump(s, evs, 64);
        assert(n == 2 && evs[0].type == FC_AGENT_EV_TEXT && evs[1].type == FC_AGENT_EV_TEXT);
        snprintf(text, sizeof text, "%s%s", evs[0].text, evs[1].text);
        assert(!strcmp(text, "Hello"));
        assert(count_type(s, FC_AGENT_EV_DONE) == 0); /* feed_sse only, no worker */
        fc_agent_destroy(s);
    }
    /* OpenAI tool_calls fragments merge by id; finish_reason proposes the tool. */
    {
        fc_agent_session *s = start("openai");
        char *f1 = tool_call_fragment("c1", "ide_read_file", "{\"path\":");
        char *f2 = tool_call_fragment("c1", NULL, "\"main.c\"}");
        char *fin = finish_line("tool_calls");
        char *done = sse_line("[DONE]");
        assert(fc_agent_feed_sse(s, f1, strlen(f1)) == 0);
        assert(fc_agent_feed_sse(s, f2, strlen(f2)) == 0);
        assert(fc_agent_feed_sse(s, fin, strlen(fin)) == 0);
        assert(fc_agent_feed_sse(s, done, strlen(done)) == 1);
        fc_agent_event evs[64];
        int n = fc_agent_pump(s, evs, 64);
        assert(n == 1 && evs[0].type == FC_AGENT_EV_TOOL);
        assert(!strcmp(evs[0].tool, "ide_read_file"));
        assert(!strcmp(evs[0].args, "{\"path\":\"main.c\"}"));
        free(f1); free(f2); free(fin); free(done);
        fc_agent_destroy(s);
    }
    /* Anthropic text deltas and message_stop. */
    {
        fc_agent_session *s = start("anthropic");
        const char *chunks[] = {
            "event: content_block_delta\ndata: {\"type\":\"content_block_delta\","
            "\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"Anthrop\"}}\n\n",
            "event: content_block_delta\ndata: {\"type\":\"content_block_delta\","
            "\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"ic\"}}\n\n",
            "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n"
        };
        for (size_t i = 0; i < sizeof chunks / sizeof chunks[0]; i++)
            assert(fc_agent_feed_sse(s, chunks[i], strlen(chunks[i])) == (i == 2));
        char text[FC_AGENT_TEXT_MAX];
        fc_agent_event evs[64];
        int n = fc_agent_pump(s, evs, 64);
        assert(n == 2 && evs[0].type == FC_AGENT_EV_TEXT && evs[1].type == FC_AGENT_EV_TEXT);
        snprintf(text, sizeof text, "%s%s", evs[0].text, evs[1].text);
        assert(!strcmp(text, "Anthropic"));
        assert(count_type(s, FC_AGENT_EV_TEXT) == 0);
        fc_agent_destroy(s);
    }
    /* Anthropic tool_use: block start arms the accumulator, deltas fill args. */
    {
        fc_agent_session *s = start("anthropic");
        const char *chunks[] = {
            "event: content_block_start\ndata: {\"type\":\"content_block_start\","
            "\"index\":0,\"content_block\":{\"type\":\"tool_use\",\"id\":\"t1\","
            "\"name\":\"ide_build_run\",\"input\":{}}}\n\n",
            "event: content_block_delta\ndata: {\"type\":\"content_block_delta\","
            "\"index\":0,\"delta\":{\"type\":\"input_json_delta\","
            "\"partial_json\":\"{\\\"target\\\":\"}}\n\n",
            "event: content_block_delta\ndata: {\"type\":\"content_block_delta\","
            "\"index\":0,\"delta\":{\"type\":\"input_json_delta\","
            "\"partial_json\":\"\\\"app\\\"}\"}}\n\n",
            "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n"
        };
        for (size_t i = 0; i < sizeof chunks / sizeof chunks[0]; i++)
            assert(fc_agent_feed_sse(s, chunks[i], strlen(chunks[i])) == (i == 3));
        fc_agent_event evs[64];
        int n = fc_agent_pump(s, evs, 64);
        assert(n == 1 && evs[0].type == FC_AGENT_EV_TOOL);
        assert(!strcmp(evs[0].tool, "ide_build_run"));
        assert(!strcmp(evs[0].args, "{\"target\":\"app\"}"));
        fc_agent_destroy(s);
    }
    /* Malformed and unrelated SSE lines are ignored without side effects. */
    {
        fc_agent_session *s = start("openai");
        assert(fc_agent_feed_sse(s, ": keep-alive\n\nthis is not sse\n", 26) == 0);
        assert(fc_agent_feed_sse(s, "data: not json\n\ndata: {\"choices\":[]}\n\n", 34) == 0);
        assert(count_type(s, FC_AGENT_EV_TEXT) == 0);
        assert(count_type(s, FC_AGENT_EV_ERROR) == 0);
        assert(count_type(s, FC_AGENT_EV_TOOL) == 0);
        fc_agent_destroy(s);
    }
    /* A session without an API key fails the turn with an ERROR event. */
    {
        fc_agent_session *s = fc_agent_start("openai", "", "", "m", "", 0);
        assert(s);
        fc_agent_send(s, "hi");
        fc_agent_event evs[8];
        int n = 0;
        for (int spin = 0; spin < 1000 && n == 0; spin++) {
            n = fc_agent_pump(s, evs, 8);
            if (n == 0) { struct timespec ts = {0, 1000000}; nanosleep(&ts, NULL); }
        }
        assert(n == 1 && evs[0].type == FC_AGENT_EV_ERROR);
        assert(!strcmp(evs[0].text, "no API key configured"));
        fc_agent_destroy(s);
    }
    /* fc_agent_trim_json: keeps the system prompt and the newest turn, drops
       the oldest turns, and never leaves an orphaned tool result at the head. */
    {
        cJSON *msgs = cJSON_CreateArray();
        cJSON *sys = cJSON_CreateObject();
        cJSON_AddStringToObject(sys, "role", "system");
        cJSON_AddStringToObject(sys, "content", "stay put");
        cJSON_AddItemToArray(msgs, sys);
        for (int i = 0; i < 3; i++) {
            char big[400];
            memset(big, 'x', sizeof big - 1);
            big[sizeof big - 1] = 0;
            cJSON *u = cJSON_CreateObject();
            cJSON_AddStringToObject(u, "role", "user");
            cJSON_AddStringToObject(u, "content", big);
            cJSON_AddItemToArray(msgs, u);
            cJSON *a = cJSON_CreateObject();
            cJSON_AddStringToObject(a, "role", "assistant");
            cJSON_AddStringToObject(a, "content", big);
            cJSON_AddItemToArray(msgs, a);
            cJSON *t = cJSON_CreateObject();
            cJSON_AddStringToObject(t, "role", "tool");
            cJSON_AddStringToObject(t, "tool_call_id", "c1");
            cJSON_AddStringToObject(t, "content", big);
            cJSON_AddItemToArray(msgs, t);
        }
        cJSON *last = cJSON_CreateObject();
        cJSON_AddStringToObject(last, "role", "user");
        cJSON_AddStringToObject(last, "content", "final question");
        cJSON_AddItemToArray(msgs, last);
        /* Roomy budget: nothing is dropped. */
        assert(fc_agent_trim_json(msgs, 1000000) == 0);
        assert(cJSON_GetArraySize(msgs) == 11);
        /* Tight budget: oldest turns go, head stays a plain user message. */
        int dropped = fc_agent_trim_json(msgs, 400);
        assert(dropped > 0);
        cJSON *head = cJSON_GetArrayItem(msgs, 0);
        assert(!strcmp(cJSON_GetObjectItemCaseSensitive(head, "role")->valuestring, "system"));
        cJSON *next = cJSON_GetArrayItem(msgs, 1);
        assert(!strcmp(cJSON_GetObjectItemCaseSensitive(next, "role")->valuestring, "user"));
        cJSON *tail = cJSON_GetArrayItem(msgs, cJSON_GetArraySize(msgs) - 1);
        assert(!strcmp(cJSON_GetObjectItemCaseSensitive(tail, "content")->valuestring,
                       "final question"));
        cJSON_Delete(msgs);
        /* Zero or negative budget is a no-op guard. */
        cJSON *one = cJSON_CreateArray();
        cJSON *m0 = cJSON_CreateObject();
        cJSON_AddStringToObject(m0, "role", "user");
        cJSON_AddStringToObject(m0, "content", "hi");
        cJSON_AddItemToArray(one, m0);
        assert(fc_agent_trim_json(one, 0) == 0);
        assert(cJSON_GetArraySize(one) == 1);
        cJSON_Delete(one);
    }
    /* Fragments keyed only by "index" (id and name appear once, at the head:
       the OpenAI/SiliconFlow streaming convention) must merge into one call. */
    {
        fc_agent_session *s = start("openai");
        const char *f1 = "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,"
                         "\"id\":\"c9\",\"function\":{\"name\":\"ide_read_file\","
                         "\"arguments\":\"\"}}]}}]}\n\n";
        const char *f2 = "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,"
                         "\"function\":{\"arguments\":\"{\\\"p\\\":1}\"}}]}}]}\n\n";
        char *fin = finish_line("tool_calls");
        char *done = sse_line("[DONE]");
        assert(fc_agent_feed_sse(s, f1, strlen(f1)) == 0);
        assert(fc_agent_feed_sse(s, f2, strlen(f2)) == 0);
        assert(fc_agent_feed_sse(s, fin, strlen(fin)) == 0);
        assert(fc_agent_feed_sse(s, done, strlen(done)) == 1);
        fc_agent_event evs[64];
        int n = fc_agent_pump(s, evs, 64);
        assert(n == 1 && evs[0].type == FC_AGENT_EV_TOOL);
        assert(!strcmp(evs[0].tool, "ide_read_file"));
        assert(!strcmp(evs[0].args, "{\"p\":1}"));
        /* the assistant tool_calls turn carries the id and the merged args */
        assert(fc_agent_history_count(s) == 2);
        free(fin); free(done);
        fc_agent_destroy(s);
    }
    /* Chat mode: a tool call in the reply is dropped, never proposed, and
       leaves no assistant tool_calls turn in the history. */
    {
        fc_agent_session *s = start("openai");
        fc_agent_set_mode(s, 0);
        char *f1 = tool_call_fragment("c1", "ide_read_file", "{}");
        char *fin = finish_line("tool_calls");
        char *done = sse_line("[DONE]");
        assert(fc_agent_feed_sse(s, f1, strlen(f1)) == 0);
        assert(fc_agent_feed_sse(s, fin, strlen(fin)) == 0);
        assert(fc_agent_feed_sse(s, done, strlen(done)) == 1);
        assert(count_type(s, FC_AGENT_EV_TOOL) == 0);
        assert(fc_agent_history_count(s) == 1); /* only the system message */
        free(f1); free(fin); free(done);
        fc_agent_destroy(s);
    }
    /* The finished stream flushes the assistant reply into the history so
       multi-turn context stays coherent, for both providers. */
    {
        fc_agent_session *s = start("openai");
        const char *t = "data: {\"choices\":[{\"delta\":{\"content\":\"Hi\"}}]}\n"
                        "data: [DONE]\n\n";
        assert(fc_agent_feed_sse(s, t, strlen(t)) == 1);
        assert(fc_agent_history_count(s) == 2);
        assert(!strcmp(fc_agent_history_role(s, 0), "system"));
        assert(!strcmp(fc_agent_history_role(s, 1), "assistant"));
        fc_agent_destroy(s);
        fc_agent_session *s2 = start("anthropic");
        const char *a1 = "event: content_block_delta\ndata: {\"type\":\"content_block_delta\","
                         "\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"Yo\"}}\n\n";
        const char *a2 = "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n";
        assert(fc_agent_feed_sse(s2, a1, strlen(a1)) == 0);
        assert(fc_agent_feed_sse(s2, a2, strlen(a2)) == 1);
        assert(fc_agent_history_count(s2) == 1); /* anthropic carries the system separately */
        assert(!strcmp(fc_agent_history_role(s2, 0), "assistant"));
        fc_agent_destroy(s2);
    }
    /* Agent mode: a proposal records the assistant tool_calls turn. */
    {
        fc_agent_session *s = start("openai");
        char *f1 = tool_call_fragment("c1", "ide_read_file", "{\"path\":\"a\"}");
        char *fin = finish_line("tool_calls");
        char *done = sse_line("[DONE]");
        assert(fc_agent_feed_sse(s, f1, strlen(f1)) == 0);
        assert(fc_agent_feed_sse(s, fin, strlen(fin)) == 0);
        assert(fc_agent_feed_sse(s, done, strlen(done)) == 1);
        assert(count_type(s, FC_AGENT_EV_TOOL) == 1);
        assert(fc_agent_history_count(s) == 2);
        assert(!strcmp(fc_agent_history_role(s, 1), "assistant"));
        free(f1); free(fin); free(done);
        fc_agent_destroy(s);
    }
    /* fc_agent_endpoint: base URL to chat endpoint mapping. */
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
    puts("PASS: OpenAI text split across feeds, tool_calls merge, Anthropic text, "
         "Anthropic tool_use, malformed lines ignored, missing key error, history trim, "
         "endpoint mapping, chat mode drops tools, assistant history flush, "
         "index-keyed tool fragments");
    return 0;
}
