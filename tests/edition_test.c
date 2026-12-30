/* 0005 R1（0083 S5）：edition.json 载荷清单探测、kit 匹配与零 Python
   哨兵的纯逻辑测试（不依赖 UI）。清单格式与 tools/package_win_full.sh
   写入的实发结构一致。 */
#include "../src/edition.h"
#include "../src/sha256.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#endif

static char dir[96];

static void write_manifest(const char *json) {
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%sedition.json", dir);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs(json, f);
    assert(!fclose(f));
}

/* 与 package_win_full.sh 同构的最小实发清单（x64，gdb 未含）。 */
static const char *FULL_MANIFEST =
    "{\"edition\":\"full\",\"platform\":\"windows\",\"abi\":64,\"version\":\"v0.1.1-alpha\","
    "\"kernel_min\":\"578b0ab\",\"built_at\":\"2026-12-28 21:09\","
    "\"kits\":[{\"id\":\"winlibs-gcc-14.2.0-msvcrt-x86_64\","
    "\"root\":\"compilers/winlibs-gcc-14.2.0-msvcrt-x86_64\","
    "\"abi\":64,\"libc_flavor\":\"msvcrt\","
    "\"version\":\"gcc-14.2.0 / binutils-2.43.1 / cmake-3.31 / ninja-1.12.1 / make-4.4.1\","
    "\"source_zip_sha256\":\"5f5d\","
    "\"has\":{\"gcc\":true,\"g++\":true,\"mingw32-make\":true,\"ninja\":true,\"cmake\":true,"
    "\"gdbserver\":true,\"as\":true,\"ld\":true,\"ar\":true,\"objdump\":true},"
    "\"gdb\":false,\"gdb_note\":\"载荷不含 gdb（两来源均链接 libpython，见 tasks/0082）\"}],"
    "\"licenses\":{\"fangcun\":\"见仓库 LICENSE\"}}";

/* 拼一个最小 PE：单节，导入表含给定 DLL 名列表。 */
static void write_pe(const char *file, const char *const *names, int count) {
    unsigned char img[0x1000];
    memset(img, 0, sizeof img);
    long pe = 0x80, sec = pe + 4 + 20 + 224, raw = 0x200, va = 0x1000;
    memcpy(img, "MZ", 2);
    unsigned o = (unsigned)pe;
    img[0x3C] = o & 0xFF; img[0x3D] = (o >> 8) & 0xFF;
    memcpy(img + pe, "PE\0\0", 4);
    int coff = pe + 4;
    img[coff + 2] = 1;                      /* NumberOfSections */
    img[coff + 16] = 224;                   /* SizeOfOptionalHeader */
    int opt = coff + 20;
    img[opt] = 0x0b; img[opt + 1] = 0x01;   /* Magic = PE32 */
    img[opt + 92] = 16;                     /* NumberOfRvaAndSizes */
    unsigned desc_rva = (unsigned)va, desc_size = (unsigned)(count + 1) * 20;
    img[opt + 96 + 8] = desc_rva & 0xFF; img[opt + 96 + 9] = (desc_rva >> 8) & 0xFF;
    img[opt + 96 + 12] = desc_size & 0xFF; img[opt + 96 + 13] = (desc_size >> 8) & 0xFF;
    img[sec + 8] = 0x00; img[sec + 9] = 0x04;   /* VirtualSize = 0x400 */
    img[sec + 12] = va & 0xFF; img[sec + 13] = (va >> 8) & 0xFF;   /* VirtualAddress */
    img[sec + 16] = 0x00; img[sec + 17] = 0x04; /* SizeOfRawData = 0x400 */
    img[sec + 20] = raw & 0xFF; img[sec + 21] = (raw >> 8) & 0xFF; /* PointerToRawData */
    unsigned names_rva = desc_rva + desc_size, cur = names_rva;
    for (int i = 0; i < count; i++) {
        int d = (int)(raw + (size_t)i * 20);
        unsigned nr = cur;
        img[d + 12] = nr & 0xFF; img[d + 13] = (nr >> 8) & 0xFF;   /* Name RVA */
        size_t len = strlen(names[i]) + 1;
        memcpy(img + raw + (cur - desc_rva), names[i], len);
        cur += (unsigned)len;
    }
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%s%s", dir, file);
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fwrite(img, 1, sizeof img, f) == sizeof img);
    assert(!fclose(f));
}

/* ---- 0112：payload.sha256 三态核对用的目录/文件/清单辅助 ---- */

static void mk_nested_dir(const char *rel) {
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%s%s", dir, rel);
    for (char *q = path + strlen(dir); ; q++) {
        if (*q == '/' || *q == '\0') {
            char save = *q;
            *q = '\0';
            if (mkdir(path, 0755) != 0 && errno != EEXIST) assert(!"mkdir");
            *q = save;
            if (!save) break;
        }
    }
}

static void put_file(const char *rel, const char *body) {
    char path[FC_PATH_CAP];
    snprintf(path, sizeof path, "%s%s", dir, rel);
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs(body, f);
    assert(!fclose(f));
}

/* dir+rel：轮换静态缓冲，相邻语句各自独立。 */
static const char *build_path(const char *rel) {
    static char buf[4][FC_PATH_CAP];
    static int i = 0;
    i = (i + 1) & 3;
    snprintf(buf[i], FC_PATH_CAP, "%s%s", dir, rel);
    return buf[i];
}

/* 往 payload.sha256 写一行。wrong=0 按文件实内容取哈希；wrong=1 故意写
   对不上的哈希（等价文件被篡改）；crlf=1 模拟 Windows 换行。 */
static void write_manifest_line(FILE *f, const char *rel, int wrong, int crlf) {
    char path[FC_PATH_CAP], hex[FC_SHA256_HEX];
    if (wrong) assert(fc_sha256_hex("tampered", 8, hex) == 1);
    else {
        snprintf(path, sizeof path, "%s%s", dir, rel);
        assert(fc_sha256_file(path, hex) == 1);
    }
    fprintf(f, "%s  %s%s", hex, rel, crlf ? "\r\n" : "\n");
}

int main(void) {
    snprintf(dir, sizeof dir, "/tmp/fc-edition-test-%ld/", (long)getpid());
    assert(!mkdir(dir, 0755) || errno == EEXIST);

    /* 文件缺失＝轻量形态：返回 0 且 out 清零 */
    fc_edition ed;
    memset(&ed, 0xAA, sizeof ed);
    assert(!fc_edition_probe(dir, &ed));
    assert(!ed.present && !ed.kit_count && !ed.abi);

    /* JSON 非法 */
    write_manifest("{ not json ");
    assert(!fc_edition_probe(dir, &ed));

    /* edition 非 full（或缺失）都算轻量 */
    write_manifest("{\"edition\":\"light\",\"abi\":64,"
                   "\"kits\":[{\"id\":\"a\",\"root\":\"compilers/a\"}]}");
    assert(!fc_edition_probe(dir, &ed));
    write_manifest("{\"abi\":64,\"kits\":[{\"id\":\"a\",\"root\":\"compilers/a\"}]}");
    assert(!fc_edition_probe(dir, &ed));

    /* kits 缺失或为空数组 */
    write_manifest("{\"edition\":\"full\",\"abi\":64}");
    assert(!fc_edition_probe(dir, &ed));
    write_manifest("{\"edition\":\"full\",\"abi\":64,\"kits\":[]}");
    assert(!fc_edition_probe(dir, &ed));

    /* kit 条目缺 id/root：整条丢弃，全丢则轻量 */
    write_manifest("{\"edition\":\"full\",\"abi\":64,"
                   "\"kits\":[{\"id\":\"a\"},{\"root\":\"compilers/b\"}]}");
    assert(!fc_edition_probe(dir, &ed));

    /* 实发完整清单：全字段解析 */
    write_manifest(FULL_MANIFEST);
    memset(&ed, 0, sizeof ed);
    assert(fc_edition_probe(dir, &ed));
    assert(ed.present && ed.kit_count == 1 && ed.abi == 64);
    assert(!strcmp(ed.edition, "full") && !strcmp(ed.platform, "windows"));
    assert(!strcmp(ed.kernel_min, "578b0ab"));
    fc_edition_kit *k = &ed.kits[0];
    assert(!strcmp(k->id, "winlibs-gcc-14.2.0-msvcrt-x86_64"));
    assert(!strcmp(k->libc_flavor, "msvcrt") && !k->gdb);
    assert(k->gdb_note[0] && strstr(k->gdb_note, "tasks/0082"));
    assert(k->tool_count == 10);
    int gcc = -1, ninja = -1;
    for (int i = 0; i < k->tool_count; i++) {
        if (!strcmp(k->tools[i], "gcc")) gcc = i;
        if (!strcmp(k->tools[i], "ninja")) ninja = i;
    }
    assert(gcc >= 0 && k->tool_ok[gcc] && ninja >= 0 && k->tool_ok[ninja]);

    /* kit 匹配：按目录末段，大小写不敏感、分隔符兼容 */
    assert(fc_edition_match(&ed, "C:\\fangcun\\compilers\\WinLibs-GCC-14.2.0-msvcrt-x86_64"));
    assert(fc_edition_match(&ed, "/opt/fangcun/compilers/winlibs-gcc-14.2.0-msvcrt-x86_64"));
    assert(!fc_edition_match(&ed, "/opt/fangcun/compilers/llvm-mingw"));
    assert(!fc_edition_match(&ed, ""));

    /* ---- 0112：payload.sha256 三态核对 ---- */
    {
        const char *K = "compilers/winlibs-gcc-14.2.0-msvcrt-x86_64";
        const char *REL_GCC = "compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/bin/gcc.txt";
        const char *REL_LD = "compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/bin/ld.txt";
        const char *REL_CMAKE = "compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/share/cmake.txt";
        char mp[FC_PATH_CAP];
        snprintf(mp, sizeof mp, "%spayload.sha256", dir);

        mk_nested_dir("compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/bin");
        mk_nested_dir("compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/share");
        put_file(REL_GCC, "GCC-BODY");
        put_file(REL_LD, "LD-BODY");
        put_file(REL_CMAKE, "CMAKE-BODY");
        put_file("compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/bin/extra.txt",
                 "EXTRA");   /* 清单外多出：不计差异 */

        /* ① 清单不在（轻量版/旧包）＋ed 缺席闭门：一律不可校验 */
        fc_edition_verify_out v;
        fc_edition dead;
        memset(&dead, 0, sizeof dead);
        assert(fc_edition_verify(dir, &dead, &v) == 0 && v.state == 0);

        /* ② 正常清单（CRLF，extra 未列）→ 通过 */
        FILE *f = fopen(mp, "wb");
        assert(f);
        write_manifest_line(f, REL_GCC, 0, 1);
        write_manifest_line(f, REL_LD, 0, 1);
        write_manifest_line(f, REL_CMAKE, 0, 1);
        assert(!fclose(f));
        assert(fc_edition_verify(dir, &ed, &v) == 1);
        assert(v.state == 1 && v.checked == 3);
        assert(!v.missing && !v.mismatched && v.bad_count == 0);
        assert(!v.kit_bad[0]);

        /* ③ 篡改＋缺失（同一清单不动，动文件侧）→ 差异如实分计 */
        put_file(REL_GCC, "TAMPERED-BODY");
        assert(!remove(build_path(REL_LD)) || errno == ENOENT);
        assert(fc_edition_verify(dir, &ed, &v) == 1);
        assert(v.state == 2 && v.checked == 3);
        assert(v.missing == 1 && v.mismatched == 1);
        assert(v.bad_count == 2 && v.kit_bad[0] == 2);
        assert(!strcmp(v.bad_sample[0], REL_GCC));
        assert(!strcmp(v.bad_sample[1], REL_LD));

        /* ④ 两 kit 归因分离＋不可归因行不崩、不入 kit_bad */
        write_manifest("{\"edition\":\"full\",\"abi\":64,\"kits\":["
                       "{\"id\":\"winlibs-gcc-14.2.0-msvcrt-x86_64\","
                       "\"root\":\"compilers/winlibs-gcc-14.2.0-msvcrt-x86_64\"},"
                       "{\"id\":\"llvm-fake\",\"root\":\"compilers/llvm-fake\"}]}");
        assert(fc_edition_probe(dir, &ed));
        assert(ed.kit_count == 2);
        mk_nested_dir("compilers/llvm-fake/bin");
        mk_nested_dir("compilers/unknown-kit");
        put_file("compilers/llvm-fake/bin/clang.txt", "CLANG");
        put_file("compilers/unknown-kit/x.txt", "OK-BODY");
        f = fopen(mp, "wb");
        assert(f);
        write_manifest_line(f, REL_GCC, 1, 0);   /* 清单错 → 篡改等价 */
        write_manifest_line(f, REL_LD, 1, 0);    /* 文件已删 → 缺失 */
        write_manifest_line(f, REL_CMAKE, 0, 0); /* 仍过 */
        write_manifest_line(f, "compilers/llvm-fake/bin/clang.txt", 1, 0);
        write_manifest_line(f, "compilers/unknown-kit/x.txt", 0, 0); /* 对不上 kit */
        assert(!fclose(f));
        assert(fc_edition_verify(dir, &ed, &v) == 1);
        assert(v.state == 2 && v.checked == 5);
        assert(v.missing == 1 && v.mismatched == 2);
        assert(v.kit_bad[0] == 2 && v.kit_bad[1] == 1);
        assert(v.bad_count == 3);

        /* ⑤ 整份清单无有效行 → 当作不可校验（返回 0） */
        f = fopen(mp, "wb");
        assert(f);
        fputs("not a manifest line one\nshort\n???\n", f);
        assert(!fclose(f));
        assert(fc_edition_verify(dir, &ed, &v) == 0 && v.state == 0);

        /* 清理 0112 段落增量 */
        assert(!remove(build_path(REL_GCC)) || errno == ENOENT);
        assert(!remove(build_path(REL_LD)) || errno == ENOENT);
        assert(!remove(build_path(REL_CMAKE)) || errno == ENOENT);
        assert(!remove(build_path(
            "compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/bin/extra.txt")) || errno == ENOENT);
        assert(!remove(build_path("compilers/llvm-fake/bin/clang.txt")) || errno == ENOENT);
        assert(!remove(build_path("compilers/unknown-kit/x.txt")) || errno == ENOENT);
        assert(!remove(mp) || errno == ENOENT);
        assert(!rmdir(build_path("compilers/llvm-fake/bin")) || errno == ENOENT);
        assert(!rmdir(build_path("compilers/llvm-fake")) || errno == ENOENT);
        assert(!rmdir(build_path("compilers/unknown-kit")) || errno == ENOENT);
        assert(!rmdir(build_path("compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/bin"))
               || errno == ENOENT);
        assert(!rmdir(build_path("compilers/winlibs-gcc-14.2.0-msvcrt-x86_64/share"))
               || errno == ENOENT);
        assert(!rmdir(build_path(K)) || errno == ENOENT);
        assert(!rmdir(build_path("compilers")) || errno == ENOENT);
    }

    /* 零 Python 哨兵：干净导入表＝0，含 libpython＝1，非 PE＝-1 */
    const char *clean[] = { "kernel32.dll", "msvcrt.dll", "libwinpthread-1.dll" };
    write_pe("gdb_clean.exe", clean, 3);
    char p[FC_PATH_CAP];
    snprintf(p, sizeof p, "%sgdb_clean.exe", dir);
    assert(fc_pe_libpython_imports(p) == 0);
    const char *dirty[] = { "kernel32.dll", "LIBPYTHON3.9.DLL" };
    write_pe("gdb_py.exe", dirty, 2);
    snprintf(p, sizeof p, "%sgdb_py.exe", dir);
    assert(fc_pe_libpython_imports(p) == 1);
    snprintf(p, sizeof p, "%snot_pe.exe", dir);
    FILE *f = fopen(p, "wb");
    assert(f);
    assert(fwrite("\x7f""ELF", 1, 4, f) == 4 && !fclose(f));
    assert(fc_pe_libpython_imports(p) == -1);
    assert(fc_pe_libpython_imports("/nonexistent/tool") == -1);

    char file[FC_PATH_CAP];
    snprintf(file, sizeof file, "%sgdb_clean.exe", dir);
    assert(!remove(file));
    snprintf(file, sizeof file, "%sgdb_py.exe", dir);
    assert(!remove(file));
    snprintf(file, sizeof file, "%snot_pe.exe", dir);
    assert(!remove(file));
    snprintf(file, sizeof file, "%sedition.json", dir);
    assert(!remove(file));
    assert(!rmdir(dir));

    printf("PASS: edition manifest probe, kit matching, PE libpython sentinel and "
           "payload verify tri-state (missing/invalid/light/fields/match/pe/payload)\n");
    return 0;
}
