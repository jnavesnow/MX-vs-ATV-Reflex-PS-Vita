#define BODIES
#include "bake.c"
static void piece_in(const pack_piece* m, const pack_skin* v, const uint16_t* i) {}
unsigned bodies_count(void) { return 0; } int model_of_player(int v); void body_lods(void);
int main(void) { { FILE* f = fopen("/private/tmp/claude-501/s/656186066950/scratchpad/lod.txt", "w"); fputs("model_lod=1\n", f); fclose(f); settings_load("/private/tmp/claude-501/s/656186066950/scratchpad/lod.txt"); } if (!models_open(DATA_DIR "/game")) return 1; int p[64], g[64], a, b; for (int v = 0; v < 3; v++) { const int n = events_vehicle_parts(v ? 0 : -1, v ? v * 60 : 0, p, 64), m = events_rider_gear(v ? 0 : -1, v * 5, g, 64); int model = v ? -1 : model_of_player(0); extern int model_of_ai(int); if (v) model = model_of_ai(v * 60); models_build(model, p, n, g, m, &a, &b); body_lods(); } }
