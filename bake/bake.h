#include "../app/pack.h"
#include <stdio.h>
typedef struct { int w, h, levels; uint8_t* px[16]; } gl_tex;
typedef struct { size_t n; uint8_t* d; } gl_buf;
extern gl_tex g_gltex[65536];
extern gl_buf g_glbuf[1 << 21];
void texel(unsigned tex, int level, float u, float v, int wrap, float out[4]); /* bilinear, 0..1 */
unsigned pack_texture(unsigned gl, const float* tint, float gain, int square); /* its number in the pack */
void pack_mesh_add(const pack_mesh* m, const pack_vert* v, const uint16_t* i);
void pack_piece_add(const pack_piece* p, const pack_skin* v, const uint16_t* i);
void pack_prop_add(const pack_prop* p);
extern float g_expo;
void export_scenery(void); void export_models(void); float export_exposure(void);
void export_ground(pack_head* h, uint32_t* tile_tex, const float* heights, int n, float spacing);
unsigned pack_pixels(int w, int h, uint8_t* const* rgba, int levels, int alpha);
int x_material_textures(const void* material, char names[][96], int most);
