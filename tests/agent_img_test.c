#include "../src/agent.h"
#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Task 0051: image attachments (base64, sniffing, provider block shapes,
   image-aware trim estimate, offline send path). */

static char tmpdir[] = "/tmp/agent_img_XXXXXX";

static void write_file(const char *name, const unsigned char *data, size_t n) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s", tmpdir, name);
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fwrite(data, 1, n, f) == n);
    fclose(f);
}

static void path_of(const char *name, char *out, size_t cap) {
    snprintf(out, cap, "%s/%s", tmpdir, name);
}

/* Drain the event queue until DONE or the window closes; pumping discards
   what it pops, so collect everything first and assert afterwards. */
static int collect_events(fc_agent_session *s, fc_agent_event *buf, int cap, int ms) {
    int total = 0, saw_done = 0;
    for (int waited = 0; waited < ms && !saw_done; waited += 20) {
        fc_agent_event evs[8];
        int n = fc_agent_pump(s, evs, 8);
        for (int i = 0; i < n; i++) {
            if (total < cap) buf[total++] = evs[i];
            if (evs[i].type == FC_AGENT_EV_DONE) saw_done = 1;
        }
        if (!saw_done) usleep(20000);
    }
    return total;
}

static int has_event(const fc_agent_event *buf, int total, fc_agent_event_type type,
                     const char *substr) {
    for (int i = 0; i < total; i++)
        if (buf[i].type == type && (!substr || strstr(buf[i].text, substr))) return 1;
    return 0;
}

int main(void) {
    assert(mkdtemp(tmpdir));
    char out[32768];
    char p[512];

    /* ---- block shapes and base64 correctness ---- */
    const unsigned char png[] = "\x89PNG\r\n\x1a\nFangcun!!";
    write_file("a.png", png, sizeof png - 1);
    path_of("a.png", p, sizeof p);
    assert(fc_agent_image_block_test("anthropic", p, out, sizeof out));
    assert(strstr(out, "\"type\":\"image\""));
    assert(strstr(out, "\"source\":{\"type\":\"base64\",\"media_type\":\"image/png\""));
    assert(strstr(out, "\"data\":\"iVBORw0KGgpGYW5nY3VuISE=\""));
    assert(fc_agent_image_block_test("openai", p, out, sizeof out));
    assert(strstr(out, "\"type\":\"image_url\""));
    assert(strstr(out, "\"url\":\"data:image/png;base64,iVBORw0KGgpGYW5nY3VuISE=\""));

    const unsigned char gif[] = "GIF89a0123456789";
    write_file("b.gif", gif, sizeof gif - 1);
    path_of("b.gif", p, sizeof p);
    assert(fc_agent_image_block_test("anthropic", p, out, sizeof out));
    assert(strstr(out, "\"media_type\":\"image/gif\""));

    const unsigned char webp[] = "RIFF\x1c\x00\x00\x00WEBPVP8 01234567";
    write_file("c.webp", webp, sizeof webp - 1);
    path_of("c.webp", p, sizeof p);
    assert(fc_agent_image_block_test("anthropic", p, out, sizeof out));
    assert(strstr(out, "\"media_type\":\"image/webp\""));

    const unsigned char jpg[] = { 0xFF, 0xD8, 0xFF, 'E', '1', '2', '3', '4',
                                  '5', '6', '7', '8', '9', '0', 'A', 'B', 'C' };
    write_file("d.jpg", jpg, sizeof jpg);
    path_of("d.jpg", p, sizeof p);
    assert(fc_agent_image_block_test("openai", p, out, sizeof out));
    assert(strstr(out, "data:image/jpeg;base64,/9j/RTEyMzQ1Njc4OTBBQkM="));

    /* ---- rejections ---- */
    path_of("missing.png", p, sizeof p);
    assert(!fc_agent_image_block_test("openai", p, out, sizeof out));
    const unsigned char text[] = "this is definitely not an image file";
    write_file("fake.png", text, sizeof text - 1);
    path_of("fake.png", p, sizeof p);
    assert(!fc_agent_image_block_test("openai", p, out, sizeof out));
    const unsigned char shortpng[] = "\x89PNG\r\n\x1a\n";
    write_file("tiny.png", shortpng, sizeof shortpng - 1);
    path_of("tiny.png", p, sizeof p);
    assert(!fc_agent_image_block_test("openai", p, out, sizeof out));

    /* ---- image-aware trim estimate ----
       m1: 8000 chars of text  -> about 2000 tokens on any estimate.
       m2: short text + an image block whose base64 payload is 8000 chars.
           Old byte/4 estimate: about 2045 tokens; new estimate: about
           45 + 1600 = 1645. Budget 2100: only the new estimate keeps m2,
           so exactly one message (m1) is dropped. */
    {
        char huge[8001];
        memset(huge, 'a', 8000);
        huge[8000] = 0;
        cJSON *messages = cJSON_CreateArray();
        cJSON *m1 = cJSON_CreateObject();
        cJSON_AddStringToObject(m1, "role", "user");
        cJSON_AddStringToObject(m1, "content", huge);
        cJSON_AddItemToArray(messages, m1);
        cJSON *m2 = cJSON_CreateObject();
        cJSON_AddStringToObject(m2, "role", "user");
        cJSON *content = cJSON_CreateArray();
        cJSON *tb = cJSON_CreateObject();
        cJSON_AddStringToObject(tb, "type", "text");
        cJSON_AddStringToObject(tb, "text", "look");
        cJSON_AddItemToArray(content, tb);
        path_of("a.png", p, sizeof p);
        assert(fc_agent_image_block_test("anthropic", p, out, sizeof out));
        cJSON *blk = cJSON_Parse(out);
        assert(blk);
        cJSON *src = cJSON_GetObjectItem(blk, "source");
        cJSON *data = src ? cJSON_GetObjectItem(src, "data") : NULL;
        assert(data && cJSON_IsString(data));
        char *expanded = malloc(8001);
        assert(expanded);
        memcpy(expanded, huge, 8001);
        free(data->valuestring);
        data->valuestring = expanded;
        cJSON_AddItemToArray(content, blk);
        cJSON_AddItemToObject(m2, "content", content);
        cJSON_AddItemToArray(messages, m2);
        cJSON *m3 = cJSON_CreateObject();
        cJSON_AddStringToObject(m3, "role", "user");
        cJSON_AddStringToObject(m3, "content", "cccccccccc");
        cJSON_AddItemToArray(messages, m3);
        int dropped = fc_agent_trim_json(messages, 2100);
        assert(dropped == 1);
        assert(cJSON_GetArraySize(messages) == 2);
        cJSON_Delete(messages);
    }

    /* ---- offline send paths ---- */
    {
        fc_agent_event evs[32];
        /* No API key: error before the history is touched. */
        fc_agent_session *s = fc_agent_start("openai", "http://127.0.0.1:1",
                                             "", "m", "", 0);
        assert(s);
        path_of("a.png", p, sizeof p);
        const char *paths[] = { p };
        fc_agent_send_attach(s, "", paths, 1);
        usleep(50000);
        int n = collect_events(s, evs, 32, 2000);
        assert(has_event(evs, n, FC_AGENT_EV_ERROR, "no API key"));
        assert(fc_agent_history_count(s) == 0);
        fc_agent_destroy(s);
    }
    {
        /* Key present, endpoint unreachable: the image turn still reaches the
           history (user message appended), a bad path is skipped with a note,
           and the turn closes with ERROR + DONE. */
        fc_agent_event evs[32];
        fc_agent_session *s = fc_agent_start("openai", "http://127.0.0.1:1",
                                             "testkey", "m", "", 0);
        assert(s);
        char bad[512];
        path_of("nope.png", bad, sizeof bad);
        path_of("a.png", p, sizeof p);
        const char *paths[] = { p, bad };
        fc_agent_send_attach(s, "", paths, 2);
        int n = collect_events(s, evs, 32, 5000);
        assert(has_event(evs, n, FC_AGENT_EV_NOTE, "imgskip:1"));
        assert(has_event(evs, n, FC_AGENT_EV_DONE, NULL));
        assert(fc_agent_history_count(s) == 1);
        assert(!strcmp(fc_agent_history_role(s, 0), "user"));
        fc_agent_destroy(s);
    }

    printf("agent_img_test: all assertions passed\n");
    return 0;
}
