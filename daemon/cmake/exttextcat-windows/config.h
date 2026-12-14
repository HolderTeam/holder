#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

// libexttextcat receives UTF-8 paths from Holder. Use the wide CRT API so
// fingerprints can be opened from any Windows installation directory.
static inline FILE* holder_exttextcat_fopen(const char* path, const char* mode) {
  int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
  if (length == 0) return NULL;

  wchar_t* wide_path = (wchar_t*)malloc((size_t)length * sizeof(wchar_t));
  if (!wide_path) return NULL;

  FILE* result = NULL;
  wchar_t wide_mode[4];
  if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide_path, length) &&
      MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, mode, -1, wide_mode, 4))
    result = _wfopen(wide_path, wide_mode);

  free(wide_path);
  return result;
}

#define fopen holder_exttextcat_fopen
