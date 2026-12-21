#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "single_file.h"
#include "process.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

static uint64_t hash_bytes(const char *s, size_t n) {
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < n; ++i) { h ^= (unsigned char)s[i]; h *= UINT64_C(1099511628211); }
    return h;
}

static int language_for(const char *path, fc_language *lang) {
    const char *dot = strrchr(path, '.');
    if (!dot) return 0;
    if (!strcmp(dot, ".c")) { *lang = FC_C; return 1; }
    if (!strcmp(dot, ".cpp")) { *lang = FC_CPP; return 1; }
    return 0;
}

const char *fc_template_text(fc_language language) {
    return language == FC_C
        ? "#include <stdio.h>\n\nint main(void) {\n    puts(\"Hello, Fangcun!\");\n    return 0;\n}\n"
        : "#include <iostream>\n\nint main() {\n    std::cout << \"Hello, Fangcun!\\n\";\n    return 0;\n}\n";
}

void fc_new(fc_document *doc, fc_language language) {
    memset(doc, 0, sizeof *doc);
    doc->language = language;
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
static fc_result win_save_source(const fc_document *doc, const char *path, size_t n);
static fc_result win_build_run(const fc_document *doc, const char *compiler, fc_execution *out, int do_run);
#define read_source win_read_source
#endif

fc_result fc_open(fc_document *doc, const char *path) {
    fc_language lang;
    if (!path || !*path || strlen(path) >= FC_PATH_CAP || !language_for(path, &lang)) return FC_INVALID;
    /* Do not change the current document on a failed open. */
    char *text = malloc(FC_TEXT_CAP);
    if (!text) return FC_IO;
    uint64_t hash = 0;
    fc_result r = read_source(path, text, FC_TEXT_CAP, &hash);
    if (r == FC_OK) {
        memset(doc, 0, sizeof *doc);
        strcpy(doc->path, path);
        strcpy(doc->text, text);
        doc->disk_hash = hash;
        doc->language = lang;
        doc->has_path = 1;
    }
    free(text);
    return r;
}

fc_result fc_save(fc_document *doc, const char *path) {
    fc_language lang;
    if (!path || !*path || strlen(path) >= FC_PATH_CAP || !language_for(path, &lang)) return FC_INVALID;
    if (lang != doc->language) return FC_INVALID;
    if (doc->has_path && strcmp(doc->path, path)) return FC_CONFLICT; /* Save As not supported. */
    size_t n = strnlen(doc->text, FC_TEXT_CAP);
    if (n == FC_TEXT_CAP) return FC_TOO_LARGE;
#ifndef _WIN32
    struct stat st;
    if (lstat(path, &st) == 0) {
        if (!doc->has_path || !S_ISREG(st.st_mode)) return FC_CONFLICT;
        char *disk = malloc(FC_TEXT_CAP);
        if (!disk) return FC_IO;
        uint64_t current = 0;
        fc_result r = read_source(path, disk, FC_TEXT_CAP, &current);
        free(disk);
        if (r != FC_OK || current != doc->disk_hash) return FC_CONFLICT;
    } else if (errno != ENOENT || doc->has_path) return FC_CONFLICT;
    /* New files are created exclusively. Existing files are rechecked immediately
       before overwrite; a fully race-free replacement is left for a later revision. */
    int fd = open(path, O_WRONLY | O_CREAT | (doc->has_path ? 0 : O_EXCL) | O_NOFOLLOW, 0666);
    if (fd < 0) return errno == EEXIST || errno == ELOOP ? FC_CONFLICT : FC_IO;
    if (doc->has_path && (fstat(fd, &st) || !S_ISREG(st.st_mode))) { close(fd); return FC_CONFLICT; }
    /* For existing files, verify bytes again through this descriptor before truncation. */
    if (doc->has_path) {
        close(fd);
        fd = open(path, O_RDWR | O_NOFOLLOW);
        if (fd < 0) return FC_IO;
        char *disk = malloc(FC_TEXT_CAP);
        if (!disk) { close(fd); return FC_IO; }
        ssize_t got = read(fd, disk, FC_TEXT_CAP);
        int matches = got >= 0 && got < FC_TEXT_CAP && hash_bytes(disk, (size_t)got) == doc->disk_hash;
        free(disk);
        if (!matches || ftruncate(fd, 0) || lseek(fd, 0, SEEK_SET) < 0) { close(fd); return FC_CONFLICT; }
    }
    size_t done = 0;
    while (done < n) {
        ssize_t wrote = write(fd, doc->text + done, n - done);
        if (wrote <= 0) { close(fd); return FC_IO; }
        done += (size_t)wrote;
    }
    if (close(fd)) return FC_IO;
#else
    fc_result win_result = win_save_source(doc, path, n);
    if (win_result != FC_OK) return win_result;
#endif
    strcpy(doc->path, path);
    doc->has_path = 1;
    doc->language = lang;
    doc->disk_hash = hash_bytes(doc->text, n);
    doc->dirty = 0;
    return FC_OK;
}

#ifndef _WIN32
/* Process execution lives in process.c. */
#endif

static fc_result build_run_internal(fc_document *doc, const char *cc, const char *cxx,
                                     fc_execution *out, int do_run) {
    memset(out, 0, sizeof *out);
    out->compile_exit = out->run_exit = -1;
    if (!doc->has_path || doc->dirty) return out->result = FC_INVALID;
    fc_language lang;
    if (!language_for(doc->path, &lang) || lang != doc->language) return out->result = FC_INVALID;
    char *disk = malloc(FC_TEXT_CAP);
    if (!disk) return out->result = FC_IO;
    uint64_t current = 0;
    fc_result check = read_source(doc->path, disk, FC_TEXT_CAP, &current);
    free(disk);
    if (check != FC_OK || current != doc->disk_hash) return out->result = FC_CONFLICT;
    const char *compiler = doc->language == FC_C ? cc : cxx;
    if (!compiler || !*compiler || strchr(compiler, '/') || strchr(compiler, '\\') || compiler[0] == '-')
        return out->result = FC_TOOL_MISSING;
#ifdef _WIN32
    return out->result = win_build_run(doc, compiler, out, do_run);
#else
    const char *base = getenv("TMPDIR");
    if (!base || !*base) base = "/tmp";
    if (snprintf(out->build_dir, sizeof out->build_dir, "%s%sfangcun-XXXXXX",
                 base, base[strlen(base) - 1] == '/' ? "" : "/") >= (int)sizeof out->build_dir)
        return out->result = FC_INVALID;
    if (!mkdtemp(out->build_dir)) return out->result = FC_IO;
    char binary[FC_PATH_CAP];
    if (snprintf(binary, sizeof binary, "%s/program", out->build_dir) >= (int)sizeof binary)
        return out->result = FC_INVALID;
    char *args[] = { (char *)compiler, doc->language == FC_C ? "-std=c11" : "-std=c++17",
                     "-o", binary, doc->path, NULL };
    int tool_missing = 0;
    fc_result r = fc_process_run(compiler, args, NULL, out->build_output, sizeof out->build_output,
                                 10000, &out->compile_exit, &tool_missing);
    if (r != FC_OK) return out->result = r;
    if (tool_missing) return out->result = FC_TOOL_MISSING;
    if (out->compile_exit) return out->result = FC_COMPILE_FAILED;
    if (!do_run) return out->result = FC_OK;
    char captured[FC_OUTPUT_CAP];
    char *runargs[] = { binary, NULL };
    const char *slash = strrchr(doc->path, '/');
    char cwd[FC_PATH_CAP];
    if (slash) {
        size_t len = (size_t)(slash - doc->path);
        if (!len) len = 1;
        memcpy(cwd, doc->path, len); cwd[len] = 0;
    } else strcpy(cwd, ".");
    r = fc_process_run(binary, runargs, cwd, captured, sizeof captured,
                       10000, &out->run_exit, &tool_missing);
    strcpy(out->run_output, captured);
    if (r != FC_OK) return out->result = r;
    return out->result = out->run_exit ? FC_RUN_FAILED : FC_OK;
#endif
}

fc_result fc_build_run(fc_document *doc, const char *cc, const char *cxx, fc_execution *out) {
    return build_run_internal(doc, cc, cxx, out, 1);
}

fc_result fc_compile(fc_document *doc, const char *cc, const char *cxx, fc_execution *out) {
    return build_run_internal(doc, cc, cxx, out, 0);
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
    }
    return "Unknown result";
}
