/* 0112：SHA-256 基件测试——NIST 标准向量、奇分块流式一致性、
   fc_sha256_file 与系统 shasum 交叉核对（仅 POSIX）。 */
#include "../src/sha256.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int hexval(int ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

static void unhex(const char *hex, unsigned char out[32]) {
    for (int i = 0; i < 32; i++) {
        int hi = hexval(hex[2 * i]), lo = hexval(hex[2 * i + 1]);
        assert(hi >= 0 && lo >= 0);
        out[i] = (unsigned char)(hi * 16 + lo);
    }
}

static void expect(const void *data, size_t n, const char *want) {
    char got[FC_SHA256_HEX];
    assert(fc_sha256_hex(data, n, got) == 1);
    if (strcmp(got, want)) {
        fprintf(stderr, "sha256 mismatch:\n got %s\n want %s\n", got, want);
        exit(1);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];

    /* NIST FIPS 180-4 附例向量：空串、双块边界 56、跨多块 112 */
    expect("", 0,
           "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    expect("abc", 3,
           "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    expect("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56,
           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    expect("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
           "hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu", 112,
           "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1");

    /* 百万 'a'：多块流式基准 */
    {
        enum { N = 1000000 };
        char *big = malloc(N);
        assert(big);
        memset(big, 'a', N);
        expect(big, N,
               "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
        free(big);
    }

    /* 同数据按 1/2/3/7/13/64/40 奇分块流式再喂，须与整喂一致 */
    {
        unsigned char data[130], want[32], got[32];
        char want_hex[FC_SHA256_HEX];
        for (int i = 0; i < 130; i++) data[i] = (unsigned char)(i * 37 + i / 5);
        assert(fc_sha256_hex(data, sizeof data, want_hex) == 1);
        unhex(want_hex, want);

        fc_sha256_ctx c;
        fc_sha256_init(&c);
        static const size_t steps[] = {1, 2, 3, 7, 13, 64, 40};
        enum { NSTEP = sizeof steps / sizeof steps[0] };
        size_t off = 0;
        for (size_t i = 0; off < sizeof data; i = (i + 1) % NSTEP) {
            size_t remain = sizeof data - off;
            size_t take = steps[i] < remain ? steps[i] : remain;
            fc_sha256_update(&c, data + off, take);
            off += take;
        }
        assert(off == sizeof data);
        fc_sha256_final(&c, got);
        if (memcmp(want, got, sizeof want) != 0) {
            fprintf(stderr, "chunked stream mismatch\n");
            return 1;
        }
    }

    /* fc_sha256_file 与系统 shasum 交叉核对（POSIX）；打不开的路径返回 0 */
    {
        char path[512];
        snprintf(path, sizeof path, "%s/cross.bin", dir);
        FILE *f = fopen(path, "wb");
        assert(f);
        for (unsigned i = 0; i < 3000; i++) {
            unsigned char b = (unsigned char)(i * 31 + (i >> 3));
            assert(fwrite(&b, 1, 1, f) == 1);
        }
        assert(fclose(f) == 0);

        char mine[FC_SHA256_HEX];
        assert(fc_sha256_file(path, mine) == 1);
#ifndef _WIN32
        char cmd[1024], line[256];
        snprintf(cmd, sizeof cmd, "shasum -a 256 \"%s\"", path);
        FILE *p = popen(cmd, "r");
        assert(p);
        assert(fgets(line, sizeof line, p));
        assert(pclose(p) == 0);
        char *sp = strchr(line, ' ');
        assert(sp && (size_t)(sp - line) == 64);
        line[64] = 0;
        if (strcmp(mine, line)) {
            fprintf(stderr, "file hash mismatch:\n mine   %s\n shasum %s\n", mine, line);
            return 1;
        }
#endif
        unlink(path);
        char bad[FC_SHA256_HEX];
        assert(fc_sha256_file("/nonexistent/no-such-file.bin", bad) == 0);
    }

    printf("sha256_test: all assertions passed\n");
    return 0;
}
