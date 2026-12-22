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
                                         "sk-test", "test-model", "sys");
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
        fc_agent_session *s = fc_agent_start("openai", "", "", "m", "");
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
    puts("PASS: OpenAI text split across feeds, tool_calls merge, Anthropic text, "
         "Anthropic tool_use, malformed lines ignored, missing key error");
    return 0;
}
