/* what Windows' C library has under another name (build-win.sh) */
#pragma once
#include <stdlib.h>
static inline int rx_setenv(const char* n, const char* v, int over) { return _putenv_s(n, v); }
#define setenv rx_setenv
