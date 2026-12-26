/* One Reflex event's art, baked on the Mac (bake/), read in order by the Vita. Little-endian, no pointers.
 * pack_head; ntex x (pack_tex, its bytes); tiles*tiles x u32 texture (row 0 = greatest z); nmesh x (pack_mesh, vertices, indices);
 * nprop x pack_prop; npiece x (pack_piece, vertices, indices). lot.pack, the practice lot, ends with u32 and float[4][4][3]: the event boards, their corners from the lower left */
#pragma once
#include <stdint.h>
#define PACK_MAGIC 0x31505852u /* RXP1 */
typedef struct { uint32_t magic, ntex, nmesh, nprop, npiece, tiles; float min_x, max_z, world; float fog[4], fog0[3], fog1[3]; float lamp[4], gain; char level[64], activity[32]; } pack_head;
typedef struct { uint32_t w, h, levels, dxt5, bytes; } pack_tex;   /* blocks in the chip's own order, levels one after another */
typedef struct { float p[3], uv[2]; uint32_t c; } pack_vert;        /* c: light, 128 = 1.0; alpha 255 */
enum { MESH_SOLID, MESH_CUT, MESH_BLEND, MESH_ADD, MESH_SKY };
typedef struct { uint32_t tex, kind, lit, nv, ni; float from, until, lo[3], hi[3]; int32_t set; } pack_mesh; /* set: -1 stands still, else which props' */
typedef struct { int32_t entity, set, gate; float m[16], draw, radius; } pack_prop; /* gate: 1 a piece of the start gate; PART_FREE + 0 a Free Ride's own thing, 1 .. 3 its Hill Climb's, Trailblazer's, Target Practice's, 4 the ball of Tag */
#define PART_FREE 16
typedef struct { float p[3], n[3], uv[2]; uint8_t bone[4], weight[4]; } pack_skin;
typedef struct { uint32_t tex, cut, rider, nv, ni, nbones; int32_t node[72]; float local[72][16]; } pack_piece;
/* bodies.pack: every bike, ATV, buggy and truck the menus offer and every piece of rider gear, each picture and shape once. body_head;
 * ntex x body_tex; npiece x body_piece; nset x body_set; nlist x u32 (piece numbers); then the bytes they point to */
#define BODY_MAGIC 0x31425852u /* RXB1 */
typedef struct { uint32_t magic, ntex, npiece, nset, nlist, nodes, rest, names; } body_head; /* the rider's skeleton: nodes, where their rest matrices are, and their names (48 bytes) and parents (int32) */
typedef struct { pack_tex t; uint32_t at; } body_tex;
typedef struct { uint32_t shape, bones, tex, cut, rider, nv, ni, nbones; } body_piece; /* shape: where nv x pack_skin and the indices are; bones: nbones x int32 node, then as many float[16]. Recoloured parts share both */
typedef struct { uint32_t key, rider, level, first, n, nodes, rest; float floor, xmax, zmax; uint32_t is_mx, strap; } body_set; /* level: 0 near, 1 from 40 ft, 2 from 120 ft (the game's own simpler models); strap: in a helmet which of its pieces is the goggle strap, in goggles the picture that strap then wears, else ~0; key: body_vehicle() or body_gear() */
static inline uint32_t body_gear(int gear, int skin) { return (uint32_t)gear << 16 | (skin & 0xffff); }
static inline uint32_t body_vehicle(int model, const int* parts, int n) { /* in whatever order the parts come */
    uint32_t a = 0, b = 2166136261u; for (int i = 0; i < n; i++) { uint32_t h = (uint32_t)parts[i] * 2654435761u; h ^= h >> 15; h *= 2246822519u; a += h ^ h >> 13; b ^= h * 3266489917u; } return (a ^ b) * 31 + (uint32_t)model;
}
typedef struct { uint32_t vehicle, helmet, goggles, ngear, gear[12]; } body_choice; /* what to load: gear in the order it is drawn; helmet and goggles also by name, for the strap */
/* ai/<Activity>-<LEVEL>-<track>-c<class>-<skill>.ai: a race of the game's own computer riders, recorded on the Mac 10 times a second (tools/record.c).
 * ai_head; riders x ai_rider; points x float[3] (the winner's way, a point every 8 ft); frames x riders x u16 (how far along it each is);
 * riders x (blocks + 1) x u32 (where each block is); the blocks, zlib: frames k * AI_BLOCK .. + AI_BLOCK, 24 bytes each (where the bike and the rider are),
 * then 7 x (nb + nr) channels as the frame-to-frame differences' low bytes and high bytes: the turn as a quaternion / 2047, the place from there in 1/128 ft */
#define AI_MAGIC 0x32494152u /* RAI2 */
#define AI_BLOCK 64
#define AI_STEP 6 /* 60ths of a second from frame to frame */
#define AI_LAPS 8
#define AI_RECORDED_LAPS 3 /* what tools/record.sh records; shorter races use its beginning */
typedef struct { uint32_t magic, riders, frames, laps, points, blocks; float start[3]; } ai_head; /* start: where the recording's own rider stood */
/* the career's (tools/career.sh): C-<Activity>-<LEVEL>-<track>-c<class>-<laps><take>.ai, the whole field; take: a; m the same riders again, for a second moto; b c others, for the LCQ and the main event. AI_MAGIC_FIELD, and after ai_head a u32: only so many riders, the first,
 * have blocks (and a row in the table of them); those stand spread over the finishing order. The others have their laps and how far along they are */
#define AI_MAGIC_FIELD 0x33494152u /* RAI3 */
/* the challenges' (tools/challenges.sh), at the file's end: notes x ai_note, riders x ai_judged, u32 notes, u32 AI_MAGIC_NOTES. A note is what changed at that tick: a Section Race's best time in a section, or a Freestyle score */
#define AI_MAGIC_NOTES 0x4f4e4941u /* AINO */
#define AI_SCORE 0xffff
typedef struct { uint32_t tick; uint16_t rider, what; float value; } ai_note; /* what: the section, or AI_SCORE */
typedef struct { float score, best; char trick[48]; } ai_judged; /* the whole run's; trick: its string's key */
typedef struct { body_choice look; char name[48]; uint32_t nb, nr, lap[AI_LAPS]; float best[AI_LAPS]; uint8_t node[2][96]; } ai_rider; /* lap: the tick each lap was done, 0 never; best: the best lap by then; node: which of the bike's and the rider's nodes are kept */
