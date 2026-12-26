#ifndef WAVES_H
#define WAVES_H
#include <stdint.h>
#define WAVES_N 64
/* The game's wave height map (64 x 64, tiles): rgb = height difference across x, across y (both over two texels) and height,
 * each stored as value / (2 * waves_range()) + 0.5. */
void waves_update(float time, uint8_t rgb[WAVES_N * WAVES_N * 3]);
float waves_range(void);
#endif
