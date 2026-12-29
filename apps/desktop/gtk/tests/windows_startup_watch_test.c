#include <glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

void holder_test_startup_step(const gchar *step);
void holder_test_startup_done(void);

/* Stalls a pretend startup and checks that the report says where the main thread was. */
int main(void) {
    gchar *path = NULL;
    gint file = g_file_open_tmp("holder-startup-XXXXXX", &path, NULL);
    if (file < 0) return 1;
    g_close(file, NULL);
    SetEnvironmentVariableA("HOLDER_TEST_STARTUP_LIMIT_MS", "200");
    if (freopen(path, "w", stderr) == NULL) return 2;

    holder_test_startup_step("a step that stalls");
    HANDLE never = CreateEventW(NULL, TRUE, FALSE, NULL);
    WaitForSingleObject(never, 1000);
    holder_test_startup_done();
    fflush(stderr);

    gchar *report = NULL;
    if (!g_file_get_contents(path, &report, NULL, NULL)) return 3;
    fputs(report, stdout);
    /* The last report's named list, not its plain addresses. */
    const gchar *names = g_strrstr(report, " (main)");
    gboolean passed = strstr(report, ": a step that stalls") != NULL && names != NULL &&
        strstr(names, "WaitForSingleObject") != NULL && strstr(names, "holder-windows-startup-watch-tests.exe") != NULL &&
        strstr(report, ": ready to run tests") != NULL;
    CloseHandle(never);
    g_free(report);
    g_free(path);
    return passed ? 0 : 4;
}
