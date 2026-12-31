#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#endif
#include "project.h"
#include "process.h"
#include "path_utils.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>
#else
#include <windows.h>
#include <direct.h>
#include <wchar.h>
#endif

static const char *const reserved_names[] = {
    "CON", "PRN", "AUX", "NUL",
    "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
    "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
    NULL
};

fc_result fc_project_name_valid(const char *name) {
    if (!name || !*name || strlen(name) >= FC_PROJECT_NAME_MAX) return FC_INVALID;
    if (!isalpha((unsigned char)name[0]) && name[0] != '_') return FC_INVALID;
    for (const char *p = name + 1; *p; ++p)
        if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-') return FC_INVALID;
    char upper[FC_PROJECT_NAME_MAX];
    for (size_t i = 0; name[i]; ++i) upper[i] = (char)toupper((unsigned char)name[i]);
    upper[strlen(name)] = 0;
    for (const char *const *r = reserved_names; *r; ++r)
        if (!strcmp(upper, *r)) return FC_INVALID;
    return FC_OK;
}

int fc_project_is_valid(const char *dir) {
    if (!dir || !*dir || strlen(dir) >= FC_PATH_CAP - 32) return 0;
    char path[FC_PATH_CAP];
    size_t dlen = strlen(dir);
    char sep[2] = { fc_path_sep(), 0 };
    if (dlen && (dir[dlen - 1] == '/' || dir[dlen - 1] == '\\')) sep[0] = 0;
    int n = snprintf(path, sizeof path, "%s%s%s", dir, sep, "CMakeLists.txt");
    if (n <= 0 || (size_t)n >= sizeof path) return 0;
#ifdef _WIN32
    wchar_t *w = fc_wide(path);
    if (!w) return 0;
    DWORD attr = GetFileAttributesW(w);
    free(w);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode);
#endif
}

static int join_path(char *out, size_t cap, const char *base, const char *leaf) {
    if (!base || !leaf || !*base || !*leaf) return 0;
    size_t blen = strlen(base);
    char sep[2] = { fc_path_sep(), 0 };
    if (blen && (base[blen - 1] == '/' || base[blen - 1] == '\\')) sep[0] = 0;
    int n = snprintf(out, cap, "%s%s%s", base, sep, leaf);
    return n > 0 && (size_t)n < cap;
}

static int path_exists(const char *path) {
#ifdef _WIN32
    wchar_t *w = fc_wide(path);
    if (!w) return 0;
    DWORD attr = GetFileAttributesW(w);
    free(w);
    return attr != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return !stat(path, &st);
#endif
}

/* mkdir -p: creates every missing path component. */
static int make_dir(const char *path) {
    char copy[FC_PATH_CAP];
    size_t n = strlen(path);
    if (!n || n >= sizeof copy) return 0;
    memcpy(copy, path, n + 1);
    for (char *p = copy + (copy[0] == '/' || copy[0] == '\\' ? 1 : 0); ; ++p) {
        if (*p && *p != '/' && *p != '\\') continue;
        char sep = *p;
        *p = 0;
        if (*copy && !(copy[1] == ':' && !copy[2])) {
#ifdef _WIN32
            wchar_t *w = fc_wide(copy);
            if (!w) return 0;
            int ok = _wmkdir(w) == 0 || errno == EEXIST;
            free(w);
            if (!ok) return 0;
#else
            if (mkdir(copy, 0777) != 0 && errno != EEXIST) return 0;
#endif
        }
        if (!sep) break;
        *p = '/';
    }
    return 1;
}

/* Appends "path\n" to report. Returns 0 on truncation (kept silent: the report
   is informational; the leading part stays the most useful). */
static int report_file(char *report, size_t cap, const char *path) {
    size_t used = strlen(report);
    int n = snprintf(report + used, cap - used, "%s\n", path);
    return n > 0 && (size_t)n < cap - used;
}

/* Exclusive write: fails if the file already exists. */
static fc_result write_new_file(const char *path, const char *text) {
#ifdef _WIN32
    wchar_t *w = fc_wide(path);
    if (!w) return FC_INVALID;
    HANDLE h = CreateFileW(w, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        return e == ERROR_FILE_EXISTS || e == ERROR_ALREADY_EXISTS ? FC_CONFLICT : FC_IO;
    }
    DWORD wrote = 0;
    size_t n = strlen(text);
    BOOL ok = n ? WriteFile(h, text, (DWORD)n, &wrote, NULL) && wrote == (DWORD)n : TRUE;
    CloseHandle(h);
    return ok ? FC_OK : FC_IO;
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) return errno == EEXIST ? FC_CONFLICT : FC_IO;
    size_t done = 0, n = strlen(text);
    while (done < n) {
        ssize_t w = write(fd, text + done, n - done);
        if (w <= 0) { close(fd); return FC_IO; }
        done += (size_t)w;
    }
    return close(fd) ? FC_IO : FC_OK;
#endif
}

static const char *app_main_source(fc_language lang) {
    return lang == FC_C
        ? "#include <stdio.h>\n\nint main(void) {\n    printf(\"Hello, Fangcun!\\n\");\n    return 0;\n}\n"
        : "#include <iostream>\n\nint main() {\n    std::cout << \"Hello, Fangcun!\\n\";\n    return 0;\n}\n";
}

/* Leaf paths in creation order. Shared by the wizard preview and the writers
   so the two can never drift apart. Returns the file count. */
#define FC_PROJECT_MAX_FILES 6
static int project_leaves(const fc_project_desc *d, char leaves[FC_PROJECT_MAX_FILES][256]) {
    if (d->type == FC_PROJECT_APP) {
        snprintf(leaves[0], 256, "CMakeLists.txt");
        snprintf(leaves[1], 256, d->language == FC_C ? "src/main.c" : "src/main.cpp");
        snprintf(leaves[2], 256, ".gitignore");
        return 3;
    }
    const char *h_ext = d->language == FC_C ? ".h" : ".hpp";
    const char *c_ext = d->language == FC_C ? ".c" : ".cpp";
    snprintf(leaves[0], 256, "CMakeLists.txt");
    snprintf(leaves[1], 256, "include/%s/%s%s", d->name, d->name, h_ext);
    snprintf(leaves[2], 256, "src/%s%s", d->name, c_ext);
    snprintf(leaves[3], 256, "examples/usage%s", c_ext);
    snprintf(leaves[4], 256, ".gitignore");
    return 5;
}

/* Writes every file under d->dir, creating intermediate directories. Bodies
   must match the leaves one-to-one. Reports each path as it is written. */
static fc_result write_files(const fc_project_desc *d, const char leaves[][256],
                             const char *const *bodies, int count,
                             char *report, size_t cap) {
    for (int i = 0; i < count; ++i) {
        char path[FC_PATH_CAP];
        if (!join_path(path, sizeof path, d->dir, leaves[i])) return FC_TOO_LARGE;
        const char *slash = strrchr(leaves[i], '/');
        if (slash) {
            size_t len = (size_t)(slash - leaves[i]);
            char dir_part[FC_PATH_CAP];
            if (len >= sizeof dir_part) return FC_TOO_LARGE;
            memcpy(dir_part, leaves[i], len); dir_part[len] = 0;
            char full_dir[FC_PATH_CAP];
            if (!join_path(full_dir, sizeof full_dir, d->dir, dir_part)) return FC_TOO_LARGE;
            if (!make_dir(full_dir)) return FC_IO;
        }
        fc_result r = write_new_file(path, bodies[i]);
        if (r != FC_OK) return r;
        report_file(report, cap, path);
    }
    return FC_OK;
}

static void app_cmake_text(const fc_project_desc *d, char *buf, size_t cap) {
    snprintf(buf, cap,
             "cmake_minimum_required(VERSION 3.16)\n"
             "project(%s %s)\n\n"
             "set(CMAKE_%s_STANDARD %s)\n"
             "set(CMAKE_%s_STANDARD_REQUIRED ON)\n\n"
             "add_executable(%s src/%s)\n",
             d->name, d->language == FC_C ? "C" : "CXX",
             d->language == FC_C ? "C" : "CXX", d->language == FC_C ? "11" : "17",
             d->language == FC_C ? "C" : "CXX",
             d->name, d->language == FC_C ? "main.c" : "main.cpp");
}

static fc_result write_app_project(const fc_project_desc *d, char *report, size_t cap) {
    char leaves[FC_PROJECT_MAX_FILES][256];
    int count = project_leaves(d, leaves);
    char cmake[8192];
    app_cmake_text(d, cmake, sizeof cmake);
    const char *bodies[FC_PROJECT_MAX_FILES] = { cmake, app_main_source(d->language), "build/\n.fangcun/\n" };
    return write_files(d, leaves, bodies, count, report, cap);
}

static fc_result write_lib_project(const fc_project_desc *d, char *report, size_t cap) {
    /* The project name may contain '-', which is not valid inside a C
       identifier; derive identifier and macro spellings from it. */
    char ident[FC_PROJECT_NAME_MAX];
    for (size_t i = 0; d->name[i]; ++i) ident[i] = d->name[i] == '-' ? '_' : d->name[i];
    ident[strlen(d->name)] = 0;
    char macro[FC_PROJECT_NAME_MAX];
    for (size_t i = 0; ident[i]; ++i) macro[i] = (char)toupper((unsigned char)ident[i]);
    macro[strlen(ident)] = 0;

    const char *c_ext = d->language == FC_C ? ".c" : ".cpp";
    char include_stmt[256];
    snprintf(include_stmt, sizeof include_stmt, d->language == FC_C ? "%s/%s.h" : "%s/%s.hpp",
             d->name, d->name);

    /* Shared libraries need dllexport/dllimport on Windows; static ones must
       not declare dllimport at all or the import library is searched in vain. */
    char api_block[512];
    if (d->shared_lib)
        snprintf(api_block, sizeof api_block,
                 "#ifdef _WIN32\n#ifdef %s_EXPORTS\n#define %s_API __declspec(dllexport)\n"
                 "#else\n#define %s_API __declspec(dllimport)\n#endif\n#else\n#define %s_API\n#endif\n\n",
                 macro, macro, macro, macro);
    else
        snprintf(api_block, sizeof api_block, "#define %s_API\n\n", macro);

    char header_text[2048], impl_text[2048], example_text[2048];
    if (d->language == FC_C) {
        snprintf(header_text, sizeof header_text,
                 "#ifndef %s_H\n#define %s_H\n\n%s#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n%s_API int %s_add(int a, int b);\n\n#ifdef __cplusplus\n}\n#endif\n\n#endif\n",
                 macro, macro, api_block, macro, ident);
        snprintf(impl_text, sizeof impl_text,
                 "#include \"%s\"\n\nint %s_add(int a, int b) {\n    return a + b;\n}\n",
                 include_stmt, ident);
        snprintf(example_text, sizeof example_text,
                 "#include \"%s\"\n#include <stdio.h>\n\nint main(void) {\n    printf(\"%%d\\n\", %s_add(2, 3));\n    return 0;\n}\n",
                 include_stmt, ident);
    } else {
        snprintf(header_text, sizeof header_text,
                 "#ifndef %s_HPP\n#define %s_HPP\n\n%snamespace %s {\n%s_API int add(int a, int b);\n}\n\n#endif\n",
                 macro, macro, api_block, ident, macro);
        snprintf(impl_text, sizeof impl_text,
                 "#include \"%s\"\n\nnamespace %s {\nint add(int a, int b) { return a + b; }\n}\n",
                 include_stmt, ident);
        snprintf(example_text, sizeof example_text,
                 "#include \"%s\"\n#include <cstdio>\n\nint main() {\n    std::printf(\"%%d\\n\", %s::add(2, 3));\n    return 0;\n}\n",
                 include_stmt, ident);
    }

    char cmake[8192], exports_block[256];
    exports_block[0] = 0;
    if (d->shared_lib)
        snprintf(exports_block, sizeof exports_block,
                 "\nif(WIN32)\n  target_compile_definitions(%s PRIVATE %s_EXPORTS)\nendif()\n",
                 d->name, macro);
    snprintf(cmake, sizeof cmake,
             "cmake_minimum_required(VERSION 3.16)\n"
             "project(%s %s)\n\n"
             "set(CMAKE_%s_STANDARD %s)\n"
             "set(CMAKE_%s_STANDARD_REQUIRED ON)\n\n"
             "add_library(%s %s src/%s%s)\n"
             "target_include_directories(%s PUBLIC include)%s\n\n"
             "add_executable(%s_example examples/usage%s)\n"
             "target_link_libraries(%s_example PRIVATE %s)\n",
             d->name, d->language == FC_C ? "C" : "CXX",
             d->language == FC_C ? "C" : "CXX", d->language == FC_C ? "11" : "17",
             d->language == FC_C ? "C" : "CXX",
             d->name, d->shared_lib ? "SHARED" : "STATIC", d->name, c_ext,
             d->name, exports_block,
             d->name, c_ext,
             d->name, d->name);

    char leaves[FC_PROJECT_MAX_FILES][256];
    int count = project_leaves(d, leaves);
    const char *bodies[FC_PROJECT_MAX_FILES] =
        { cmake, header_text, impl_text, example_text, "build/\n.fangcun/\n" };
    return write_files(d, leaves, bodies, count, report, cap);
}

fc_result fc_project_create(const fc_project_desc *desc, char *report, size_t report_cap) {
    if (!desc || !report) return FC_INVALID;
    if (fc_project_name_valid(desc->name) != FC_OK) return FC_INVALID;
    if (desc->language != FC_C && desc->language != FC_CPP) return FC_INVALID;
    if (desc->type != FC_PROJECT_APP && desc->type != FC_PROJECT_LIB) return FC_INVALID;
    report[0] = 0;

    char root[FC_PATH_CAP];
    if (!join_path(root, sizeof root, desc->dir, desc->name)) return FC_TOO_LARGE;
    /* The project directory itself must not exist: creating it exclusively
       rejects occupied targets and (per the confirmed design) empty ones too. */
#ifdef _WIN32
    {
        wchar_t *w = fc_wide(root);
        if (!w) return FC_INVALID;
        BOOL ok = CreateDirectoryW(w, NULL);
        free(w);
        if (!ok) return GetLastError() == ERROR_ALREADY_EXISTS ? FC_CONFLICT : FC_IO;
    }
#else
    if (mkdir(root, 0777)) return errno == EEXIST ? FC_CONFLICT : FC_IO;
#endif

    fc_project_desc inside = *desc;
    snprintf(inside.dir, sizeof inside.dir, "%s", root);
    fc_result r = desc->type == FC_PROJECT_APP
        ? write_app_project(&inside, report, report_cap)
        : write_lib_project(&inside, report, report_cap);
    if (r != FC_OK) return r;
    report_file(report, report_cap, root);
    return FC_OK;
}

int fc_project_target_exists(const char *dir, const char *name) {
    if (!dir || !*dir || fc_project_name_valid(name) != FC_OK) return 0;
    char path[FC_PATH_CAP];
    return join_path(path, sizeof path, dir, name) && path_exists(path);
}

/* Multi-config generators (Visual Studio, Ninja Multi-Config) place artifacts
   in build/<CONFIG>/ subdirectories; single-config generators place them in
   build/ directly. Probes the root first, then the standard configuration
   names, and reports the first existing binary. */
static int probe_project_binary(const char *dir, const char *name, char *out, size_t cap) {
    static const char *const config_dirs[] = { "", "Debug", "Release", "RelWithDebInfo",
                                               "MinSizeRel", NULL };
    char build_dir[FC_PATH_CAP], sub[FC_PATH_CAP], path[FC_PATH_CAP];
    if (!dir || !*dir || !name || !*name) return 0;
    if (!join_path(build_dir, sizeof build_dir, dir, "build")) return 0;
    for (int i = 0; config_dirs[i]; ++i) {
        const char *base = build_dir;
        if (config_dirs[i][0] && !join_path(sub, sizeof sub, build_dir, config_dirs[i])) continue;
        if (config_dirs[i][0]) base = sub;
        char exe_leaf[FC_PROJECT_NAME_MAX + 8];
#ifdef _WIN32
        snprintf(exe_leaf, sizeof exe_leaf, "%s.exe", name);
#else
        snprintf(exe_leaf, sizeof exe_leaf, "%s", name);
#endif
        if (!join_path(path, sizeof path, base, exe_leaf)) continue;
        if (!path_exists(path)) continue;
        if ((size_t)strlen(path) >= cap) return 0;
        snprintf(out, cap, "%s", path);
        return 1;
    }
    return 0;
}

int fc_project_binary_exists(const char *dir, const char *name) {
    if (!dir || !*dir || fc_project_name_valid(name) != FC_OK) return 0;
    char path[FC_PATH_CAP];
    return probe_project_binary(dir, name, path, sizeof path);
}

fc_result fc_project_preview(const fc_project_desc *desc, char *preview, size_t cap) {
    if (!desc || !preview || cap < 2) return FC_INVALID;
    if (fc_project_name_valid(desc->name) != FC_OK) return FC_INVALID;
    if (desc->language != FC_C && desc->language != FC_CPP) return FC_INVALID;
    if (desc->type != FC_PROJECT_APP && desc->type != FC_PROJECT_LIB) return FC_INVALID;
    char leaves[FC_PROJECT_MAX_FILES][256];
    int count = project_leaves(desc, leaves);
    size_t used = 0;
    preview[0] = 0;
    for (int i = 0; i < count; ++i) {
        int n = snprintf(preview + used, cap - used, "%s%s",
                         leaves[i], i + 1 < count ? "\n" : "");
        if (n < 0 || (size_t)n >= cap - used) return FC_TOO_LARGE;
        used += (size_t)n;
    }
    return FC_OK;
}

fc_result fc_project_build(const char *dir, const char *cmake, const char *generator,
                           const char *cc, const char *cxx, const char *make,
                           const fc_build_config *cfg,
                           fc_project_execution *out, int timeout_ms) {
    return fc_project_build_live(dir, cmake, generator, cc, cxx, make, cfg, out, timeout_ms, NULL);
}

fc_result fc_project_build_live(const char *dir, const char *cmake, const char *generator,
                                const char *cc, const char *cxx, const char *make,
                                const fc_build_config *cfg,
                                fc_project_execution *out, int timeout_ms,
                                const volatile int *cancel) {
    memset(out, 0, sizeof *out);
    out->configure_exit = out->build_exit = out->run_exit = -1;
    out->debug = cfg && cfg->debug;
    if (!dir || !*dir || strlen(dir) >= FC_PATH_CAP - 32) return FC_INVALID;
    if (!cmake || !*cmake) return FC_INVALID;
    /* 0116（批次 C1）：引号 flags／链接库显式拒绝（旧代码整条静默跳过，
       CMake 端假成功）。文案写进 configure 输出，构建面板可见。 */
    const char *qmsg = fc_flag_quote_check(cfg);
    if (qmsg) {
        snprintf(out->output, sizeof out->output, "%s\n", qmsg);
        out->result = FC_INVALID;
        return FC_INVALID;
    }

    char build_dir[FC_PATH_CAP];
    if (!join_path(build_dir, sizeof build_dir, dir, "build")) return FC_TOO_LARGE;
    if (!make_dir(build_dir)) return FC_IO;

    /* argv arrays are built NUL-terminated for fc_process_run; paths with
       spaces are fine since arguments never go through a shell. */
    char *configure_argv[20]; int argc = 0;
    configure_argv[argc++] = (char *)cmake;
    configure_argv[argc++] = (char *)"-S"; configure_argv[argc++] = (char *)dir;
    configure_argv[argc++] = (char *)"-B"; configure_argv[argc++] = build_dir;
    char cc_flag[FC_PATH_CAP + 32], cxx_flag[FC_PATH_CAP + 32];
    if (cc && *cc) {
        snprintf(cc_flag, sizeof cc_flag, "-DCMAKE_C_COMPILER=%s", cc);
        configure_argv[argc++] = cc_flag;
    }
    if (cxx && *cxx) {
        snprintf(cxx_flag, sizeof cxx_flag, "-DCMAKE_CXX_COMPILER=%s", cxx);
        configure_argv[argc++] = cxx_flag;
    }
    /* User flags reach CMake as cache variables. 引号条目已在入口整体拒绝
       （0116 批次 C1），这里不再逐条排查。 */
    char cflags_flag[FC_RUN_FLAGS_CAP + 64], cxxflags_flag[FC_RUN_FLAGS_CAP + 64];
    char ldflags_flag[FC_RUN_FLAGS_CAP + 64];
    if (cfg && cfg->extra_cflags && *cfg->extra_cflags) {
        snprintf(cflags_flag, sizeof cflags_flag, "-DCMAKE_C_FLAGS=\"%s\"", cfg->extra_cflags);
        configure_argv[argc++] = cflags_flag;
    }
    if (cfg && cfg->extra_cxxflags && *cfg->extra_cxxflags) {
        snprintf(cxxflags_flag, sizeof cxxflags_flag, "-DCMAKE_CXX_FLAGS=\"%s\"", cfg->extra_cxxflags);
        configure_argv[argc++] = cxxflags_flag;
    }
    if (cfg && cfg->link_libs && *cfg->link_libs) {
        snprintf(ldflags_flag, sizeof ldflags_flag, "-DCMAKE_EXE_LINKER_FLAGS=\"%s\"", cfg->link_libs);
        configure_argv[argc++] = ldflags_flag;
    }
    /* 构建档下发（0005 §10.4）：每次 configure 都显式传 CMAKE_BUILD_TYPE，
       默认档传空值以清掉 CMakeCache 里上一次 IDE configure 的残留——
       漏传会假象"切回默认档仍然 -g"。调试档覆写式给 FLAGS_DEBUG 自带
       -g（替代 CMake 默认值），-O0 按用户 flags 是否已含 -O 决定。 */
    char buildtype_flag[36];
    char cdbg_flag[64], cxxdbg_flag[64];
    if (cfg && cfg->debug) {
        snprintf(buildtype_flag, sizeof buildtype_flag, "-DCMAKE_BUILD_TYPE=Debug");
        snprintf(cdbg_flag, sizeof cdbg_flag, "-DCMAKE_C_FLAGS_DEBUG=\"-g%s\"",
                 fc_flags_have_opt(cfg->extra_cflags) ? "" : " -O0");
        snprintf(cxxdbg_flag, sizeof cxxdbg_flag, "-DCMAKE_CXX_FLAGS_DEBUG=\"-g%s\"",
                 fc_flags_have_opt(cfg->extra_cxxflags) ? "" : " -O0");
        configure_argv[argc++] = buildtype_flag;
        configure_argv[argc++] = cdbg_flag;
        configure_argv[argc++] = cxxdbg_flag;
    } else {
        snprintf(buildtype_flag, sizeof buildtype_flag, "-DCMAKE_BUILD_TYPE=");
        configure_argv[argc++] = buildtype_flag;
    }
    const char *effective_generator = generator && *generator ? generator :
#ifdef _WIN32
        "MinGW Makefiles";
#else
        "Unix Makefiles";
#endif
    /* A detected make beside an off-PATH toolchain keeps configure working;
       Makefiles 与 Ninja 生成器都消费 CMAKE_MAKE_PROGRAM（0005 R3：kit 的
       ninja 同理由调用方作为 make 槽传入）。 */
    char make_flag[FC_PATH_CAP + 32];
    if (make && *make && (strstr(effective_generator, "Makefiles") ||
                          strstr(effective_generator, "Ninja"))) {
        snprintf(make_flag, sizeof make_flag, "-DCMAKE_MAKE_PROGRAM=%s", make);
        configure_argv[argc++] = make_flag;
    }
    configure_argv[argc++] = (char *)"-G";
    configure_argv[argc++] = (char *)effective_generator;
    configure_argv[argc] = NULL;

    int tool_missing = 0;
    fc_result r = fc_process_run_live(cmake, configure_argv, NULL, NULL, out->output, sizeof out->output,
                                      timeout_ms, &out->configure_exit, &tool_missing, cancel, NULL, NULL);
    if (r != FC_OK) return r;
    if (tool_missing) return FC_CMAKE_MISSING;
    if (out->configure_exit) return FC_COMPILE_FAILED;

    char *build_argv[8]; int bargc = 0;
    char build_flag[16];
    snprintf(build_flag, sizeof build_flag, "--build");
    build_argv[bargc++] = (char *)cmake;
    build_argv[bargc++] = build_flag;
    build_argv[bargc++] = build_dir;
    build_argv[bargc++] = (char *)"-j";
    build_argv[bargc] = NULL;
    size_t used = strlen(out->output);
    if (used < sizeof out->output - 1) {
        fc_result rb = fc_process_run_live(cmake, build_argv, NULL, NULL, out->output + used,
                                           sizeof out->output - used, timeout_ms, &out->build_exit,
                                           &tool_missing, cancel, NULL, NULL);
        if (rb != FC_OK) return rb;
        if (tool_missing) return FC_CMAKE_MISSING;
    }
    if (out->build_exit) return FC_COMPILE_FAILED;
    return FC_OK;
}

/* Copies s into buf and splits on whitespace; out[i] point into buf. */
static int split_run_args(char *buf, const char *s, char **out, int cap) {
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

fc_result fc_project_binary(const char *dir, const char *name, char *out, size_t cap) {
    char path[FC_PATH_CAP];
    if (!dir || !*dir || !name || !*name) return FC_INVALID;
    if (probe_project_binary(dir, name, path, sizeof path)) {
        if ((size_t)strlen(path) >= cap) return FC_TOO_LARGE;
        snprintf(out, cap, "%s", path);
        return FC_OK;
    }
    /* Nothing built yet: compose the conventional single-config path. */
    char build_dir[FC_PATH_CAP];
    if (!join_path(build_dir, sizeof build_dir, dir, "build")) return FC_TOO_LARGE;
    char exe_leaf[FC_PROJECT_NAME_MAX + 8];
#ifdef _WIN32
    snprintf(exe_leaf, sizeof exe_leaf, "%s.exe", name);
#else
    snprintf(exe_leaf, sizeof exe_leaf, "%s", name);
#endif
    if (!join_path(out, cap, build_dir, exe_leaf)) return FC_TOO_LARGE;
    return FC_OK;
}

fc_result fc_project_run(const char *dir, const char *name, const fc_build_config *cfg,
                         fc_project_execution *out, int timeout_ms) {
    out->run_exit = -1;
    if (!dir || !*dir || !name || !*name) return FC_INVALID;
    if (fc_project_name_valid(name) != FC_OK) return FC_INVALID;
    char exe[FC_PATH_CAP];
    if (fc_project_binary(dir, name, exe, sizeof exe) != FC_OK) return FC_INVALID;
    char args_buf[FC_RUN_FLAGS_CAP];
    char *tokens[64];
    int nargs = split_run_args(args_buf, cfg ? cfg->run_args : NULL, tokens, 64);
    char *run_argv[66];
    run_argv[0] = exe;
    for (int i = 0; i < nargs; i++) run_argv[1 + i] = tokens[i];
    run_argv[1 + nargs] = NULL;
    const char *run_cwd = (cfg && cfg->run_cwd && *cfg->run_cwd) ? cfg->run_cwd : dir;
    int tool_missing = 0;
    fc_result r = fc_process_run(exe, run_argv, (char *)run_cwd, cfg ? cfg->run_env : NULL,
                                out->run_output, sizeof out->run_output, timeout_ms,
                                &out->run_exit, &tool_missing);
    if (r != FC_OK) return r;
    if (tool_missing) return FC_IO; /* built binary vanished: not a tool config issue */
    return out->run_exit ? FC_RUN_FAILED : FC_OK;
}
