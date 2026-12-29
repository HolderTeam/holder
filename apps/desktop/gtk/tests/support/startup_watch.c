/* Records how long each step of a GTK test's startup takes. On Windows, if startup has not finished
 * after 15 seconds, and again after 25, it also writes what every thread is doing to stderr. Meson
 * stops the test at 30 seconds and prints that output. See issue 438. */
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void holder_test_startup_step(const gchar *step);
void holder_test_startup_done(void);

#ifdef G_OS_WIN32
/* windows.h has to come before these. */
#include <windows.h>

#include <dbghelp.h>
#include <psapi.h>
#include <tlhelp32.h>

#define MAX_THREADS 64
#define MAX_FRAMES 48

typedef struct {
    DWORD id;
    guint count;
    DWORD64 frames[MAX_FRAMES];
} ThreadStack;

static HANDLE finished;
static HANDLE watcher;
static DWORD main_thread;
static ULONGLONG process_started;
static ThreadStack stacks[MAX_THREADS];

static ULONGLONG file_time_ms(FILETIME time) {
    return (((ULONGLONG)time.dwHighDateTime << 32) | time.dwLowDateTime) / 10000;
}

static ULONGLONG elapsed_ms(void) {
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return file_time_ms(now) - process_started;
}

/* The thread is stopped here and may hold the heap or stdio lock, so allocate and print nothing.
 * RtlLookupFunctionEntry can itself need a lock that Windows holds while it loads a library. If the
 * thread was stopped holding that, neither thread continues, and Meson's limit ends the test. That
 * is rare, and only possible once startup is already slow. */
static void read_stack(HANDLE thread, ThreadStack *stack) {
    CONTEXT context = { .ContextFlags = CONTEXT_FULL };
    if (!GetThreadContext(thread, &context)) return;
#ifdef __x86_64__
    while (stack->count < MAX_FRAMES && context.Rip != 0) {
        stack->frames[stack->count++] = context.Rip;
        DWORD64 image_base = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image_base, NULL);
        if (function == NULL) {
            /* A function that keeps no stack frame: its return address is on top of the stack. */
            SIZE_T read = 0;
            DWORD64 caller = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)context.Rsp, &caller, sizeof caller, &read)) return;
            context.Rip = caller;
            context.Rsp += sizeof caller;
        } else {
            PVOID handler_data = NULL;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context,
                             &handler_data, &frame, NULL);
        }
    }
#endif
}

static guint read_all_stacks(void) {
    guint count = 0;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 entry = { .dwSize = sizeof entry };
    for (BOOL more = Thread32First(snapshot, &entry); more && count < MAX_THREADS;
         more = Thread32Next(snapshot, &entry)) {
        if (entry.th32OwnerProcessID != GetCurrentProcessId() || entry.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, entry.th32ThreadID);
        if (thread == NULL) continue;
        ThreadStack *stack = &stacks[count++];
        stack->id = entry.th32ThreadID;
        stack->count = 0;
        if (SuspendThread(thread) != (DWORD)-1) {
            read_stack(thread, stack);
            ResumeThread(thread);
        }
        CloseHandle(thread);
    }
    CloseHandle(snapshot);
    return count;
}

/* Finds the library from the memory map, without the lock that Windows holds while it loads one. */
static void write_address(DWORD64 address) {
    MEMORY_BASIC_INFORMATION memory = { 0 };
    char path[MAX_PATH] = "?";
    VirtualQuery((LPCVOID)(ULONG_PTR)address, &memory, sizeof memory);
    if (K32GetMappedFileNameA(GetCurrentProcess(), (LPVOID)(ULONG_PTR)address, path, sizeof path) == 0)
        strcpy(path, "?");
    const char *slash = strrchr(path, '\\');
    fprintf(stderr, "%s+0x%llx", slash != NULL ? slash + 1 : path,
            (unsigned long long)(address - (ULONG_PTR)memory.AllocationBase));
}

static void write_frame(DWORD64 address) {
    fputs("#   ", stderr);
    write_address(address);

    /* MinGW libraries only offer their exported names here, so this can be an earlier function. */
    union {
        SYMBOL_INFO info;
        char space[sizeof(SYMBOL_INFO) + 256];
    } symbol = { .info = { .SizeOfStruct = sizeof(SYMBOL_INFO), .MaxNameLen = 255 } };
    DWORD64 offset = 0;
    if (SymFromAddr(GetCurrentProcess(), address, &offset, &symbol.info)) {
        fprintf(stderr, " (near %s+0x%llx)", symbol.info.Name, (unsigned long long)offset);
    }
    fputc('\n', stderr);
}

static void report_stacks(void) {
    fprintf(stderr, "# GTK startup is not finished after %llu ms. Every thread:\n", elapsed_ms());
    fflush(stderr);
    guint count = read_all_stacks();

    /* Finding names can wait for the lock that is holding startup up. Write each
     * library and offset first. */
    for (guint i = 0; i < count; i++) {
        fprintf(stderr, "# thread %lu%s:", stacks[i].id, stacks[i].id == main_thread ? " (main)" : "");
        for (guint j = 0; j < stacks[i].count; j++) {
            fputc(' ', stderr);
            write_address(stacks[i].frames[j]);
        }
        fputc('\n', stderr);
    }
    fflush(stderr);

    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
    gboolean symbols = SymInitialize(GetCurrentProcess(), NULL, TRUE);
    for (guint i = 0; i < count; i++) {
        fprintf(stderr, "# thread %lu%s\n", stacks[i].id, stacks[i].id == main_thread ? " (main)" : "");
        for (guint j = 0; j < stacks[i].count; j++) write_frame(stacks[i].frames[j]);
        fflush(stderr);
    }
    if (symbols) SymCleanup(GetCurrentProcess());
}

/* Counts from the start of the process, as Meson's limit does. */
static gboolean finished_within(ULONGLONG limit) {
    ULONGLONG now = elapsed_ms();
    return WaitForSingleObject(finished, now < limit ? (DWORD)(limit - now) : 0) != WAIT_TIMEOUT;
}

static DWORD WINAPI watch(LPVOID data) {
    (void)data;
    ULONGLONG first = 15000;
    ULONGLONG second = 25000;
    char limit[16];
    /* The test of this file shortens the wait. */
    DWORD length = GetEnvironmentVariableA("HOLDER_TEST_STARTUP_LIMIT_MS", limit, sizeof limit);
    if (length > 0 && length < sizeof limit) {
        first = strtoul(limit, NULL, 10);
        second = 2 * first;
    }
    if (finished_within(first)) return 0;
    report_stacks();
    if (finished_within(second)) return 0;
    report_stacks();
    return 0;
}

void holder_test_startup_step(const gchar *step) {
    if (finished == NULL) {
        FILETIME created, ignored;
        if (GetProcessTimes(GetCurrentProcess(), &created, &ignored, &ignored, &ignored))
            process_started = file_time_ms(created);
        main_thread = GetCurrentThreadId();
        finished = CreateEventW(NULL, TRUE, FALSE, NULL);
        watcher = finished != NULL ? CreateThread(NULL, 0, watch, NULL, 0, NULL) : NULL;
    }
    fprintf(stderr, "# GTK startup %6llu ms: %s\n", elapsed_ms(), step);
    fflush(stderr);
}

void holder_test_startup_done(void) {
    if (watcher != NULL) {
        /* Let a report that has begun finish, so the test cannot end halfway through it. */
        SetEvent(finished);
        WaitForSingleObject(watcher, 10000);
    }
    holder_test_startup_step("ready to run tests");
}

#else

void holder_test_startup_step(const gchar *step) { (void)step; }
void holder_test_startup_done(void) {}

#endif
