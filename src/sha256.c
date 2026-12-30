/* SHA-256，FIPS 180-4 标准实现（公有领域算法，此处独立写出）。
   供 0112 载荷校验使用；无外部依赖。 */
#include "sha256.h"
#include "process.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const unsigned K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
    0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
    0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define ROTR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void compress(unsigned h[8], const unsigned char *p) {
    unsigned w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((unsigned)p[4 * i] << 24) | ((unsigned)p[4 * i + 1] << 16) |
               ((unsigned)p[4 * i + 2] << 8) | (unsigned)p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        unsigned s0 = ROTR(w[i - 15], 7) ^ ROTR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        unsigned s1 = ROTR(w[i - 2], 17) ^ ROTR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    unsigned a = h[0], b = h[1], c = h[2], d = h[3];
    unsigned e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
        unsigned S1 = ROTR(e, 6) ^ ROTR(e, 11) ^ ROTR(e, 25);
        unsigned ch = (e & f) ^ (~e & g);
        unsigned t1 = hh + S1 + ch + K[i] + w[i];
        unsigned S0 = ROTR(a, 2) ^ ROTR(a, 13) ^ ROTR(a, 22);
        unsigned mj = (a & b) ^ (a & c) ^ (b & c);
        unsigned t2 = S0 + mj;
        hh = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void fc_sha256_init(fc_sha256_ctx *c) {
    c->h[0] = 0x6a09e667; c->h[1] = 0xbb67ae85;
    c->h[2] = 0x3c6ef372; c->h[3] = 0xa54ff53a;
    c->h[4] = 0x510e527f; c->h[5] = 0x9b05688c;
    c->h[6] = 0x1f83d9ab; c->h[7] = 0x5be0cd19;
    c->len = 0;
    c->bytes = 0;
}

void fc_sha256_update(fc_sha256_ctx *c, const void *data, size_t n) {
    const unsigned char *p = data;
    c->bytes += n;
    while (n) {
        size_t take = 64 - c->len;
        if (take > n) take = n;
        memcpy(c->buf + c->len, p, take);
        c->len += take;
        p += take;
        n -= take;
        if (c->len == 64) {
            compress(c->h, c->buf);
            c->len = 0;
        }
    }
}

void fc_sha256_final(fc_sha256_ctx *c, unsigned char out[32]) {
    unsigned long long bits = c->bytes * 8;
    unsigned char pad = 0x80;
    fc_sha256_update(c, &pad, 1);
    unsigned char zero = 0;
    while (c->len != 56)
        fc_sha256_update(c, &zero, 1);
    unsigned char tail[8];
    for (int i = 0; i < 8; i++)
        tail[i] = (unsigned char)(bits >> (56 - 8 * i));
    /* 直接写入 buf 避免计入长度字段（bytes 在此后不再使用） */
    memcpy(c->buf + 56, tail, 8);
    compress(c->h, c->buf);
    for (int i = 0; i < 8; i++) {
        out[4 * i] = (unsigned char)(c->h[i] >> 24);
        out[4 * i + 1] = (unsigned char)(c->h[i] >> 16);
        out[4 * i + 2] = (unsigned char)(c->h[i] >> 8);
        out[4 * i + 3] = (unsigned char)c->h[i];
    }
}

static void to_hex(const unsigned char d[32], char out[FC_SHA256_HEX]) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out[2 * i] = hex[d[i] >> 4];
        out[2 * i + 1] = hex[d[i] & 15];
    }
    out[64] = 0;
}

int fc_sha256_hex(const void *data, size_t n, char out[FC_SHA256_HEX]) {
    fc_sha256_ctx c;
    unsigned char d[32];
    fc_sha256_init(&c);
    fc_sha256_update(&c, data, n);
    fc_sha256_final(&c, d);
    to_hex(d, out);
    return 1;
}

int fc_sha256_file(const char *path, char out[FC_SHA256_HEX]) {
    enum { WIN = 64 * 1024 };
    unsigned char *win = malloc(WIN);
    if (!win) return 0;
    FILE *f;
#ifdef _WIN32
    wchar_t *w = fc_wide(path);
    if (!w) { free(win); return 0; }
    f = _wfopen(w, L"rb");
    free(w);
#else
    f = fopen(path, "rb");
#endif
    if (!f) { free(win); return 0; }
    fc_sha256_ctx c;
    fc_sha256_init(&c);
    size_t got;
    int ok = 1;
    while ((got = fread(win, 1, WIN, f)) > 0)
        fc_sha256_update(&c, win, got);
    if (ferror(f)) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (ok) {
        unsigned char d[32];
        fc_sha256_final(&c, d);
        to_hex(d, out);
    }
    free(win);
    return ok;
}
