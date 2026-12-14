#pragma once

#include <stdio.h>

// Keep the Windows SDK declarations out of libexttextcat source files.
FILE* holder_exttextcat_fopen(const char* path, const char* mode);

#define fopen holder_exttextcat_fopen
