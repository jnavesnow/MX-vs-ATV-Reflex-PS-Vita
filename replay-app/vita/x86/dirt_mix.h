/* app/dirt_mix.h for a processor without ARM's vector calls: only its types. The thread that mixes the sharper dirt never starts here (vita.h, sceKernelCreateThread) */
#pragma once
#include <math.h>
#include <string.h>
#include "dirt.h"
#define DIRT_BYTES(S) (((S) * (S) * 4 / 3 - 21) / 2 & ~7)
typedef struct { const dirt_head* h; const uint32_t* pic[2][4]; } dirt_src; typedef struct { int none; } dirt_work;
static void dirt_make(const dirt_src* s, int sharp, int px, int pz, uint8_t* raw, dirt_work* k, uint8_t* to, void (*rest)(void)) {}
