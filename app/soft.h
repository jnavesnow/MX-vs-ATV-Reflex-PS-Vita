/* What the menus take from the heap and the files they open, so that all of it can be given back when the race follows without a new start of the program (app/soft.inc).
 * Included before everything else by the program's own sources (CMakeLists.txt), not by the cores or the sound. */
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
void* soft_malloc(size_t n); void* soft_calloc(size_t k, size_t n); void* soft_realloc(void* p, size_t n); char* soft_strdup(const char* s); FILE* soft_fopen(const char* p, const char* how); int soft_fclose(FILE* f);
#ifndef SOFT_ITSELF
#define SOFT_HERE
#undef strdup
#define malloc(n) soft_malloc(n)
#define calloc(k, n) soft_calloc(k, n)
#define realloc(p, n) soft_realloc(p, n)
#define strdup(s) soft_strdup(s)
#define fopen(p, how) soft_fopen(p, how)
#define fclose(f) soft_fclose(f)
#endif
