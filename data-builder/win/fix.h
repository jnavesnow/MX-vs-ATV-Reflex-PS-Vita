/* what Windows' C library lacks or does otherwise (build-win.sh) */
#pragma once
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <direct.h>
#include <process.h>
#include <sys/stat.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
int __stdcall MoveFileExA(const char*, const char*, unsigned long);
static inline int rx_setenv(const char* n, const char* v, int over) { return _putenv_s(n, v); }
#define setenv rx_setenv
static inline char* rx_strcasestr(const char* a, const char* b) { const size_t n = strlen(b); for (; *a; a++) if (!_strnicmp(a, b, n)) return (char*)a; return n ? NULL : (char*)a; }
#define strcasestr rx_strcasestr
static inline int rx_mkdir(const char* p) { return _mkdir(p); }
#define mkdir(p, mode) rx_mkdir(p)
static inline int rx_rename(const char* a, const char* b) { return MoveFileExA(a, b, 1) ? 0 : -1; } /* over what is there, as elsewhere */
#define rename rx_rename
static inline FILE* rx_tmpfile(void) { static int k; char n[64]; snprintf(n, sizeof n, "baker-%d-%d.tmp", _getpid(), k++); return fopen(n, "w+bTD"); } /* here, not in the disk's root; gone when closed */
#define tmpfile rx_tmpfile
