/* 0005 R1（0083 S5）：edition.json 载荷清单探测、kit 匹配与零 Python
   哨兵的纯逻辑测试（不依赖 UI）。清单格式与 tools/package_win_full.sh
   写入的实发结构一致。 */
#include "../src/edition.h"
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

    printf("PASS: edition manifest probe, kit matching and PE libpython sentinel "
           "(missing/invalid/light/fields/match/pe)\n");
    return 0;
}
