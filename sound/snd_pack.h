/* Reflex's sounds, baked on the Mac (bake/snd_bake.c). Little-endian, fixed-size fields, read whole.
 * sound/<project>.snd: one FMOD project: snd_head, then the tables in the order of its counts, then the samples.
 * sound/<LEVEL>.lvl: what a track's sound objects say. sound/common.dat: engines, music lists, menu sounds. sound/music/<BANK>.adp: a song.
 * Samples are IMA ADPCM, 4 bits: mono two samples a byte (low half first), stereo a byte a frame (low half left). They start at the state in their entry. */
#pragma once
#include <stdint.h>
#define SND_MAGIC 0x31535852u   /* RXS1 */
#define SND_LEVEL 0x314c5852u   /* RXL1 */
#define SND_COMMON 0x31435852u  /* RXC1 */
#define SND_SONG 0x314d5852u    /* RXM1 */
#define SND_PATH 80
enum { CH_GLOBAL, CH_EFFECTS, CH_UI, CH_MUSIC, CH_ENGINE, CH_CROWD, CH_DRIVEON, CH_SKID, CH_SCENARIO, CH_VOICE, CHANNELS }; /* the game's own order */
enum { ENV_VOLUME, ENV_PITCH, ENV_SPAWN, ENV_LOWPASS, ENV_HIGHPASS, ENV_DISTORTION };
enum { PICK_SEQUENTIAL, PICK_RANDOM, PICK_NO_REPEAT, PICK_RESTART, PICK_SHUFFLE, PICK_PROGRAMMER, PICK_SHUFFLE_ALL };
typedef struct { uint32_t magic, events, layers, insts, envs, points, params, defs, waves, samples, bytes; char name[44]; } snd_head;
typedef struct { char path[SND_PATH]; float volume, volume_rand, octaves, octaves_rand, min, max; int32_t is3d, most, behaviour, channel, fade_in, fade_out, layer, nlayers, param, nparams; } snd_event; /* path: "project/group/event", lower case */
typedef struct { int32_t param, inst, ninsts, env, nenvs; } snd_layer;
typedef struct { int32_t def, loop; float start, length, gain, fade_in, fade_out; } snd_inst;
typedef struct { int32_t kind, param, log; float min, max; int32_t point, npoints; } snd_env;
typedef struct { float x, y; int32_t shape; } snd_point;
typedef struct { char name[24]; float min, max; } snd_param;
typedef struct { int32_t mode, most, spawn_min, spawn_max; float volume, volume_least, octaves, octaves_rand; int32_t wave, nwaves; } snd_def;
typedef struct { int32_t sample; float weight; } snd_wave; /* sample -1: a moment of nothing */
typedef struct { int32_t rate, channels, frames, at; int16_t first[2]; uint8_t index[2], pad[2]; } snd_sample; /* at: bytes from the start of the samples */
typedef struct { int32_t on, neg; float value, width; } snd_trig;
typedef struct { int32_t on; snd_trig side, roll, susp, ang, in_air, landed, in_water, hit_water, depth; } snd_tire;
typedef struct { char drive[SND_PATH], skid[SND_PATH], landing[SND_PATH], foley[3][SND_PATH], tire_event[3][SND_PATH]; int32_t use_skid[3], use_land[3]; snd_tire tire[3]; } snd_surface;
typedef struct { snd_trig side, roll, susp; } snd_size;
typedef struct { char path[SND_PATH]; int32_t kind, start; float min, max; int32_t point, npoints; } snd_emitter; /* kind: 0 crowd, 1 at a point, 2 along a line */
#define SND_COLLISIONS 96
#define SND_SIZES 10
#define SND_STATES 26
typedef struct { uint32_t magic, projects, emitters, points; char project[20][64]; /* files */ char water[SND_PATH]; snd_surface surface[16]; snd_size size[SND_SIZES]; char collision[SND_COLLISIONS][SND_PATH]; } snd_level; /* surface: 8 zones, 8 object materials; then the emitters and float[3] points */
typedef struct { char bank[32], title[96]; float volume; } snd_track;
typedef struct { uint32_t magic, themes, songs, scores, uis; char engine_file[SND_SIZES][64], state[SND_SIZES][SND_STATES][SND_PATH]; snd_track theme[8], song[48], score[16]; float song_in[32], score_in[32], score_out[32]; /* by activity kind */
    char crowd[2][SND_PATH]; /* stadium, outdoor: "project/group" */ struct { char name[32], path[SND_PATH]; } ui[64]; } snd_common;
typedef struct { uint32_t magic; int32_t rate, channels, frames; int16_t first[2]; uint8_t index[2], pad[2]; } snd_song; /* then the samples */
extern const int16_t snd_steps[89]; extern const int8_t snd_moves[16];
#define SND_TABLES const int16_t snd_steps[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767}; const int8_t snd_moves[16] = {-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8};
