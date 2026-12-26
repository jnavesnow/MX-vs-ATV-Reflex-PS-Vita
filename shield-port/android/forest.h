/* The level's forest (ForestSystemRSData): where each SpeedTree stands, drawn as the game's own camera-facing cut-outs from
 * its billboard atlas. Setting `forest`: 0 none, 1 within 700 m, 2 all of it, 3 with the near trees as their own 3D meshes. */
struct fmt_level;
void forest_reset(void);
void forest_load(struct fmt_level* lv, const char* asset);
int forest_draw(const float vp[16], const float eye[3]); /* triangles drawn; leaves vertex arrays 0..3 enabled */
