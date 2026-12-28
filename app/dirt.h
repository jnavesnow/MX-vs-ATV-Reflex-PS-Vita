/* dirt/<LEVEL>.dirt: what the original mixes its ground from, for patches sharper than the pack's near the rider. Made by bake/x_ground.c, read by app/dirt.inc, mixed by app/dirt_mix.h.
 * dirt_head; per sharpness (0: 512 pixels a patch, 1: 1024) four layers' pictures, zlib: w * w x 3 bytes, each the difference to the pixel before; side * side + 1 x u32 offsets from the file's start; per patch, zlib: (cells + 2)^2 x 9 bytes, each the difference
 * to the one before in its row: how much of layers 2, 3 and 4 there is, what the mix is multiplied by, what is added; one a ground cell, one more on every side */
#pragma once
#include <stdint.h>
#define DIRT_MAGIC 0x31445852u /* RXD1 */
typedef struct { uint32_t magic, side, cells, samples; float mul, add; /* what 255 stands for */ uint32_t w[2][4]; double step[2][4]; /* a layer's pixels to a patch's one */ uint32_t packed[2][4]; /* the picture's bytes in the file; 0: the same picture as for sharpness 0 */ } dirt_head; /* side: patches along the map, cells: ground cells along a patch */
