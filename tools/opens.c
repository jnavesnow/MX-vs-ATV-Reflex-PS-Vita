/* preloaded: every game file opened for reading, one a line in $OPENS */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void note(const char* p) { const char* o = getenv("OPENS"); if (!o || !p || !strstr(p, "/game/")) return; int f = open(o, O_WRONLY | O_CREAT | O_APPEND, 0644); char b[1100]; int n = snprintf(b, sizeof b, "%s\n", strstr(p, "/game/") + 6); write(f, b, n); close(f); }
static int my_open(const char* p, int fl, ...) { va_list a; va_start(a, fl); int m = fl & O_CREAT ? va_arg(a, int) : 0; va_end(a); int r = open(p, fl, m); if (r >= 0 && !(fl & (O_WRONLY | O_CREAT | O_DIRECTORY))) note(p); return r; }
static FILE* my_fopen(const char* p, const char* m) { FILE* f = fopen(p, m); if (f && *m == 'r') note(p); return f; }
#define SWAP(a, b) __attribute__((used)) static struct { const void *x, *y; } i_##b __attribute__((section("__DATA,__interpose"))) = {(const void*)a, (const void*)b}
SWAP(my_open, open); SWAP(my_fopen, fopen);
