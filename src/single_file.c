#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "single_file.h"
#include "process.h"
#include "log.h"
#include "path_utils.h"
#include "i18n.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>   /* 0117 D5：discard_build_dir 需要 DeleteFileW/RemoveDirectoryW；
                           该函数位于 win.inc include 点之前，等 win.inc 自带不可见 */
#else
#include <fcntl.h>
#include <unistd.h>
#endif

static uint64_t hash_bytes(const char *s, size_t n) {
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < n; ++i) { h ^= (unsigned char)s[i]; h *= UINT64_C(1099511628211); }
    return h;
}

/* 0117（批次 D1）：扩展名按大小写不敏感比对。机房 Windows 常见 .C/.CPP
   大写混存；gcc 把大写 .C 当 C++ 的变体传统对初学者不可解释，不采纳。 */
static int language_ext_eq(const char *dot, const char *ext) {
    size_t n = strlen(ext);
    if (strlen(dot) != n) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char a = (unsigned char)dot[i], b = (unsigned char)ext[i];
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return 0;
    }
    return 1;
}

fc_language fc_lang_of(const char *path) {
    const char *dot = strrchr(path, '.');
    if (dot) {
        if (language_ext_eq(dot, ".c")) return FC_C;
        if (language_ext_eq(dot, ".cpp") || language_ext_eq(dot, ".cc") ||
            language_ext_eq(dot, ".cxx") || language_ext_eq(dot, ".c++")) return FC_CPP;
        if (language_ext_eq(dot, ".h") || language_ext_eq(dot, ".hpp") ||
            language_ext_eq(dot, ".hh") || language_ext_eq(dot, ".hxx")) return FC_HEADER;
        if (language_ext_eq(dot, ".md") || language_ext_eq(dot, ".markdown")) return FC_MD;
    }
    return FC_TEXT;
}

const char *fc_editor_lang(fc_language language) {
    switch (language) {
    case FC_C: return "c";
    case FC_CPP: case FC_HEADER: return "cpp";
    case FC_MD: return "text"; /* CUI lexicon has no markdown key yet */
    default: return "text";
    }
}

int fc_lang_buildable(fc_language language) {
    return language == FC_C || language == FC_CPP;
}

const char *fc_template_text(fc_language language) {
    switch (language) {
    case FC_MD:
        return "# Markdown 文档\n\n正文……\n\n- 列表项\n";
    case FC_C:
        return "#include <stdio.h>\n\nint main(void) {\n    puts(\"Hello, Fangcun!\");\n    return 0;\n}\n";
    default:
        return "#include <iostream>\n\nint main() {\n    std::cout << \"Hello, Fangcun!\\n\";\n    return 0;\n}\n";
    }
}

void fc_new(fc_document *doc, fc_language language) {
    memset(doc, 0, sizeof *doc);
    doc->language = language;
    doc->encoding = FC_ENC_UTF8;
    doc->eol = FC_EOL_LF;
    strcpy(doc->text, fc_template_text(language));
    doc->dirty = 1;
}

#ifndef _WIN32
static fc_result read_source(const char *path, char *text, size_t cap, uint64_t *hash) {
    struct stat st;
    if (lstat(path, &st) || !S_ISREG(st.st_mode)) return FC_IO;
    if ((uint64_t)st.st_size >= cap) return FC_TOO_LARGE;
    FILE *f = fopen(path, "rb");
    if (!f) return FC_IO;
    size_t n = fread(text, 1, cap, f);
    int bad = ferror(f), extra = 0;
    if (n == cap) extra = fgetc(f) != EOF;
    if (fclose(f) || bad) return FC_IO;
    if (n >= cap || extra) return FC_TOO_LARGE;
    if (memchr(text, 0, n)) return FC_INVALID;
    text[n] = 0;
    *hash = hash_bytes(text, n);
    return FC_OK;
}
#else
static fc_result win_read_source(const char *path, char *text, size_t cap, uint64_t *hash);
static fc_result win_save_source(const fc_document *doc, const char *path,
                                 const char *bytes, size_t n, int ignore_conflict);
static fc_result win_build_run(const fc_document *doc, const char *compiler,
                               const fc_build_config *cfg, fc_execution *out, int do_run);
static int fc_transcode(const char *in, size_t in_n, char *out, size_t out_cap,
                        size_t *out_n, int gbk_to_utf8);
#define read_source win_read_source
#endif

/* Strict UTF-8 validation (no surrogates, no overlong forms). */
static int utf8_valid(const char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        size_t len;
        unsigned cp;
        if (c < 0x80) { i++; continue; }
        if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1Fu; }
        else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0Fu; }
        else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07u; }
        else return 0;
        if (i + len > n) return 0;
        for (size_t k = 1; k < len; k++) {
            unsigned char cc = (unsigned char)s[i + k];
            if ((cc & 0xC0) != 0x80) return 0;
            cp = (cp << 6) | (cc & 0x3Fu);
        }
        if (len == 2 && cp < 0x80) return 0;
        if (len == 3 && cp < 0x800) return 0;
        if (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return 0;
        if (cp >= 0xD800 && cp <= 0xDFFF) return 0;
        i += len;
    }
    return 1;
}

#ifndef _WIN32
#include <iconv.h>
static int fc_transcode(const char *in, size_t in_n, char *out, size_t out_cap,
                        size_t *out_n, int gbk_to_utf8) {
    iconv_t cd = iconv_open(gbk_to_utf8 ? "UTF-8" : "GBK", gbk_to_utf8 ? "GBK" : "UTF-8");
    if (cd == (iconv_t)-1) return 0;
    char *inp = (char *)in;
    char *outp = out;
    size_t isl = in_n, osl = out_cap;
    size_t r = iconv(cd, &inp, &isl, &outp, &osl);
    iconv_close(cd);
    if (r == (size_t)-1) return 0;
    *out_n = out_cap - osl;
    return 1;
}
#endif

fc_result fc_open(fc_document *doc, const char *path, fc_encoding default_encoding) {
    if (!path || !*path || strlen(path) >= FC_PATH_CAP) return FC_INVALID;
    /* Do not change the current document on a failed open. */
    char *raw = malloc(FC_TEXT_CAP);
    if (!raw) return FC_IO;
    uint64_t hash = 0;
    fc_result r = read_source(path, raw, FC_TEXT_CAP, &hash);
    if (r != FC_OK) { free(raw); return r; }
    size_t off = 0;
    if (strlen(raw) >= 3 && (unsigned char)raw[0] == 0xEF &&
        (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) off = 3;
    char *body = raw + off;
    size_t n = strlen(body);
    fc_eol eol = strstr(body, "\r\n") ? FC_EOL_CRLF : FC_EOL_LF;
    fc_encoding enc = FC_ENC_UTF8;
    char *text = malloc(FC_TEXT_CAP);
    size_t tlen = 0;
    if (!text) { free(raw); return FC_IO; }
    if (default_encoding == FC_ENC_GBK && !utf8_valid(body, n)) {
        size_t conv_n = 0;
        if (!fc_transcode(body, n, text, FC_TEXT_CAP, &conv_n, 1)) {
            free(text); free(raw); return FC_INVALID;
        }
        tlen = conv_n;
        enc = FC_ENC_GBK;
    } else {
        memcpy(text, body, n);
        tlen = n;
    }
    /* Normalize CRLF to LF so the editor sees one newline style. */
    size_t o = 0;
    for (size_t i = 0; i < tlen;) {
        if (text[i] == '\r' && i + 1 < tlen && text[i + 1] == '\n') i++;
        text[o++] = text[i++];
    }
    free(raw);
    memset(doc, 0, sizeof *doc);
    strcpy(doc->path, path);
    memcpy(doc->text, text, o);
    doc->text[o] = 0;
    free(text);
    doc->disk_hash = hash;
    doc->language = fc_lang_of(path);
    doc->encoding = enc;
    doc->eol = eol;
    doc->has_path = 1;
    return FC_OK;
}

static fc_result fc_save_impl(fc_document *doc, const char *path, int ignore_conflict) {
    if (!path || !*path || strlen(path) >= FC_PATH_CAP) return FC_INVALID;
    fc_language lang = fc_lang_of(path);
    if (lang != doc->language) return FC_INVALID;
    if (doc->has_path && strcmp(doc->path, path)) return FC_CONFLICT; /* Save As not supported. */
    size_t n = strnlen(doc->text, FC_TEXT_CAP);
    if (n == FC_TEXT_CAP) return FC_TOO_LARGE;
    /* On-disk bytes: LF → CRLF when the document uses CRLF, then GBK if asked. */
    char *buf = malloc(FC_TEXT_CAP);
    if (!buf) return FC_IO;
    size_t len = 0;
    for (size_t i = 0; i < n; i++) {
        if (len + 8 > FC_TEXT_CAP) { free(buf); return FC_TOO_LARGE; }
        if (doc->eol == FC_EOL_CRLF && doc->text[i] == '\n' &&
            (i == 0 || doc->text[i - 1] != '\r')) buf[len++] = '\r';
        buf[len++] = doc->text[i];
    }
    if (doc->encoding == FC_ENC_GBK) {
        char *gbk = malloc(FC_TEXT_CAP);
        size_t gbk_n = 0;
        if (!gbk) { free(buf); return FC_IO; }
        if (!fc_transcode(buf, len, gbk, FC_TEXT_CAP, &gbk_n, 0)) {
            free(gbk); free(buf); return FC_INVALID;
        }
        free(buf);
        buf = gbk;
        len = gbk_n;
    }
#ifndef _WIN32
    struct stat st;
    if (lstat(path, &st) == 0) {
        if (!doc->has_path || !S_ISREG(st.st_mode)) { free(buf); return FC_CONFLICT; }
        if (!ignore_conflict) {
            char *disk = malloc(FC_TEXT_CAP);
            if (!disk) { free(buf); return FC_IO; }
            uint64_t current = 0;
            fc_result r = read_source(path, disk, FC_TEXT_CAP, &current);
            free(disk);
            if (r != FC_OK || current != doc->disk_hash) { free(buf); return FC_CONFLICT; }
        }
    } else if (errno != ENOENT || doc->has_path) { free(buf); return FC_CONFLICT; }
    /* New files are created exclusively. Existing files are rechecked immediately
       before overwrite; a fully race-free replacement is left for a later revision. */
    int fd = open(path, O_WRONLY | O_CREAT | (doc->has_path ? 0 : O_EXCL) | O_NOFOLLOW, 0666);
    if (fd < 0) { free(buf); return errno == EEXIST || errno == ELOOP ? FC_CONFLICT : FC_IO; }
    if (doc->has_path && (fstat(fd, &st) || !S_ISREG(st.st_mode))) { close(fd); free(buf); return FC_CONFLICT; }
    /* For existing files, verify bytes again through this descriptor before truncation. */
    if (doc->has_path) {
        close(fd);
        fd = open(path, O_RDWR | O_NOFOLLOW);
        if (fd < 0) { free(buf); return FC_IO; }
        if (!ignore_conflict) {
            char *disk = malloc(FC_TEXT_CAP);
            if (!disk) { close(fd); free(buf); return FC_IO; }
            ssize_t got = read(fd, disk, FC_TEXT_CAP);
            int matches = got >= 0 && got < FC_TEXT_CAP && hash_bytes(disk, (size_t)got) == doc->disk_hash;
            free(disk);
            if (!matches) { close(fd); free(buf); return FC_CONFLICT; }
        }
        if (ftruncate(fd, 0) || lseek(fd, 0, SEEK_SET) < 0) { close(fd); free(buf); return FC_IO; }
    }
    size_t done = 0;
    while (done < len) {
        ssize_t wrote = write(fd, buf + done, len - done);
        if (wrote <= 0) { close(fd); free(buf); return FC_IO; }
        done += (size_t)wrote;
    }
    if (close(fd)) { free(buf); return FC_IO; }
#else
    fc_result win_result = win_save_source(doc, path, buf, len, ignore_conflict);
    if (win_result != FC_OK) { free(buf); return win_result; }
#endif
    /* path 可能就是 doc->path 本身（冲突裁决后强制回存），memmove 容忍重叠。 */
    memmove(doc->path, path, strlen(path) + 1);
    doc->has_path = 1;
    doc->language = lang;
    doc->disk_hash = hash_bytes(buf, len);
    free(buf);
    doc->dirty = 0;
    return FC_OK;
}

fc_result fc_save(fc_document *doc, const char *path) {
    return fc_save_impl(doc, path, 0);
}

fc_result fc_save_over(fc_document *doc, const char *path) {
    return fc_save_impl(doc, path, 1);
}

#ifndef _WIN32
/* Process execution lives in process.c. */
#endif

/* 0117（批次 D5）：构建产物临时目录收尾。调用方约定：编译失败／工具缺失、
   以及 F5 全链运行收尾后删除；F9 只编译（do_run=0）成功时保留（0111 的
   调试调试档重建链依赖产物在场）。目录内恒只有 program 一个产物；
   删除失败仅留痕，绝不改写已算好的 out->result。 */
static void discard_build_dir(const char *dir) {
    if (!dir || !dir[0]) return;
    char exe[FC_PATH_CAP];
#ifdef _WIN32
    if (snprintf(exe, sizeof exe, "%s%cprogram.exe", dir, fc_path_sep()) >= (int)sizeof exe)
        return;
#else
    if (snprintf(exe, sizeof exe, "%s%cprogram", dir, fc_path_sep()) >= (int)sizeof exe)
        return;
#endif
#ifdef _WIN32
    wchar_t *wx = fc_wide(exe), *wd = fc_wide(dir);
    if (wx) { DeleteFileW(wx); free(wx); }
    if (wd) {
        if (!RemoveDirectoryW(wd))
            FC_LOGW("build", "temp build dir not removed: %.128s", dir);
        free(wd);
    }
#else
    unlink(exe);
    if (rmdir(dir) != 0)
        FC_LOGW("build", "temp build dir not removed: %.128s", dir);
#endif
}

/* Copies s into buf and splits it on whitespace; out[i] point into buf and stay
   valid until buf is out of scope. Returns the token count (0 when empty). */
static int split_into(char *buf, const char *s, char **out, int cap) {
    if (!s || !*s) return 0;
    snprintf(buf, FC_RUN_FLAGS_CAP, "%s", s);
    int n = 0;
    char *p = buf;
    while (*p && n < cap) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        out[n++] = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = 0;
    }
    return n;
}

int fc_flags_have_opt(const char *flags) {
    if (!flags) return 0;
    for (const char *p = flags; *p;) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (p[0] == '-' && p[1] == 'O') return 1;
        while (*p && *p != ' ' && *p != '\t') p++;
    }
    return 0;
}

const char *fc_flag_quote_check(const fc_build_config *cfg) {
    if (!cfg) return NULL;
    const char *fields[3];
    fields[0] = cfg->extra_cflags;
    fields[1] = cfg->extra_cxxflags;
    fields[2] = cfg->link_libs;
    for (int i = 0; i < 3; i++)
        if (fields[i] && strchr(fields[i], '"'))
            return fc_text(UI_BUILD_FLAG_QUOTES);
    return NULL;
}

static fc_result build_run_internal(fc_document *doc, const char *cc, const char *cxx,
                                     const fc_build_config *cfg, fc_execution *out, int do_run,
                                     const volatile int *cancel,
                                     void (*on_chunk)(const char *data, size_t len, void *user),
                                     void *user) {
    memset(out, 0, sizeof *out);
    out->compile_exit = out->run_exit = -1;
    out->debug = cfg && cfg->debug;
    if (!doc->has_path || doc->dirty) return out->result = FC_INVALID;
    if (fc_lang_of(doc->path) != doc->language || !fc_lang_buildable(doc->language))
        return out->result = FC_UNSUPPORTED;
    /* 0116（批次 C1）：引号 flags／链接库显式拒绝并落进构建输出，
       不再让无空格引号串进入后面的空白切分。 */
    const char *qmsg = fc_flag_quote_check(cfg);
    if (qmsg) {
        snprintf(out->build_output, sizeof out->build_output, "%s\n", qmsg);
        if (on_chunk) on_chunk(qmsg, strlen(qmsg), user);
        return out->result = FC_INVALID;
    }
    char *disk = malloc(FC_TEXT_CAP);
    if (!disk) return out->result = FC_IO;
    uint64_t current = 0;
    fc_result check = read_source(doc->path, disk, FC_TEXT_CAP, &current);
    free(disk);
    if (check != FC_OK || current != doc->disk_hash) return out->result = FC_CONFLICT;
    const char *compiler = doc->language == FC_C ? cc : cxx;
    if (!compiler || !*compiler || compiler[0] == '-')
        return out->result = FC_TOOL_MISSING;
#ifdef _WIN32
    /* Windows 侧按裸名走 PATH 搜索（win_build_run 注入编译器目录），不接受路径分隔符。 */
    if (strchr(compiler, '/') || strchr(compiler, '\\'))
        return out->result = FC_TOOL_MISSING;
#else
    /* POSIX 允许绝对路径（工具链探测返回全路径），裸名仍按 PATH 搜索。 */
    if (strchr(compiler, '/') && access(compiler, X_OK) != 0)
        return out->result = FC_TOOL_MISSING;
#endif
#ifdef _WIN32
    /* Windows 编译走阻塞的 win_build_run，暂不支持流式与中途取消。 */
    (void)cancel; (void)on_chunk; (void)user;
    return out->result = win_build_run(doc, compiler, cfg, out, do_run);
#else
    const char *base = getenv("TMPDIR");
    if (!base || !*base) base = "/tmp";
    if (snprintf(out->build_dir, sizeof out->build_dir, "%s%sfangcun-XXXXXX",
                 base, (base[strlen(base) - 1] == '/' || base[strlen(base) - 1] == '\\') ? "" : (char[2]){fc_path_sep(), 0}) >= (int)sizeof out->build_dir)
        return out->result = FC_INVALID;
    if (!mkdtemp(out->build_dir)) return out->result = FC_IO;
    char binary[FC_PATH_CAP];
    if (snprintf(binary, sizeof binary, "%s%cprogram", out->build_dir, fc_path_sep()) >= (int)sizeof binary)
        return out->result = FC_INVALID;
    char flags_buf[FC_RUN_FLAGS_CAP], libs_buf[FC_RUN_FLAGS_CAP];
    char *tokens[2][80];
    const char *extra = doc->language == FC_C ?
        (cfg ? cfg->extra_cflags : NULL) : (cfg ? cfg->extra_cxxflags : NULL);
    int nflags = split_into(flags_buf, extra, tokens[0], 80);
    int nlibs = split_into(libs_buf, cfg ? cfg->link_libs : NULL, tokens[1], 80);
    char *args[96]; int argc = 0;
    args[argc++] = (char *)compiler;
    args[argc++] = (char *)(doc->language == FC_C ? "-std=c11" : "-std=c++17");
    for (int i = 0; i < nflags; i++) args[argc++] = tokens[0][i];
    /* 调试档（0005 §10.4）：-g 拼在用户 flags 后保证在场（同名后者生效）；
       -O0 仅在用户没有自带任何 -O* 时补缺省档。 */
    if (cfg && cfg->debug) {
        args[argc++] = (char *)"-g";
        if (!fc_flags_have_opt(extra)) args[argc++] = (char *)"-O0";
    }
    args[argc++] = (char *)"-o"; args[argc++] = binary; args[argc++] = (char *)doc->path;
    for (int i = 0; i < nlibs; i++) args[argc++] = tokens[1][i];
    args[argc] = NULL;
    int tool_missing = 0;
    fc_result r = fc_process_run_live(compiler, args, NULL, NULL, out->build_output, sizeof out->build_output,
                                 10000, &out->compile_exit, &tool_missing, cancel, on_chunk, user);
    if (r != FC_OK) { discard_build_dir(out->build_dir); return out->result = r; }
    if (tool_missing) { discard_build_dir(out->build_dir); return out->result = FC_TOOL_MISSING; }
    if (out->compile_exit) { discard_build_dir(out->build_dir); return out->result = FC_COMPILE_FAILED; }
    if (!do_run) return out->result = FC_OK;
    char captured[FC_OUTPUT_CAP];
    char args_buf[FC_RUN_FLAGS_CAP];
    char *rargs[64];
    int nargs = split_into(args_buf, cfg ? cfg->run_args : NULL, rargs, 64);
    char *runargs[66];
    runargs[0] = binary;
    for (int i = 0; i < nargs; i++) runargs[1 + i] = rargs[i];
    runargs[1 + nargs] = NULL;
    const char *slash = strrchr(doc->path, '/');
    char cwd[FC_PATH_CAP];
    if (cfg && cfg->run_cwd && *cfg->run_cwd) snprintf(cwd, sizeof cwd, "%s", cfg->run_cwd);
    else if (slash) {
        size_t len = (size_t)(slash - doc->path);
        if (!len) len = 1;
        memcpy(cwd, doc->path, len); cwd[len] = 0;
    } else strcpy(cwd, ".");
    r = fc_process_run(binary, runargs, cwd, cfg ? cfg->run_env : NULL, captured, sizeof captured,
                       10000, &out->run_exit, &tool_missing);
    strcpy(out->run_output, captured);
    discard_build_dir(out->build_dir); /* 运行收尾即清理（0117 D5） */
    if (r != FC_OK) return out->result = r;
    return out->result = out->run_exit ? FC_RUN_FAILED : FC_OK;
#endif
}

static void log_exec(const char *op, fc_document *doc, const char *compiler,
                     fc_result r, const fc_execution *out) {
    if (!fc_log_enabled()) return;
    fc_log_level level = (r == FC_OK) ? FC_LOG_INFO :
                         (r == FC_INVALID || r == FC_UNSUPPORTED || r == FC_CONFLICT) ? FC_LOG_INFO : FC_LOG_WARN;
    fc_log_write(level, "build", "%s lang=%s compiler=%s file=%s -> %s compile_exit=%d run_exit=%d dir=%s",
                 op, doc->language == FC_CPP ? "c++" : doc->language == FC_C ? "c" : "text",
                 compiler ? compiler : "-", doc->path, fc_result_name(r),
                 out->compile_exit, out->run_exit, out->build_dir);
}

fc_result fc_build_run(fc_document *doc, const char *cc, const char *cxx,
                       const fc_build_config *cfg, fc_execution *out) {
    fc_result r = build_run_internal(doc, cc, cxx, cfg, out, 1, NULL, NULL, NULL);
    log_exec("build+run", doc, doc->language == FC_CPP ? cxx : cc, r, out);
    return r;
}

fc_result fc_compile(fc_document *doc, const char *cc, const char *cxx,
                    const fc_build_config *cfg, fc_execution *out) {
    fc_result r = build_run_internal(doc, cc, cxx, cfg, out, 0, NULL, NULL, NULL);
    log_exec("compile", doc, doc->language == FC_CPP ? cxx : cc, r, out);
    return r;
}

/* POSIX streams and honors cancel; the Windows path stays blocking and
   delivers the whole compile output at completion (win_build_run). */
fc_result fc_compile_live(fc_document *doc, const char *cc, const char *cxx,
                          const fc_build_config *cfg, fc_execution *out,
                          const volatile int *cancel,
                          void (*on_chunk)(const char *data, size_t len, void *user), void *user) {
    fc_result r = build_run_internal(doc, cc, cxx, cfg, out, 0, cancel, on_chunk, user);
    log_exec("compile", doc, doc->language == FC_CPP ? cxx : cc, r, out);
    return r;
}

fc_result fc_run_spawn(const char *binary, const char *cwd_default,
                       const fc_build_config *cfg, struct fc_proc **out) {
    if (!binary || !*binary || !out) return FC_INVALID;
    char args_buf[FC_RUN_FLAGS_CAP];
    char *tokens[64];
    int nargs = split_into(args_buf, cfg ? cfg->run_args : NULL, tokens, 64);
    char *runargs[66];
    runargs[0] = (char *)binary;
    for (int i = 0; i < nargs; i++) runargs[1 + i] = tokens[i];
    runargs[1 + nargs] = NULL;
    const char *cwd = (cfg && cfg->run_cwd && *cfg->run_cwd) ? cfg->run_cwd : cwd_default;
    int missing = 0;
    fc_result r = fc_proc_spawn(binary, runargs, cwd, cfg ? cfg->run_env : NULL, &missing, out);
    if (r == FC_OK && missing) { *out = NULL; return FC_IO; } /* built binary vanished */
    return r;
}

#ifdef _WIN32
#include "single_file_win.inc"
#endif

const char *fc_result_name(fc_result result) {
    switch (result) {
    case FC_OK: return "Completed";
    case FC_INVALID: return "Save the current C/C++ source before running";
    case FC_IO: return "File or process I/O failed";
    case FC_CONFLICT: return "File exists or changed on disk; no overwrite";
    case FC_TOO_LARGE: return "Source exceeds the editor capacity";
    case FC_TOOL_MISSING: return "Compiler missing; configure CC or CXX";
    case FC_COMPILE_FAILED: return "Compilation or linking failed; program not run";
    case FC_RUN_FAILED: return "Program exited with nonzero status";
    case FC_TIMED_OUT: return "Timed out";
    case FC_CMAKE_MISSING: return "CMake missing; configure its path in settings";
    case FC_UNSUPPORTED: return "This build/run backend is not implemented on this OS";
    case FC_CANCELLED: return "Cancelled";
    }
    return "Unknown result";
}
