#include <stdint.h>
/* the level's ground textures, lights and fog; 0 when the level's material cannot be drawn */
int  ground_load(const char* level);
void ground_reset(void);
/* a grid vertex's colour: rgb the light (halved), a how untouched the dirt is */
void ground_vertex(int column, int row, float dx, float dz, float spacing, float deform, uint8_t out[4]);
/* far: the top-down map alone. Leaves the program current; attribute 0 position, 1 colour */
void ground_begin(int far, const float vp[16], const float eye[3]);
/* x, z: the chunk's corner of least x and greatest z */
void ground_chunk(int far, float x, float z);
/* the light on a surface of that normal (halved), and the sun/fog uniforms of a program that fogs as the ground does */
void ground_light(const float normal[3], uint8_t out[4]);
void ground_haze(int sun, int fog, int colour0, int colour1);
