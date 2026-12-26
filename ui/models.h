#include <stdint.h>
/* the install and the model program; needs the GL context */
int models_open(const char* game_dir);
/* a vehicle model with its VehiclePart ids, and an outfit's RiderGear ids; replaces what was built before */
void models_build(int vehicle_model, const int* parts, int nparts, const int* gear, int ngear, int* have_bike, int* have_rider);
/* what was built, at rest on a floor at y = 0. place: 0 as Vehicle Select, 1 the Garage, 2 the rider alone, 3 the vehicle alone */
void models_preview(const float vp[16], int place, const float from[3]); /* from: towards the camera */
/* vp as for the terrain; poses are row-vector world matrices. Returns the triangles drawn. */
/* the computer riders: what models_build last made is put aside as rider `i`'s (0..10); build them all before the player's */
void models_stash(int i);
int models_other_draw(const float vp[16], int i, const float* bike, int nbike, const float* rider, int nrider, float d2); /* d2: squared distance from the camera, for the levels of detail */
int models_draw(const float vp[16], const float* bike, int nbike, const float* rider, int nrider);
/* the start line's actors: built from a level model's surfaces, drawn with its node worlds */
struct fmt_model;
struct fmt_surface;
void models_actor_piece(int which, const struct fmt_model* m, const struct fmt_surface* sf, int node, unsigned tex, int alpha);
int models_actor_draw(const float vp[16], int which, const float* pose, int nnodes, const uint8_t* flags);
/* for the ground: the same install, and a texture asset (const fmt_asset*) as a GL texture */
struct fmt_install;
struct fmt_install* models_install(void);
unsigned models_texture(const void* asset);
/* a level material asset (const fmt_asset*): its colour texture and whether it tests alpha */
void models_dress(const void* material, unsigned* tex, int* alpha);
/* a material's texture by sampler number (0 = none), and a number it names (the last of a vector's four) */
unsigned models_material_texture(const void* material, int sampler);
void models_material_shader(const void* material, char* out, int size);
/* the DLC skies' program (SkyEntityComp): its literals, colour = (lum.r * lum[0] + lum[1]) * (sat * scale + bias). 0: not found */
int models_sky_program(const void* material, float scale[3], float bias[3], float lum[2]);
void models_material_vector(const void* material, const char* name, float out[4]);
int models_material_additive(const void* material);
#include "fmt_scene.h"
int models_asset_read(const fmt_asset* a, fmt_buf* out);
float models_material_value(const void* material, const char* name, float fallback);
unsigned models_kit_texture(const char* pkg, const char* name);
