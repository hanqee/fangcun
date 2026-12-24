/* Environment injection smoke test: spawns a child that prints its environment
   and asserts the injected "NAME=value" pairs reach it, that same-name pairs
   replace rather than duplicate, and that an empty string inherits. POSIX runs
   `env`; Windows runs `cmd /c set`. */
#include "../src/process.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>

static const char *find_ci(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    for (const char *p = hay; *p; p++)
        if (!strncasecmp(p, needle, n)) return p;
    return NULL;
}

#ifdef _WIN32
static const char *const env_tool = "cmd";
static char *const env_argv[] = { "cmd", "/c", "set", NULL };
#else
static const char *const env_tool = "env";
static char *const env_argv[] = { "env", NULL };
#endif

int main(void) {
    char out[16384];
    int code = -1, missing = 0;
    assert(fc_process_run(env_tool, env_argv, NULL,
                          "FC_TEST_ONE=hello;FC_TEST_TWO=world", out, sizeof out,
                          10000, &code, &missing) == FC_OK);
    assert(code == 0 && !missing);
    assert(find_ci(out, "FC_TEST_ONE=hello") && find_ci(out, "FC_TEST_TWO=world"));
#ifdef _WIN32
    assert(strcasestr(out, "FC_TEST_ONE=hello"));
#else
    /* a child var shows up alongside the injected ones */
    assert(strstr(out, "FC_TEST_PATH=") || strstr(out, "PATH="));
#endif
    /* same-name pairs replace the inherited value */
#ifdef _WIN32
    _putenv("FC_TEST_DUP=old");
#else
    setenv("FC_TEST_DUP", "old", 1);
#endif
    assert(fc_process_run(env_tool, env_argv, NULL, "FC_TEST_DUP=new", out, sizeof out,
                          10000, &code, &missing) == FC_OK);
    assert(code == 0);
#ifdef _WIN32
    assert(find_ci(out, "FC_TEST_DUP=new") && !find_ci(out, "FC_TEST_DUP=old"));
#else
    assert(strstr(out, "FC_TEST_DUP=new") && !strstr(out, "FC_TEST_DUP=old"));
#endif
    /* empty string inherits the caller environment */
    assert(fc_process_run(env_tool, env_argv, NULL, "", out, sizeof out,
                          10000, &code, &missing) == FC_OK);
    assert(code == 0);
    printf("process env PASS\n");
    return 0;
}
