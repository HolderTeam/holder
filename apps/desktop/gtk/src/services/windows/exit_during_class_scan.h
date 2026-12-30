#pragma once

// Included in all C made from Vala on Windows (see meson.build), so that a program that runs only for a
// moment can't hang as it exits. That's most tests, and Holder when it's already open: the second one
// asks the first to show its window and closes.
//
// GIO starts listing HKEY_CLASSES_ROOT on another thread as soon as it's loaded. The first listing makes
// Windows set up a table. If the process exits in the middle of that, the thread is gone, and Windows
// waits forever for it to finish the table. Listing the key here first waits for the table while the
// thread is still there.

#include <stdlib.h>

// Named apart from RegEnumKeyExW, as including windows.h here would put its macros in generated code.
extern long __stdcall holder_enum_key(
    void* key,
    unsigned long index,
    wchar_t* name,
    unsigned long* name_length,
    unsigned long* reserved,
    wchar_t* class_name,
    unsigned long* class_length,
    void* last_write
) __asm__("RegEnumKeyExW");

__declspec(selectany) int holder_exit_ready = 0;

static void holder_finish_classes_table(void) {
  void* const classes_root = (void*)(long long)(int)0x80000000;
  wchar_t name[256];
  unsigned long length = 256;
  holder_enum_key(classes_root, 0, name, &length, NULL, NULL, NULL, NULL);
}

__attribute__((constructor)) static void holder_prepare_exit(void) {
  if (holder_exit_ready) return;
  holder_exit_ready = 1;
  atexit(holder_finish_classes_table);
}
