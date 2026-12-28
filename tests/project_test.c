#define _DARWIN_C_SOURCE
#include "../src/project.h"
#include "../src/single_file.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void file_write(const char *path, const char *text) {
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite(text, 1, strlen(text), f) == strlen(text));
    assert(!fclose(f));
}
static int file_exists(const char *path) {
    struct stat st; return !stat(path, &st) && S_ISREG(st.st_mode);
}
static void expect(fc_result got, fc_result want, const char *where) {
    if (got != want) { fprintf(stderr, "%s: %s != %s\n", where, fc_result_name(got), fc_result_name(want)); exit(1); }
}

static void expect_file_contains(const char *path, const char *needle) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing file: %s\n", path); exit(1); }
    char buf[8192];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    if (!strstr(buf, needle)) { fprintf(stderr, "%s lacks: %s\n", path, needle); exit(1); }
}

/* Full flow for one project type: create -> build -> run. cmake may be absent
   on the machine; then only creation paths run and build/run are skipped. */
static void project_flow(const char *base, const char *name, fc_project_type type,
                         fc_language lang, int shared, const char *run_target,
                         const char *run_output_needle, int cmake_available) {
    fc_project_desc d;
    memset(&d, 0, sizeof d);
    snprintf(d.dir, sizeof d.dir, "%s", base);
    snprintf(d.name, sizeof d.name, "%s", name);
    d.type = type; d.language = lang; d.shared_lib = shared;

    char root[FC_PATH_CAP];
    snprintf(root, sizeof root, "%s/%s", base, name);
    assert(fc_project_name_valid(name) == FC_OK);
    expect(fc_project_is_valid(root) ? FC_OK : FC_INVALID, FC_INVALID, "empty dir is no project");

    char report[8192];
    expect(fc_project_create(&d, report, sizeof report), FC_OK, "create");
    assert(fc_project_is_valid(root));
    assert(strstr(report, "CMakeLists.txt"));
    char leaf[FC_PATH_CAP];
    if (type == FC_PROJECT_APP) {
        snprintf(leaf, sizeof leaf, "%s/src/main.%s", root, lang == FC_C ? "c" : "cpp");
        assert(file_exists(leaf));
        snprintf(leaf, sizeof leaf, "%s/.gitignore", root);
        expect_file_contains(leaf, "build/");
    } else {
        snprintf(leaf, sizeof leaf, "%s/include/%s/%s.%s", root, name, name, lang == FC_C ? "h" : "hpp");
        assert(file_exists(leaf));
        snprintf(leaf, sizeof leaf, "%s/src/%s.%s", root, name, lang == FC_C ? "c" : "cpp");
        assert(file_exists(leaf));
        snprintf(leaf, sizeof leaf, "%s/examples/usage.%s", root, lang == FC_C ? "c" : "cpp");
        assert(file_exists(leaf));
        snprintf(leaf, sizeof leaf, "%s/.gitignore", root);
        expect_file_contains(leaf, "build/");
    }
    snprintf(leaf, sizeof leaf, "%s/CMakeLists.txt", root);
    expect_file_contains(leaf, "cmake_minimum_required(VERSION 3.16)");
    {
        char project_line[128];
        snprintf(project_line, sizeof project_line, "project(%s %s)", name,
                 lang == FC_C ? "C" : "CXX");
        expect_file_contains(leaf, project_line);
    }
    if (type == FC_PROJECT_LIB) {
        char shared_line[128];
        snprintf(shared_line, sizeof shared_line, "add_library(%s %s", name,
                 shared ? "SHARED" : "STATIC");
        expect_file_contains(leaf, shared_line);
    }

    /* Duplicate creation must fail without touching the existing project. */
    expect(fc_project_create(&d, report, sizeof report), FC_CONFLICT, "duplicate create");
    assert(file_exists(leaf));

    /* Wizard helpers: target existence and file-list preview. */
    assert(fc_project_target_exists(base, name) == 1);
    assert(fc_project_target_exists(base, "fc-surely-unused-name") == 0);
    char preview[2048];
    expect(fc_project_preview(&d, preview, sizeof preview), FC_OK, "preview");
    assert(strstr(preview, "CMakeLists.txt"));
    assert(strstr(preview, ".gitignore"));
    if (type == FC_PROJECT_LIB) {
        assert(strstr(preview, "examples/usage."));
        assert(strstr(preview, "include/"));
    } else
        assert(strstr(preview, lang == FC_C ? "src/main.c" : "src/main.cpp"));
    fc_project_desc bad = d;
    snprintf(bad.name, sizeof bad.name, "1bad");
    expect(fc_project_preview(&bad, preview, sizeof preview), FC_INVALID, "preview bad name");

    if (!cmake_available) return;

    fc_project_execution *e = calloc(1, sizeof *e); assert(e);
    expect(fc_project_build(root, "cmake", NULL, "cc", "c++", NULL, NULL, e, 120000), FC_OK, "configure+build");
    assert(e->configure_exit == 0 && e->build_exit == 0);
    /* Incremental rebuild through the same call path. */
    expect(fc_project_build(root, "cmake", NULL, "cc", "c++", "make", NULL, e, 120000),
           FC_OK, "rebuild with CMAKE_MAKE_PROGRAM");
    /* App projects produce build/<name>; libraries do not (only <name>_example). */
    if (type == FC_PROJECT_APP)
        assert(fc_project_binary_exists(root, name) == 1);
    else {
        assert(fc_project_binary_exists(root, name) == 0);
        char example_target[FC_PROJECT_NAME_MAX + 16];
        snprintf(example_target, sizeof example_target, "%s_example", name);
        assert(fc_project_binary_exists(root, example_target) == 1);
    }
    expect(fc_project_run(root, run_target, NULL, e, 10000), FC_OK, "run");
    assert(e->run_exit == 0);
    if (!strstr(e->run_output, "5") && !strstr(e->run_output, "Hello")) {
        fprintf(stderr, "unexpected output: %s\n", e->run_output); exit(1);
    }
    if (run_output_needle) assert(strstr(e->run_output, run_output_needle));
    free(e);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *base = argv[1];

    /* Name validation. */
    assert(fc_project_name_valid("app") == FC_OK);
    assert(fc_project_name_valid("_x") == FC_OK);
    assert(fc_project_name_valid("a-b_9") == FC_OK);
    assert(fc_project_name_valid("") != FC_OK);
    assert(fc_project_name_valid(NULL) != FC_OK);
    assert(fc_project_name_valid("1abc") != FC_OK);
    assert(fc_project_name_valid("a b") != FC_OK);
    assert(fc_project_name_valid("a.b") != FC_OK);
    assert(fc_project_name_valid("项目") != FC_OK);
    assert(fc_project_name_valid("con") != FC_OK);
    assert(fc_project_name_valid("COM3") != FC_OK);
    assert(fc_project_name_valid("nul") != FC_OK);
    char long_name[FC_PROJECT_NAME_MAX + 2];
    memset(long_name, 'a', sizeof long_name - 1); long_name[sizeof long_name - 1] = 0;
    assert(fc_project_name_valid(long_name) != FC_OK);

    /* cmake presence decides whether build/run paths are testable. */
    int cmake_available = 0;
    {
        fc_project_execution probe; memset(&probe, 0, sizeof probe);
        fc_result r = fc_project_build(base, "fc-definitely-missing-cmake", NULL, NULL, NULL, NULL, NULL,
                                       &probe, 1000);
        expect(r, FC_CMAKE_MISSING, "missing cmake");
        char probe_dir[FC_PATH_CAP];
        snprintf(probe_dir, sizeof probe_dir, "%s/probe-cmake", base);
        mkdir(probe_dir, 0777);
        r = fc_project_build(probe_dir, "cmake", NULL, NULL, NULL, NULL, NULL, &probe, 1000);
        if (r == FC_OK || r == FC_COMPILE_FAILED || r == FC_TIMED_OUT) cmake_available = 1;
        else expect(r, FC_CMAKE_MISSING, "cmake probe");
        rmdir(probe_dir);
    }

    project_flow(base, "appc", FC_PROJECT_APP, FC_C, 0, "appc", "Hello, Fangcun!", cmake_available);
    project_flow(base, "appcpp", FC_PROJECT_APP, FC_CPP, 0, "appcpp", "Hello, Fangcun!", cmake_available);
    project_flow(base, "libc", FC_PROJECT_LIB, FC_C, 0, "libc_example", "5", cmake_available);
    project_flow(base, "libcpp", FC_PROJECT_LIB, FC_CPP, 1, "libcpp_example", "5", cmake_available);
    /* '-' in the name must not leak into generated identifiers. */
    project_flow(base, "my-lib", FC_PROJECT_LIB, FC_C, 1, "my-lib_example", "5", cmake_available);

    if (cmake_available) {
        /* Multi-config generators (Visual Studio, Ninja Multi-Config) place
           artifacts in build/<CONFIG>/; the binary probe must find them. */
        fc_project_desc mc;
        memset(&mc, 0, sizeof mc);
        snprintf(mc.dir, sizeof mc.dir, "%s", base);
        snprintf(mc.name, sizeof mc.name, "%s", "mcapp");
        mc.type = FC_PROJECT_APP; mc.language = FC_C;
        char mc_report[8192];
        expect(fc_project_create(&mc, mc_report, sizeof mc_report), FC_OK, "multi-config create");
        char mc_root[FC_PATH_CAP];
        snprintf(mc_root, sizeof mc_root, "%s/mcapp", base);
        fc_project_execution *e = calloc(1, sizeof *e); assert(e);
        expect(fc_project_build(mc_root, "cmake", "Ninja Multi-Config", "cc", "c++", NULL, NULL,
                                e, 120000),
               FC_OK, "multi-config build");
        assert(fc_project_binary_exists(mc_root, "mcapp"));
        char mcb[FC_PATH_CAP];
        expect(fc_project_binary(mc_root, "mcapp", mcb, sizeof mcb), FC_OK, "multi-config path");
        assert(strstr(mcb, "/build/Debug/") != NULL);
        expect(fc_project_run(mc_root, "mcapp", NULL, e, 10000), FC_OK, "multi-config run");
        assert(strstr(e->run_output, "Hello, Fangcun!"));
        free(e);

        /* fc_project_build_live kills the cmake child once *cancel is set,
           instead of waiting for the current step to finish. */
        {
            volatile int cancel_flag = 1;
            e = calloc(1, sizeof *e); assert(e);
            char appc_root[FC_PATH_CAP];
            snprintf(appc_root, sizeof appc_root, "%s/appc", base);
            expect(fc_project_build_live(appc_root, "cmake", NULL, "cc", "c++", NULL, NULL,
                                         e, 120000, &cancel_flag), FC_CANCELLED, "cancel build");
            assert(e->configure_exit == -1 && e->build_exit == -1);
            free(e);
        }
    }

    if (cmake_available) {
        /* A source error must fail the build, not silently succeed. */
        char src[FC_PATH_CAP], root[FC_PATH_CAP];
        snprintf(root, sizeof root, "%s/appc", base);
        snprintf(src, sizeof src, "%s/src/main.c", root);
        file_write(src, "int main( {\n");
        fc_project_execution *e = calloc(1, sizeof *e); assert(e);
        expect(fc_project_build(root, "cmake", NULL, "cc", "c++", NULL, NULL, e, 120000), FC_COMPILE_FAILED, "broken source");
        assert(e->configure_exit == 0 && e->build_exit != 0);
        /* Invalid run arguments are rejected before any process starts. */
        expect(fc_project_run(root, "bad name", NULL, e, 1000), FC_INVALID, "bad run name");
        expect(fc_project_run(root, "../evil", NULL, e, 1000), FC_INVALID, "path as run name");
        free(e);
        /* 0061: extra compile flags must reach the compiler via CMake cache vars. */
        e = calloc(1, sizeof *e); assert(e);
        fc_build_config cfg;
        memset(&cfg, 0, sizeof cfg);
        cfg.extra_cflags = "-definitely-not-a-real-flag";
        expect(fc_project_build(root, "cmake", NULL, "cc", "c++", NULL, &cfg, e, 120000),
               FC_COMPILE_FAILED, "extra flags reach cmake build");
        cfg.extra_cflags = NULL;
        free(e);
    }

    /* Existing non-IDE layout inside spaces + non-ASCII path components. */
    {
        char parent[FC_PATH_CAP], root[FC_PATH_CAP];
        snprintf(parent, sizeof parent, "%s/空 格", base);
        assert(!mkdir(parent, 0777) || errno == EEXIST);
        snprintf(root, sizeof root, "%s/项目 a", parent);
        assert(!mkdir(root, 0777) || errno == EEXIST);
        char list[FC_PATH_CAP];
        snprintf(list, sizeof list, "%s/CMakeLists.txt", root);
        file_write(list, "cmake_minimum_required(VERSION 3.16)\n"
                         "project(custom C)\n\n"
                         "add_executable(custom code/x.c)\n");
        char code_dir[FC_PATH_CAP];
        snprintf(code_dir, sizeof code_dir, "%s/code", root);
        assert(!mkdir(code_dir, 0777) || errno == EEXIST);
        char source[FC_PATH_CAP];
        snprintf(source, sizeof source, "%s/x.c", code_dir);
        file_write(source, "#include <stdio.h>\nint main(void) { puts(\"custom layout\"); return 0; }\n");
        assert(fc_project_is_valid(root));
        if (cmake_available) {
            fc_project_execution *e = calloc(1, sizeof *e); assert(e);
            expect(fc_project_build(root, "cmake", NULL, "cc", NULL, NULL, NULL, e, 120000), FC_OK, "custom layout build");
            assert(fc_project_binary_exists(root, "custom"));
            expect(fc_project_run(root, "custom", NULL, e, 10000), FC_OK, "custom layout run");
            assert(strstr(e->run_output, "custom layout"));
            /* A wizard-created project also works inside the same parent. */
            fc_project_desc d;
            memset(&d, 0, sizeof d);
            snprintf(d.dir, sizeof d.dir, "%s", parent);
            snprintf(d.name, sizeof d.name, "spaceapp");
            d.type = FC_PROJECT_APP; d.language = FC_C;
            char report[8192];
            expect(fc_project_create(&d, report, sizeof report), FC_OK, "create in space path");
            char sroot[FC_PATH_CAP];
            snprintf(sroot, sizeof sroot, "%s/spaceapp", parent);
            expect(fc_project_build(sroot, "cmake", NULL, "cc", "c++", NULL, NULL, e, 120000), FC_OK, "space path build");
            expect(fc_project_run(sroot, "spaceapp", NULL, e, 10000), FC_OK, "space path run");
            assert(strstr(e->run_output, "Hello, Fangcun!"));
            free(e);
        }
        /* Directory names that are not valid identifiers: detection works,
           the wizard's target check stays strict. */
        assert(fc_project_is_valid(root));
        assert(fc_project_name_valid("项目 a") != FC_OK);
    }

    printf(cmake_available
        ? "PASS: project create/build/run app+lib C/C++, rebuild, conflicts, bad names, cmake-missing, broken source\n"
        : "PASS (no cmake): project create conflicts and bad names; build/run paths skipped\n");
    return 0;
}
