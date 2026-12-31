/* 0118（批次 E）：apiKey 落盘安全回归（POSIX 分支部分）。
   断言：save 后文件 0600；key 明文往返等价（POSIX 无 DPAPI，明文是平台
   常态，靠文件权限而非加密）；旧式明文兼容读回；raw_key_seen 恒 0
   （字段不泄漏进 JSON）。Windows DPAPI 路径仅交叉编译级验证，实机留
   Win7 VM 批次。 */
#define _POSIX_C_SOURCE 200809L
#include "../src/ui_settings.h"
#include "../src/i18n.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char path[4096];

static char *slurp(void) {
    FILE *f = fopen(path, "rb");
    assert(f);
    static char buf[65536];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    assert(!ferror(f));
    fclose(f);
    buf[n] = 0;
    return buf;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(path, sizeof path, "%s/ui-settings.json", argv[1]);

    ui_settings s = ui_default_settings();
    assert(s.model_count == 0);
    s.model_count = 1;
    s.default_model = 0;
    fc_model *m = &s.models[0];
    strcpy(m->name, "lab");
    m->provider = FC_AGENT_CUSTOM;
    strcpy(m->base_url, "https://example.internal/v1");
    strcpy(m->api_key, "sk-fc-e2e-0123456789");
    strcpy(m->model, "gpt-test");
    assert(ui_validate_settings(&s));
    assert(ui_save_settings(path, s));

    /* 1. POSIX 平台策略：文件收紧 0600（密文加密是 Windows 分支的事） */
    struct stat st;
    assert(stat(path, &st) == 0);
    assert((st.st_mode & 0777) == 0600 && "settings file must be 0600");

    /* 2. key 明文往返：往返等价本身和"落盘字面仍是明文"一起断言。
       这是平台差异的显式声明，换平台（Windows）时改为 fcenc 密文断言。 */
    char *text = slurp();
    assert(strstr(text, "sk-fc-e2e-0123456789") && "POSIX stores the key verbatim");
    assert(strstr(text, "\"apiKey\""));
    assert(!strstr(text, "raw_key_seen") && "loader flag must never be serialized");

    /* 3. 读回等价：明文兼容读入（旧格式文件在 POSIX 下即本格式） */
    ui_settings r;
    assert(ui_load_settings(path, &r));
    assert(r.model_count == 1 && r.default_model == 0);
    assert(!strcmp(r.models[0].api_key, "sk-fc-e2e-0123456789"));
    assert(!strcmp(r.models[0].base_url, "https://example.internal/v1"));
    assert(!strcmp(r.models[0].model, "gpt-test"));
    assert(r.models[0].provider == FC_AGENT_CUSTOM);
    assert(r.models[0].context_window == s.models[0].context_window);

    /* 4. raw_key_seen 在 POSIX 恒 0：兼容读入不得置迁移标志（无迁移语义） */
    assert(r.raw_key_seen == 0);
    assert(ui_validate_settings(&r));

    /* 5. 再存一轮幂等：权限保持 0600，key 不被往复破坏 */
    r.raw_key_seen = 0;
    assert(ui_save_settings(path, r));
    assert(stat(path, &st) == 0 && (st.st_mode & 0777) == 0600);
    ui_settings r2;
    assert(ui_load_settings(path, &r2));
    assert(!strcmp(r2.models[0].api_key, "sk-fc-e2e-0123456789"));

    puts("PASS apikey_store_test");
    return 0;
}
