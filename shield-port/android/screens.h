/* The stadium video screens. The level's VideoEntity plays a Bink video into a texture without pixels; here the frames come
 * ready made from tools/binkframes (DATA_DIR/screens/<video>.rxs), so nothing is decoded while riding. */
void screens_reset(void);                                    /* a new level */
void screens_add(const char* target, const char* video);     /* the level has this screen */
unsigned screens_texture(const char* name);                  /* 0: not a screen */
void screens_update(void);                                   /* the next frame when it is due (screens=2) */
