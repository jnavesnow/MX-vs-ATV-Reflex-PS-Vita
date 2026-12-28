/* Reflex on the Vita: the game's own core (librxcore) with a small renderer. The art comes from a pack baked on the Mac (bake/).
 * Files in ux0:data/reflex: game/ (the user's own Reflex files), event.pack. `auto` there: rides by itself for that many seconds,
 * then writes view.txt (timings) and shot.raw (the last picture) and quits. */
#include <malloc.h>
#include <arm_neon.h>
#include <math.h>
#include <pthread.h>
#include <setjmp.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vita2d.h>
#include <psp2/appmgr.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <stddef.h>
#include "shared.h"
#include "rx_api.h"
#include "rx_compass_api.h"
#include "rx_podium_api.h"
#include "rx_race_hud.h"
#include "../sound/sound.h"
#include "../sound/mix.h"
#include "settings.h"
#include "rx_ui_settings.h"
#include "rx_sound.h"
static volatile int g_in_intro;
unsigned ev_bytes(void);
#include "rx_reflex_hud.h"
#include "rx_race_format.h"
#include "rx_stunt_hud.h"
#include "rx_mode_results.h"
#include "rx_replay_api.h"
#include "rx_results.h"

int _newlib_heap_size_user = 313 * 1024 * 1024; /* the lot beside the largest tracks (tools/lotsweep.sh: "at the least"); 320 before the second core was in the program */
unsigned int sceUserMainThreadStackSize = 1024 * 1024; /* the game itself runs on a thread of its own */
#if OMX_PAD
__attribute__((used)) static const char g_pad[OMX_PAD] = {1}; /* build.sh: moves the segments apart */
#endif
extern int rx_trim, rx_trim_early; /* trim.py */
int rx_vita_terrain(struct rx_session* s, rx_terrain_info* out, int32_t rect[4]);
int rx_session_skip_scenario(struct rx_session* s); int rx_session_set_vehicle(struct rx_session* s, int owner, int id);

static FILE* g_log; static const char* g_log_name = DIR "menu.txt";
static volatile int g_say_lock; static void say_lock(void) { while (__atomic_exchange_n(&g_say_lock, 1, __ATOMIC_ACQUIRE)) sceKernelDelayThread(100); } static void say_unlock(void) { __atomic_store_n(&g_say_lock, 0, __ATOMIC_RELEASE); }
static char g_said[256]; /* the last line, shown on the screen when the program stops */
void say(const char* f, ...) { say_lock(); va_list a; va_start(a, f); vsnprintf(g_said, sizeof g_said, f, a); va_end(a); va_start(a, f); if (!g_log) g_log = fopen(g_log_name, "w"); if (g_log) { vfprintf(g_log, f, a); fputc('\n', g_log); fflush(g_log); } va_end(a); say_unlock(); }
double now_ms(void) { return sceKernelGetProcessTimeWide() / 1000.0; }

#include "guard.inc"
/* ---- memory the graphics chip reads, handed out of 2 MB blocks and kept ---- */
typedef struct { uint8_t* at; uint32_t left; uint32_t kind, total; int own, n; SceUID id[64]; void* base[64]; } pool; /* own: its blocks are given back (pool_free); 1: nothing else helps out, 2: g_track_spill does */
static pool g_vram = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0}, g_ram = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0}, /* the core fills main memory: meshes go to video memory too */
    g_spill = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, 0}, g_apart = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, 0}, g_track_pool = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0, 2}, g_track_spill = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, 0, 1}, g_show_pool; /* fixed: the menus' bike and rider */
static struct { SceUID id; void* base; } g_block[256]; static int g_nblocks; /* what the pools without an end hold: the menus' goes when a race follows (soft.inc) */
static void* gpu_in(pool* p, uint32_t n) {
    n = (n + 63) & ~63u;
    if (n > p->left) {
        if (p == &g_show_pool) return gpu_in(&g_vram, n);
        const uint32_t size = n > (2u << 20) ? (n + 0x3ffff) & ~0x3ffffu : 2u << 20;
        void* base = NULL; const SceUID id = sceKernelAllocMemBlock("art", p->kind, size, NULL);
        if (id < 0 || sceKernelGetMemBlockBase(id, &base) < 0 || sceGxmMapMemory(base, size, SCE_GXM_MEMORY_ATTRIB_RW) < 0) {
            if (id >= 0) sceKernelFreeMemBlock(id); if (p->own) return p->own == 2 ? gpu_in(&g_track_spill, n) : NULL;
            if (p != &g_spill && p != &g_apart) return gpu_in(&g_spill, n);
            if (p == &g_spill) return gpu_in(&g_apart, n); /* rather a sound less than no picture */
            if (guard_art_release()) return gpu_in(&g_vram, n);
            say("out of graphics memory (%u KB held)", (unsigned)(p->total >> 10)); return NULL;
        }
        if (p->own) { if (p->n == 64) { sceGxmUnmapMemory(base); sceKernelFreeMemBlock(id); return NULL; } p->id[p->n] = id; p->base[p->n++] = base; }
        else if (g_nblocks < 256) { g_block[g_nblocks].id = id; g_block[g_nblocks++].base = base; }
        p->at = base; p->left = size; p->total += size;
    }
    void* out = p->at; p->at += n; p->left -= n; return out;
}
static void* gpu(pool* p, uint32_t n) { static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; pthread_mutex_lock(&m); void* o = gpu_in(p, n); pthread_mutex_unlock(&m); return o; } /* a track may load while the lot is drawn */
static void pool_free(pool* p) { while (p->n) { p->n--; sceGxmUnmapMemory(p->base[p->n]); sceKernelFreeMemBlock(p->id[p->n]); } p->at = NULL; p->left = p->total = 0; }

/* ---- programs: vita2d's own compiled shaders, with this program's vertex layout and blending ---- */
extern const SceGxmProgram texture_v_gxp_start, color_v_gxp_start, texture_f_gxp_start, texture_tint_f_gxp_start, color_f_gxp_start;
static SceGxmContext* g_ctx;
static SceGxmVertexProgram *g_vtex, *g_vcol, *g_vcol2, *g_vsharp; /* g_vsharp: a second place in a picture, where the colour is */
static const SceGxmProgramParameter *g_wtex, *g_wcol, *g_tint;
static SceGxmFragmentProgram *g_fsolid, *g_fcut, *g_fadd, *g_flight, *g_fshade, *g_fmore, *g_fless;
static int programs(void) {
    SceGxmShaderPatcher* sp = vita2d_get_shader_patcher();
    SceGxmShaderPatcherId vt, vc, ft, fn, fc;
    sceGxmShaderPatcherRegisterProgram(sp, &texture_v_gxp_start, &vt); sceGxmShaderPatcherRegisterProgram(sp, &color_v_gxp_start, &vc);
    sceGxmShaderPatcherRegisterProgram(sp, &texture_f_gxp_start, &ft); sceGxmShaderPatcherRegisterProgram(sp, &texture_tint_f_gxp_start, &fn);
    sceGxmShaderPatcherRegisterProgram(sp, &color_f_gxp_start, &fc);
    #define REG(p, n) sceGxmProgramParameterGetResourceIndex(sceGxmProgramFindParameterByName(p, n))
    SceGxmVertexAttribute a[2] = {{0, 0, SCE_GXM_ATTRIBUTE_FORMAT_F32, 3, REG(&texture_v_gxp_start, "aPosition")}, {0, 12, SCE_GXM_ATTRIBUTE_FORMAT_F32, 2, REG(&texture_v_gxp_start, "aTexcoord")}};
    SceGxmVertexAttribute b[2] = {{0, 0, SCE_GXM_ATTRIBUTE_FORMAT_F32, 3, REG(&color_v_gxp_start, "aPosition")}, {0, 20, SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4, REG(&color_v_gxp_start, "aColor")}};
    const SceGxmVertexStream st = {sizeof(pack_vert), SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
    int e = sceGxmShaderPatcherCreateVertexProgram(sp, vt, a, 2, &st, 1, &g_vtex); e |= sceGxmShaderPatcherCreateVertexProgram(sp, vc, b, 2, &st, 1, &g_vcol);
    const SceGxmVertexStream st2[2] = {st, {4, SCE_GXM_INDEX_SOURCE_INDEX_16BIT}}; b[1].streamIndex = 1; b[1].offset = 0; e |= sceGxmShaderPatcherCreateVertexProgram(sp, vc, b, 2, st2, 2, &g_vcol2);
    SceGxmVertexAttribute c2[2] = {a[0], {0, 20, SCE_GXM_ATTRIBUTE_FORMAT_U16N, 2, a[1].regIndex}}; e |= sceGxmShaderPatcherCreateVertexProgram(sp, vt, c2, 2, &st, 1, &g_vsharp);
    SceGxmBlendInfo cut = {.colorMask = SCE_GXM_COLOR_MASK_ALL, .colorFunc = SCE_GXM_BLEND_FUNC_ADD, .alphaFunc = SCE_GXM_BLEND_FUNC_ADD, .colorSrc = SCE_GXM_BLEND_FACTOR_SRC_ALPHA, .colorDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, .alphaSrc = SCE_GXM_BLEND_FACTOR_ZERO, .alphaDst = SCE_GXM_BLEND_FACTOR_ONE};
    SceGxmBlendInfo add = cut, light = cut; add.colorDst = SCE_GXM_BLEND_FACTOR_ONE;
    light.colorSrc = SCE_GXM_BLEND_FACTOR_DST_COLOR; light.colorDst = SCE_GXM_BLEND_FACTOR_SRC_COLOR; /* twice the light times what is there */
    #define FRAG(id, blend, v, out) e |= sceGxmShaderPatcherCreateFragmentProgram(sp, id, SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4, SCE_GXM_MULTISAMPLE_NONE, blend, &v, out)
    FRAG(ft, NULL, texture_v_gxp_start, &g_fsolid); FRAG(fn, &cut, texture_v_gxp_start, &g_fcut); FRAG(fn, &add, texture_v_gxp_start, &g_fadd); FRAG(fc, &light, color_v_gxp_start, &g_flight); FRAG(fc, &cut, color_v_gxp_start, &g_fshade);
    SceGxmBlendInfo more = cut; more.colorSrc = more.colorDst = SCE_GXM_BLEND_FACTOR_ONE; SceGxmBlendInfo less = more; less.colorFunc = SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT; FRAG(fc, &more, color_v_gxp_start, &g_fmore); FRAG(fc, &less, color_v_gxp_start, &g_fless);
    g_wtex = sceGxmProgramFindParameterByName(&texture_v_gxp_start, "wvp"); g_wcol = sceGxmProgramFindParameterByName(&color_v_gxp_start, "wvp"); g_tint = sceGxmProgramFindParameterByName(&texture_tint_f_gxp_start, "uTintColor");
    say("programs: %#x, wvp %p %p, tint %p", e, (void*)g_wtex, (void*)g_wcol, (void*)g_tint);
    return e == 0 && g_wtex && g_wcol && g_tint;
}

/* ---- the pack ---- */
typedef struct { pack_mesh m; const pack_vert* v; const uint16_t* i; float tint[4]; } mesh;
typedef struct { pack_head h; SceGxmTexture* tex; uint32_t* tiles; mesh* meshes; pack_prop* props; uint32_t boards; float board[4][4][3]; } track_art;
static float g_lamp[4], g_gain; static track_art g_art; /* what is drawn */
#define H g_art.h
#define g_tex g_art.tex
#define g_tiles g_art.tiles
#define g_mesh g_art.meshes
#define g_prop g_art.props
static void memory_say(const char* when) { SceKernelFreeMemorySizeInfo m; memset(&m, 0, sizeof m); m.size = sizeof m; sceKernelGetFreeMemorySize(&m); const struct mallinfo i = mallinfo(); say("memory %s: main %d KB, video %d KB, apart %d KB, heap %u KB", when, m.size_user >> 10, m.size_cdram >> 10, m.size_phycont >> 10, (unsigned)(((unsigned)_newlib_heap_size_user - i.uordblks) >> 10)); }
static uint32_t g_art_more; /* so much of the practice lot's comes back before the race */ static uint32_t g_art_after = 17u << 20; /* what the race still needs of the same memory once the track's art is in */
static uint32_t art_to_save(FILE* f) { /* so much too little is there: 0 on most tracks */
    SceKernelFreeMemorySizeInfo m; memset(&m, 0, sizeof m); m.size = sizeof m; if (sceKernelGetFreeMemorySize(&m) < 0) return 0; const long at = ftell(f); fseek(f, 0, SEEK_END); const uint32_t need = ftell(f) + g_art_after + (g_set.limit ? 4u << 20 : 0), have = m.size_cdram + m.size_user + g_art_more; fseek(f, at, SEEK_SET); return need > have ? need - have + (5u << 20) : 0; /* and some to spare */
}
static uint32_t g_frame = 10; static int g_ui; static const char* g_lot_why; /* why there is no practice lot, for the loading page */ /* g_ui: the original's loading page can be shown */
static void begin_picture(void); static void end_picture(void);
static void note_small(const char* t);
static void bar(float t) { begin_picture(); if (g_ui) ui_loading(); vita2d_draw_rectangle(280, 520, 400, 4, 0xff303030); vita2d_draw_rectangle(280, 520, 400 * t, 4, 0xffffffff); if (g_lot_why) note_small(g_lot_why); end_picture(); }
static choice_file g_choice; static struct rx_profile_cell* g_cells;
static void art_use(const track_art* a) { g_art = *a; memcpy(g_lamp, H.lamp, sizeof g_lamp); g_gain = H.gain; }
static const char* track_path(void) { static char path[160]; const char* a = g_choice.ev.activity; if (!strcmp(a, "Tag") || !strcmp(a, "Snake") || !strcmp(a, "Infection")) a = "FreeRide"; /* the mini games are played there */ snprintf(path, sizeof path, DIR "tracks/%s-%s.pack", g_choice.ev.level, a); return path; }
/* Too little memory for all of the art: pictures lose their largest level. First the ground's away from the race's line, then what stands about, then the rest of the ground, the farthest first */
static float way_off(float x, float z);
typedef struct { uint32_t k, w, h, levels, dxt5; float order; } halving;
static int halving_order(const void* a, const void* b) { const float x = ((const halving*)a)->order, y = ((const halving*)b)->order; return x < y ? 1 : x > y ? -1 : 0; }
static uint32_t level_bytes(uint32_t w, uint32_t h, uint32_t dxt5) { return w * h / (dxt5 ? 1 : 2); }
static void art_halve(FILE* f, const pack_head* h, uint8_t* half) { /* half: how many levels each picture loses. Where once is not enough, again in the same order, down to 32 across */
    const uint32_t save = art_to_save(f), tiles = h->tiles * h->tiles; if (!save) return; halving* a = malloc(h->ntex * sizeof *a); if (!a) return; const long at = ftell(f); int n = 0, k = 0, turns = 0; uint32_t saved = 0; pack_tex t;
    for (uint32_t i = 0; i < h->ntex && fread(&t, sizeof t, 1, f) == 1 && !fseek(f, t.bytes, SEEK_CUR); i++) {
        if (t.levels < 2 || t.w < 128 || t.h < 128) continue; const float w = h->world / h->tiles, d = i < tiles ? way_off(h->min_x + (i % h->tiles + 0.5f) * w, h->max_z - (i / h->tiles + 0.5f) * w) : 0; a[n++] = (halving){i, t.w, t.h, t.levels, t.dxt5, i >= tiles ? 1e6f : d > w * 0.5f + 60 ? 2e6f + d : d};
    }
    fseek(f, at, SEEK_SET); qsort(a, n, sizeof *a, halving_order);
    for (; turns < 3 && saved < save; turns++) for (int i = 0; i < n && saved < save; i++) { halving* q = &a[i]; if (q->levels < 2 || q->w < 64 || q->h < 64) continue; saved += level_bytes(q->w, q->h, q->dxt5); q->w /= 2; q->h /= 2; q->levels--; k += !half[q->k]++; }
    free(a); say("pack: %u KB too little for all of its art: %d of %u pictures smaller (%d turns), %u KB saved", (unsigned)(save >> 10), k, (unsigned)h->ntex, turns, (unsigned)(saved >> 10));
}
static volatile uint32_t g_reads_from; /* the event's reads begin */ static volatile float g_art_part; /* how much of it is in, 0 to 1 */
static int pack_open(const char* path, track_art* to, pool* pictures, pool* shapes, int show) { /* show: 1: this is the drawing thread, and nothing else is drawn meanwhile; 2: another thread, but smaller pictures as with 1 */
    const int smaller = show; show = show == 1;
    static track_art none; track_art art = none;
    #undef H
    #undef g_tex
    #undef g_tiles
    #undef g_mesh
    #undef g_prop
    #define H art.h
    #define g_tex art.tex
    #define g_tiles art.tiles
    #define g_mesh art.meshes
    #define g_prop art.props
    uint8_t *tmp = NULL, *half = NULL; int short_of = 0; FILE* f = fopen(path, "rb");
    if (!f || fread(&H, sizeof H, 1, f) != 1 || H.magic != PACK_MAGIC) { say("%s missing or of another version", path); if (f) fclose(f); return 0; }
    #define GET(p, n) (fread(p, 1, n, f) == (size_t)(n))
    g_tex = calloc(H.ntex, sizeof *g_tex); g_tiles = malloc(H.tiles * H.tiles * 4); g_mesh = calloc(H.nmesh, sizeof *g_mesh); g_prop = malloc((H.nprop + 1) * sizeof *g_prop);
    tmp = malloc(1 << 20); if (!g_tex || !g_tiles || !g_mesh || !g_prop || !tmp) goto bad;
    half = calloc(H.ntex + 1, 1); if (!half) goto bad; if (smaller) art_halve(f, &H, half);
    for (uint32_t k = 0; k < H.ntex; k++) {
        pack_tex t; if (!GET(&t, sizeof t) || t.bytes > 1 << 20 || !GET(tmp, t.bytes)) goto bad;
        uint32_t skip = 0; for (int j = 0; j < half[k]; j++) { const uint32_t b = level_bytes(t.w, t.h, t.dxt5); skip += b; t.w /= 2; t.h /= 2; t.levels--; t.bytes -= b; }
        void* d; while (!(d = gpu(pictures, t.bytes)) && show && t.levels > 1 && t.w > 8 && t.h > 8) { const uint32_t b = level_bytes(t.w, t.h, t.dxt5); skip += b; t.w /= 2; t.h /= 2; t.levels--; t.bytes -= b; } /* a small picture rather than no race */
        if (!d && show && k) { g_tex[k] = g_tex[k - 1]; short_of++; continue; } if (!d) goto bad;
        memcpy(d, tmp + skip, t.bytes);
        const int e = sceGxmTextureInitSwizzled(&g_tex[k], d, t.dxt5 ? SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR : SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR, t.w, t.h, t.levels);
        if (e < 0) { say("texture %u %ux%u: %#x", (unsigned)k, (unsigned)t.w, (unsigned)t.h, e); goto bad; }
        const int wrap = k < H.tiles * H.tiles ? SCE_GXM_TEXTURE_ADDR_CLAMP : SCE_GXM_TEXTURE_ADDR_REPEAT;
        sceGxmTextureSetUAddrMode(&g_tex[k], wrap); sceGxmTextureSetVAddrMode(&g_tex[k], wrap);
        sceGxmTextureSetMinFilter(&g_tex[k], SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&g_tex[k], SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMipFilter(&g_tex[k], SCE_GXM_TEXTURE_MIP_FILTER_ENABLED);
        if (show && !(k & 15)) bar(0.3f * k / H.ntex); g_art_part = 0.7f * k / H.ntex;
    }
    free(tmp); tmp = NULL; free(half); half = NULL;
    if (!GET(g_tiles, H.tiles * H.tiles * 4)) goto bad;
    for (uint32_t k = 0; k < H.nmesh; k++) {
        mesh* m = &g_mesh[k]; if (!GET(&m->m, sizeof m->m)) goto bad;
        const uint32_t nv = m->m.nv * sizeof(pack_vert), ni = (m->m.ni + (m->m.ni & 1)) * 2;
        void *v = gpu(shapes, nv), *i = v ? gpu(shapes, ni) : NULL; if (show && (!v || !i)) { m->m.nv = m->m.ni = 0; m->v = v; m->i = i; short_of++; if (fseek(f, nv + ni, SEEK_CUR)) goto bad; continue; } if (!v || !i || !GET(v, nv) || !GET(i, ni)) goto bad;
        m->v = v; m->i = i; double sum[4] = {0};
        for (uint32_t j = 0; j < m->m.nv; j++) for (int c = 0; c < 4; c++) sum[c] += m->v[j].c >> (8 * c) & 255;
        for (int c = 0; c < 4; c++) m->tint[c] = sum[c] / m->m.nv / (c < 3 ? 128 : 255);
    }
    if (!GET(g_prop, H.nprop * sizeof *g_prop)) goto bad;
    if (fread(&art.boards, 4, 1, f) != 1 || art.boards > 4 || fread(art.board, sizeof art.board, 1, f) != 1) art.boards = 0;
    fclose(f); if (short_of) say("pack: no room for %d pictures and shapes", short_of);
    say("pack: %s, %u textures, %u meshes, %u props; textures %u KB, meshes %u KB", H.level, (unsigned)H.ntex, (unsigned)H.nmesh, (unsigned)H.nprop, (unsigned)(pictures->total >> 10), (unsigned)(shapes->total >> 10));
    *to = art; return 1;
bad: free(tmp); free(half); fclose(f); free(g_tex); free(g_tiles); free(g_mesh); free(g_prop); return 0;
    #undef H
    #undef g_tex
    #undef g_tiles
    #undef g_mesh
    #undef g_prop
    #define H g_art.h
    #define g_tex g_art.tex
    #define g_tiles g_art.tiles
    #define g_mesh g_art.meshes
    #define g_prop g_art.props
}
static void art_free(track_art* a) { free(a->tex); free(a->tiles); free(a->meshes); free(a->props); memset(a, 0, sizeof *a); }

static int g_draws, g_tris;
static void mul(const float a[16], const float b[16], float o[16]) { float r[16]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j]; memcpy(o, r, 64); }
static const uint32_t* g_colours; /* light == 2: these, not the vertices' own */
static void draw(int light, const float m[16], const pack_vert* v, const uint16_t* i, uint32_t n) {
    void* u; if (!n) return;
    const int second = light == 3; if (second) light = 0; sceGxmSetVertexProgram(g_ctx, second ? g_vsharp : light == 2 ? g_vcol2 : light ? g_vcol : g_vtex);
    sceGxmReserveVertexDefaultUniformBuffer(g_ctx, &u); sceGxmSetUniformDataF(u, light ? g_wcol : g_wtex, 0, 16, m);
    sceGxmSetVertexStream(g_ctx, 0, v); if (light == 2) sceGxmSetVertexStream(g_ctx, 1, g_colours);
    sceGxmDraw(g_ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, i, n);
    g_draws++; g_tris += n / 3;
}
static void tinted(SceGxmFragmentProgram* f, const float t[4]) { void* u; sceGxmSetFragmentProgram(g_ctx, f); sceGxmReserveFragmentDefaultUniformBuffer(g_ctx, &u); sceGxmSetUniformDataF(u, g_tint, 0, 4, t); }
static void depth(int func, int write) { sceGxmSetFrontDepthFunc(g_ctx, func); sceGxmSetFrontDepthWriteEnable(g_ctx, write ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED); }
/* ---- for the menus and the race display (ui/): corners of this picture one after another in a buffer, one draw a run ---- */
#define ROOM 3000
static pack_vert* g_room[3]; static int g_room_at; static uint16_t *g_quad_i, *g_seq_i; static const float FLAT[16] = {2 / 1280.0f, 0, 0, 0, 0, -2 / 720.0f, 0, 0, 0, 0, 1, 0, -1, 1, 0.5f, 1};
static int room_setup(void) {
    for (int k = 0; k < 3; k++) if (!(g_room[k] = gpu(&g_ram, ROOM * 4 * sizeof(pack_vert)))) return 0;
    if (!(g_quad_i = gpu(&g_ram, ROOM * 12)) || !(g_seq_i = gpu(&g_ram, 6000))) return 0;
    for (int i = 0; i < ROOM; i++) { static const int c[6] = {0, 1, 2, 0, 2, 3}; for (int k = 0; k < 6; k++) g_quad_i[i * 6 + k] = i * 4 + c[k]; } for (int i = 0; i < 3000; i++) g_seq_i[i] = i; return 1;
}
void* gfx_memory(uint32_t n) { return gpu(&g_vram, n); }
pack_vert* gfx_room(int quads) { if (g_room_at + quads > ROOM) return NULL; pack_vert* v = g_room[g_frame % 3] + g_room_at * 4; g_room_at += quads; return v; }
void gfx_flat(void) { depth(SCE_GXM_DEPTH_FUNC_ALWAYS, 0); sceGxmSetCullMode(g_ctx, SCE_GXM_CULL_NONE); }
static const float* g_plane = FLAT; void gfx_plane(const float* m) { g_plane = m ? m : FLAT; if (m) depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 0); }
void gfx_quads(const SceGxmTexture* t, const pack_vert* v, int quads, const float tint[4]) { sceGxmSetFragmentTexture(g_ctx, 0, t); tinted(g_fcut, tint); draw(0, g_plane, v, g_quad_i, quads * 6); }
void gfx_triangles(const pack_vert* v, int n) { sceGxmSetFragmentProgram(g_ctx, g_fshade); draw(1, g_plane, v, g_seq_i, n * 3); }
static void begin_picture(void) { g_room_at = 0; vita2d_start_drawing(); depth(SCE_GXM_DEPTH_FUNC_ALWAYS, 1); vita2d_clear_screen(); depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1); sceGxmSetCullMode(g_ctx, SCE_GXM_CULL_NONE); }
/* Options' brightness, as the original's screen ramp has it: every colour moved by 2 * brightness / 100 - 1; nothing at all at 50 */
static void brightness(void) {
    const int by = g_set.brightness - 50; if (!by) return; pack_vert* v = gfx_room(1); if (!v) return; const uint32_t k = abs(by) * 51 / 10, c = k | k << 8 | k << 16 | 255u << 24;
    for (int i = 0; i < 4; i++) { const pack_vert q = {{(i == 1 || i == 2) * 1280, (i > 1) * 720, 0}, {0, 0}, c}; v[i] = q; } gfx_flat(); sceGxmSetFragmentProgram(g_ctx, by > 0 ? g_fmore : g_fless); draw(1, FLAT, v, g_quad_i, 6);
}
static void end_picture(void) { brightness(); vita2d_end_drawing(); vita2d_swap_buffers(); g_frame++; }
static int outside(const float m[16], const float lo[3], const float hi[3]) {
    int out[5] = {0};
    for (int i = 0; i < 8; i++) {
        const float x = i & 1 ? hi[0] : lo[0], y = i & 2 ? hi[1] : lo[1], z = i & 4 ? hi[2] : lo[2];
        const float cx = m[0] * x + m[4] * y + m[8] * z + m[12], cy = m[1] * x + m[5] * y + m[9] * z + m[13], cw = m[3] * x + m[7] * y + m[11] * z + m[15];
        out[0] += cx < -cw; out[1] += cx > cw; out[2] += cy < -cw; out[3] += cy > cw; out[4] += cw < 0;
    }
    for (int k = 0; k < 5; k++) if (out[k] == 8) return 1;
    return 0;
}
static void view_projection(const rx_camera* c, float m[16]) { /* as the SHIELD viewer: from the game camera's own basis */
    const float f = 1.0f / tanf(c->fov * 0.5f), aspect = 960.0f / 544.0f;
    const float n = c->near_plane > 0.1f ? c->near_plane : 0.5f, fr = c->far_plane > n + 10 ? c->far_plane : 4000.0f;
    const float a = (fr + n) / (fr - n), b = -2 * fr * n / (fr - n);
    float t[3] = {0}; for (int k = 0; k < 3; k++) { t[0] -= c->right[k] * c->position[k]; t[1] -= c->up[k] * c->position[k]; t[2] -= c->forward[k] * c->position[k]; }
    for (int k = 0; k < 4; k++) { const float r = k < 3 ? c->right[k] : t[0], u = k < 3 ? c->up[k] : t[1], w = k < 3 ? c->forward[k] : t[2]; m[k * 4] = r * f / aspect; m[k * 4 + 1] = u * f; m[k * 4 + 2] = w * a + (k == 3 ? b : 0); m[k * 4 + 3] = w; }
}

/* ---- the ground: squares of 32 x 32 cells, their cells 1, 2 or 4 samples wide near the camera; whole tiles at 8 and 16 beyond ---- */
#define G 33
#define SLOTS 72
#define RIM(n) ((n) * (n) + 4 * (n))
typedef struct { int size, c, r; uint32_t used, built; uint8_t change; float lo, hi; pack_vert* v; } square;
static square g_sq[SLOTS]; static rx_terrain_info g_ti; static int g_n, g_tile, g_builds; 
static uint16_t* g_gi[3]; static uint32_t g_gn[3]; static const int GRID[3] = {33, 17, 9};
static square* g_far[2];
/* The renderer's own copy of the heights: 16 bits each, in video memory. The game's thread writes what changed after a step and moves
 * the count of the 32 x 32 squares it lies in; the drawing reads. */
static uint16_t* g_h; static float g_h0, g_hs; static volatile uint8_t g_change[128 * 128];
static pool* g_here = &g_ram; /* where the ground is kept, and which core tells its heights: the event's, or the lot's */
static __typeof__(rx_vita_terrain)* g_terrain = rx_vita_terrain; static __typeof__(rx_session_terrain_heights)* g_heights = rx_session_terrain_heights;
static void heights_copy(struct rx_session* s, int x0, int z0, int x1, int z1) {
    static float h[2048 * 32]; if (x0 < 0) x0 = 0; if (z0 < 0) z0 = 0; if (x1 > g_n) x1 = g_n; if (z1 > g_n) z1 = g_n; if (x1 <= x0 || z1 <= z0) return;
    const float to = 1 / g_hs;
    for (int z = z0; z < z1; z += 32) {
        const int n = z1 - z < 32 ? z1 - z : 32, w = x1 - x0; if (g_heights(s, h, x0, z, w, n)) return;
        for (int r = 0; r < n; r++) { uint16_t* o = g_h + (z + r) * g_n + x0; for (int c = 0; c < w; c++) { const float v = (h[r * w + c] - g_h0) * to; o[c] = v < 0 ? 0 : v > 65535 ? 65535 : (uint16_t)(v + 0.5f); } }
    }
    __sync_synchronize();
    for (int z = (z0 ? z0 - 1 : 0) >> 5; z <= (z1 - 1) >> 5; z++) for (int x = (x0 ? x0 - 1 : 0) >> 5; x <= (x1 - 1) >> 5; x++) g_change[z * 128 + x]++;
}
static int heights_setup(struct rx_session* s) {
    int32_t rect[4]; if (g_terrain(s, &g_ti, rect)) { say("no terrain"); return 0; }
    g_n = g_ti.samples; if (g_n > 2048 || !(g_h = gpu(g_here, g_n * g_n * 2))) { say("ground of %d samples does not fit", g_n); return 0; }
    float lo = 1e9f, hi = -1e9f; static float h[2048];
    for (int z = 0; z < g_n; z += 8) { g_heights(s, h, 0, z, g_n, 1); for (int x = 0; x < g_n; x++) { if (h[x] < lo) lo = h[x]; if (h[x] > hi) hi = h[x]; } }
    g_h0 = lo - 24; g_hs = (hi - lo + 48) / 65535; heights_copy(s, 0, 0, g_n, g_n); return 1;
}
static void grid_indices(int k) {
    const int n = GRID[k]; uint16_t* o = gpu(g_here, ((n - 1) * (n - 1) + 4 * (n - 1)) * 12); uint16_t* s = o;
    for (int r = 0; r < n - 1; r++) for (int c = 0; c < n - 1; c++) { const int a = r * n + c; const uint16_t q[6] = {a, a + 1, a + n, a + 1, a + n + 1, a + n}; memcpy(o, q, 12); o += 6; }
    for (int e = 0; e < 4; e++) for (int j = 0; j < n - 1; j++) { /* the skirt that hides the cracks between squares of different detail */
        const int a = e == 0 ? j : e == 1 ? (n - 1) * n + j : e == 2 ? j * n : j * n + n - 1, b = e < 2 ? a + 1 : a + n, d = n * n + e * n + j;
        const uint16_t q[6] = {a, b, d, b, d + 1, d}; memcpy(o, q, 12); o += 6;
    }
    g_gi[k] = s; g_gn[k] = o - s;
}
static void square_fill(square* q, int n) { /* q->size samples across, n vertices */
    const int step = q->size / (n - 1), sp1 = q->size + 1;
    const int w = q->c + sp1 > g_n ? g_n - q->c : sp1, d = q->r + sp1 > g_n ? g_n - q->r : sp1;
    q->change = g_change[(q->r >> 5) * 128 + (q->c >> 5)]; __sync_synchronize(); const uint16_t* h = g_h + q->r * g_n + q->c;
    static pack_vert v[RIM(G)]; q->lo = 1e9f; q->hi = -1e9f;
    const float per = (float)H.tiles / (g_n - 1); const int tc = q->c / g_tile, tr = q->r / g_tile;
    for (int r = 0; r < n; r++) for (int c = 0; c < n; c++) {
        const int x = c * step < w ? c * step : w - 1, z = r * step < d ? r * step : d - 1; pack_vert* o = &v[r * n + c];
        o->p[0] = g_ti.min_x + (q->c + x) * g_ti.spacing; o->p[1] = g_h0 + h[z * g_n + x] * g_hs; o->p[2] = g_ti.max_z - (q->r + z) * g_ti.spacing;
        o->uv[0] = (q->c + x) * per - tc; o->uv[1] = (q->r + z) * per - tr; o->c = (uint32_t)(c * 65535 / (n - 1)) | (uint32_t)(r * 65535 / (n - 1)) << 16; /* the place in a picture of this square alone (app/dirt.inc) */
        if (o->p[1] < q->lo) q->lo = o->p[1]; if (o->p[1] > q->hi) q->hi = o->p[1];
    }
    for (int e = 0; e < 4; e++) for (int j = 0; j < n; j++) { pack_vert* o = &v[n * n + e * n + j]; *o = v[e == 0 ? j : e == 1 ? (n - 1) * n + j : e == 2 ? j * n : j * n + n - 1]; o->p[1] -= 0.6f * step + 0.2f; }
    memcpy(q->v, v, RIM(n) * sizeof *v); q->built = g_frame; g_builds++;
}
static int square_out(const square* q, const float vp[16]) {
    const float lo[3] = {q->v[0].p[0], q->lo - 5, g_ti.max_z - (q->r + q->size) * g_ti.spacing}, hi[3] = {g_ti.min_x + (q->c + q->size) * g_ti.spacing, q->hi, g_ti.max_z - q->r * g_ti.spacing};
    return outside(vp, lo, hi);
}
static void square_draw(const square* q, int k, const float vp[16]) {
    if (square_out(q, vp)) return;
    sceGxmSetFragmentTexture(g_ctx, 0, &g_tex[g_tiles[q->r / g_tile * H.tiles + q->c / g_tile]]);
    draw(0, vp, q->v, g_gi[k], g_gn[k]);
}
static int ground_setup(void) { /* 0: no memory */
    for (int k = 0; k < 3; k++) grid_indices(k);
    g_tile = (g_n + (int)H.tiles - 1) / H.tiles;
    pack_vert* v = gpu(g_here, SLOTS * RIM(G) * sizeof *v); if (!v) return 0; for (int i = 0; i < SLOTS; i++) g_sq[i].v = v + i * RIM(G);
    for (int k = 0; k < 2; k++) {
        const int n = GRID[k + 1], nt = H.tiles * H.tiles; v = gpu(g_here, nt * RIM(n) * sizeof *v); if (!v) return 0; g_far[k] = calloc(nt, sizeof(square)); if (!g_far[k]) return 0;
        for (int t = 0; t < nt; t++) { square* q = &g_far[k][t]; q->size = g_tile; q->c = t % H.tiles * g_tile; q->r = t / H.tiles * g_tile; q->v = v + t * RIM(n); square_fill(q, n); }
    }
    return 1;
}
static square* near_square(int size, int c, int r) {
    square *q = NULL, *old = NULL;
    for (int i = 0; i < SLOTS; i++) { square* e = &g_sq[i]; if (e->size == size && e->c == c && e->r == r) { if (!q || e->built > q->built) q = e; } else if (e->used + 3 < g_frame && (!old || e->used < old->used)) old = e; }
    /* the finest squares are made afresh where the bike dug ruts, one a picture */
    static uint32_t fresh; const int stale = q && size == 32 && g_frame - q->built > 6 && q->change != g_change[(r >> 5) * 128 + (c >> 5)] && fresh != g_frame;
    if ((!q || stale) && old) { if (stale) fresh = g_frame, q->size = 0; q = old; q->size = size; q->c = c; q->r = r; square_fill(q, G); }
    if (q) q->used = g_frame;
    return q;
}
static int sharp_square(const square* q, const float vp[16], const float eye[3]); /* app/dirt.inc */
static void ground_node(int size, int c, int r, const float vp[16], const float eye[3]) {
    const float x0 = g_ti.min_x + c * g_ti.spacing, z1 = g_ti.max_z - r * g_ti.spacing, w = size * g_ti.spacing;
    const float dx = fmaxf(fmaxf(x0 - eye[0], eye[0] - x0 - w), 0), dz = fmaxf(fmaxf(z1 - w - eye[2], eye[2] - z1), 0), d = sqrtf(dx * dx + dz * dz);
    if (size == g_tile) {
        const int t = r / g_tile * H.tiles + c / g_tile; const square* f = &g_far[0][t];
        const float lo[3] = {x0, f->lo - 10, z1 - w}, hi[3] = {x0 + w, f->hi + 10, z1}; if (outside(vp, lo, hi)) return;
        if (d > 700) { square_draw(&g_far[1][t], 2, vp); return; }
        if (d > 300) { square_draw(f, 1, vp); return; }
    }
    if ((size == 128 && d < 120) || (size == 64 && d < 45)) { for (int i = 0; i < 4; i++) ground_node(size / 2, c + (i & 1) * size / 2, r + (i >> 1) * size / 2, vp, eye); return; }
    const square* q = near_square(size, c, r); if (q && !(size == 32 && sharp_square(q, vp, eye))) square_draw(q, 0, vp);
}
static void ground_draw(const float vp[16], const float eye[3]) {
    sceGxmSetFragmentProgram(g_ctx, g_fsolid);
    for (uint32_t t = 0; t < H.tiles * H.tiles; t++) ground_node(g_tile, t % H.tiles * g_tile, t / H.tiles * g_tile, vp, eye);
}

/* another place's ground comes next */
static void ground_forget(void) { free(g_far[0]); free(g_far[1]); g_far[0] = g_far[1] = NULL; memset(g_sq, 0, sizeof g_sq); memset((void*)g_change, 0, sizeof g_change); g_h = NULL; g_n = 0; }

/* ---- scenery ---- */
static float g_eye[3];
typedef struct { const mesh* m; float vp[16]; } item;
static item g_items[1200]; static int g_nitem;
static void add(const mesh* m, const float vp[16]) { if (g_nitem < 1200) { g_items[g_nitem].m = m; memcpy(g_items[g_nitem++].vp, vp, 64); } }
/* the props that are not where the pack has them: knocked over, hidden or put out by the game (the blocks that change after the first lap), the start gate */
#define MOVED 400
typedef struct { int16_t prop, shown; float m[16]; } moved;
static int16_t* over;
static void scenery_draw(const moved* live, int nlive, const float vp[16]) {
    if (!over && !(over = calloc(H.nprop + 1, 2))) return; for (int i = 0; i < nlive; i++) over[live[i].prop] = i + 1;
    g_nitem = 0; const mesh* sky = NULL;
    for (uint32_t k = 0; k < H.nmesh; k++) {
        const mesh* m = &g_mesh[k]; if (m->m.kind == MESH_SKY) { sky = m; continue; } if (m->m.set >= 0) continue;
        const float dx = fmaxf(fmaxf(m->m.lo[0] - g_eye[0], g_eye[0] - m->m.hi[0]), 0), dz = fmaxf(fmaxf(m->m.lo[2] - g_eye[2], g_eye[2] - m->m.hi[2]), 0), d2 = dx * dx + dz * dz;
        if (d2 < m->m.from * m->m.from || d2 >= m->m.until * m->m.until || outside(vp, m->m.lo, m->m.hi)) continue;
        add(m, vp);
    }
    for (uint32_t k = 0; k < H.nprop; k++) {
        const pack_prop* p = &g_prop[k]; const float* w = p->m; int shown = 1;
        if (over[k]) { const moved* o = &live[over[k] - 1]; w = o->m; shown = o->shown; over[k] = 0; }
        const float dx = w[12] - g_eye[0], dz = w[14] - g_eye[2], d = sqrtf(dx * dx + dz * dz); if (!shown || d > p->draw) continue;
        const float lo[3] = {w[12] - p->radius, w[13] - p->radius, w[14] - p->radius}, hi[3] = {w[12] + p->radius, w[13] + p->radius, w[14] + p->radius}; if (outside(vp, lo, hi)) continue;
        float m[16]; mul(w, vp, m);
        for (uint32_t j = 0; j < H.nmesh; j++) if (g_mesh[j].m.set == p->set && d >= g_mesh[j].m.from && d < g_mesh[j].m.until) add(&g_mesh[j], m);
    }
    sceGxmSetFragmentProgram(g_ctx, g_fsolid);
    for (int k = 0; k < g_nitem; k++) if (g_items[k].m->m.kind == MESH_SOLID) { sceGxmSetFragmentTexture(g_ctx, 0, &g_tex[g_items[k].m->m.tex]); draw(0, g_items[k].vp, g_items[k].m->v, g_items[k].m->i, g_items[k].m->m.ni); }
    if (sky) { float at[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, g_eye[0], g_eye[1], g_eye[2], 1}, m[16]; mul(at, vp, m); for (int k = 0; k < 4; k++) m[k * 4 + 2] = m[k * 4 + 3] * 0.99999f; sceGxmSetFragmentTexture(g_ctx, 0, &g_tex[sky->m.tex]); draw(0, m, sky->v, sky->i, sky->m.ni); }
    depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 0); sceGxmSetFragmentProgram(g_ctx, g_flight);
    for (int k = 0; k < g_nitem; k++) if (g_items[k].m->m.kind == MESH_SOLID && g_items[k].m->m.lit) draw(1, g_items[k].vp, g_items[k].m->v, g_items[k].m->i, g_items[k].m->m.ni);
    depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1);
}
static void see_through_draw(void) { /* fences, nets, glass: after everything solid */
    depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 0);
    for (int k = 0; k < g_nitem; k++) { const mesh* m = g_items[k].m; if (m->m.kind == MESH_SOLID) continue; tinted(m->m.kind == MESH_ADD ? g_fadd : g_fcut, m->tint); sceGxmSetFragmentTexture(g_ctx, 0, &g_tex[m->m.tex]); draw(0, g_items[k].vp, m->v, m->i, m->m.ni); }
    depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1);
}

#include "body.inc"
static body g_me;

/* ---- the shade under the bike and the dirt off its rear wheel, as the SHIELD viewer has them: together one draw of at most 225 triangles ---- */
#define CLODS 64
#define EXTRA_VERTS (33 + CLODS * 3 + 33 * 6)
static pack_vert* g_extra[3]; static uint16_t* g_extra_i;
static float ground_at(float x, float z) {
    const float c = fminf(fmaxf((x - g_ti.min_x) / g_ti.spacing, 0), g_n - 1.001f), r = fminf(fmaxf((g_ti.max_z - z) / g_ti.spacing, 0), g_n - 1.001f);
    const int ci = (int)c, ri = (int)r; const float u = c - ci, w = r - ri; const uint16_t* h = g_h + ri * g_n + ci;
    return g_h0 + g_hs * ((h[0] * (1 - u) + h[1] * u) * (1 - w) + (h[g_n] * (1 - u) + h[g_n + 1] * u) * w);
}
static int extras_setup(void) {
    for (int k = 0; k < 3; k++) if (!(g_extra[k] = gpu(&g_ram, EXTRA_VERTS * sizeof(pack_vert)))) return 0;
    uint16_t* o = g_extra_i = gpu(&g_ram, (16 * 9 + CLODS * 3) * 2); if (!o) return 0;
    for (int i = 0; i < 16; i++) { const int a = 1 + i, b = 1 + (i + 1) % 16, t[9] = {0, a, b, a, a + 16, b, b, a + 16, b + 16}; for (int k = 0; k < 9; k++) *o++ = t[k]; }
    for (int i = 0; i < CLODS * 3; i++) *o++ = 33 + i;
    return 1;
}
/* a dark oval on the ground under a bike, ATV, buggy or truck (as long and wide as it is), weaker the higher it is; 0 when it is too high */
static int shade(const float root[16], const body_set* b, pack_vert* v) {
    float fx = root[8], fz = root[10]; const float fl = sqrtf(fx * fx + fz * fz), x = root[12], z = root[14]; if (fl < 0.1f) return 0; fx /= fl; fz /= fl;
    const float strength = 0.55f * fminf(fmaxf(1 - (root[13] - ground_at(x, z) - (b ? -0.5f - b->floor : 1.5f)) / 20.0f, 0), 1); if (!g_set.bike_shadow || strength < 0.02f) return 0;
    static float ring[16][2]; if (!ring[0][0]) for (int i = 0; i < 16; i++) { ring[i][0] = cosf(i * (6.2831853f / 16)); ring[i][1] = sinf(i * (6.2831853f / 16)); }
    const float lng = b ? b->zmax * 1.18f : 4, wide = b && !b->is_mx ? b->xmax * 1.15f : 1.8f;
    for (int i = 0; i < 33; i++) {
        const int r = !i ? 0 : i < 17 ? 1 : 2; const float s = r == 0 ? 0 : r == 1 ? 0.6f : 1, a = ring[(i + 15) & 15][0] * s * lng, c = ring[(i + 15) & 15][1] * s * wide, px = x + fx * a + fz * c, pz = z + fz * a - fx * c;
        const pack_vert o = {{px, ground_at(px, pz) + 0.12f, pz}, {0, 0}, (uint32_t)(255 * strength * (r == 2 ? 0 : r == 1 ? 0.75f : 1)) << 24}; v[i] = o;
    }
    return 1;
}
static void extras_draw(const float root[16], const float velocity[3], float roost, float dt, const float vp[16]) {
    pack_vert* v = g_extra[g_frame % 3]; float fx = root[8], fz = root[10]; const float fl = sqrtf(fx * fx + fz * fz), x = root[12], z = root[14]; if (fl < 0.1f) return; fx /= fl; fz /= fl;
    int first = 16 * 9, n = 0;
    if (shade(root, g_me.bike, v)) first = 0, n = 16 * 9;
    if (g_set.dirt) {
        static struct { float p[3], v[3], age, size; } d[CLODS]; static int next, ready; static float owed; static uint32_t seed = 1; if (!ready) for (ready = 1, next = 0; next < CLODS; next++) d[next].age = 9; next %= CLODS;
        #define RND() ((seed = seed * 1664525u + 1013904223u) >> 16 & 255) * (1 / 255.0f)
        if (roost > 0.1f) for (owed += (CLODS / 0.7f) * roost * dt; owed >= 1; owed -= 1, next = (next + 1) % CLODS) {
            const float side = RND() * 2 - 1, up = RND(), back = RND(), px = x - fx * 2.4f + fz * side * 0.25f, pz = z - fz * 2.4f - fx * side * 0.25f;
            d[next].p[0] = px; d[next].p[1] = ground_at(px, pz) + 0.25f; d[next].p[2] = pz; d[next].age = 0; d[next].size = 0.022f + 0.038f * RND();
            d[next].v[0] = 0.75f * velocity[0] - fx * (6 + 12 * back) + fz * side * 5; d[next].v[1] = 6 + 12 * up * roost; d[next].v[2] = 0.75f * velocity[2] - fz * (6 + 12 * back) - fx * side * 5;
        }
        const float rl = 1 / sqrtf(vp[0] * vp[0] + vp[4] * vp[4] + vp[8] * vp[8]), ul = 1 / sqrtf(vp[1] * vp[1] + vp[5] * vp[5] + vp[9] * vp[9]); pack_vert* o = v + 33; int m = 0;
        for (int i = 0; i < CLODS; i++) {
            if (d[i].age > 0.7f) continue; d[i].age += dt; d[i].v[1] -= 32 * dt; for (int k = 0; k < 3; k++) d[i].p[k] += d[i].v[k] * dt;
            static const float corner[3][2] = {{-1, -0.7f}, {1, -0.5f}, {0, 1}}; const float r = d[i].size * rl, u = d[i].size * ul; const uint32_t s = i % 5 * 9, colour = 0xff000000u | (38 + s / 2) << 16 | (55 + s * 3 / 4) << 8 | (74 + s);
            for (int j = 0; j < 3; j++) { pack_vert q = {{0}, {0, 0}, colour}; for (int k = 0; k < 3; k++) q.p[k] = d[i].p[k] + vp[4 * k] * r * corner[j][0] + vp[4 * k + 1] * u * corner[j][1]; *o++ = q; } m++;
        }
        n += m * 3;
    }
    if (n) { depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 0); sceGxmSetFragmentProgram(g_ctx, g_fshade); draw(1, vp, v, g_extra_i + first, n); depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1); }
}

/* ---- the bike and rider standing in the menus ---- */
static body g_shown_body; static gfx_shown g_shown;
static int g_show_asked; /* there is one to show, or on its way */
static int show_now(void) {
    static uint8_t* mem; static const uint32_t size = 14 << 20; if (!mem && !(mem = gpu(&g_vram, size))) return 0; const double t = now_ms();
    vita2d_wait_rendering_done(); body_free(&g_shown_body); g_show_pool.at = mem; g_show_pool.left = size; if (B.have) { memset(B.have, 0, B.h.ntex + MADE_TEX); if (!K.on) body_made_none(); } memset(&g_shown, 0, sizeof g_shown);
    if (!body_load(&g_shown_body, &K.now, 0, &g_show_pool)) { body_free(&g_shown_body); g_show_asked = 0; return 0; }
    static float rest[96][16]; static body_set bike; const body_set* s = g_shown_body.bike;
    if (s) { bike = *s; g_shown_body.bike = s = &bike; /* the reader writes over the made ones */ if (s->nodes <= 96) body_in(s->rest, rest, s->nodes * 64, NULL, 0); g_shown.bike_nodes = s->nodes <= 96 ? s->nodes : 0; g_shown.bike_rest = rest; g_shown.is_mx = s->is_mx; g_shown.bike_floor = s->floor; g_shown.bike_xmax = s->xmax; g_shown.bike_zmax = s->zmax; }
    for (int k = 0; k < g_shown_body.n; k++) if (g_shown_body.p[k].d.rider) g_shown.riders++; else g_shown.bikes++;
    g_shown.rider_nodes = B.h.nodes; g_shown.rider_rest = B.rest; g_shown.rider_name = B.name; g_shown.rider_parent = B.parent; g_shown.rider_floor = g_shown_body.rider_floor;
    say("shown: %d bike and %d rider pieces, %u KB, %.0f ms; %u reads of %u KB, %d kept of %u KB", g_shown.bikes, g_shown.riders, (unsigned)((size - g_show_pool.left) >> 10), now_ms() - t, (unsigned)K.reads, (unsigned)(K.read >> 10), K.n, (unsigned)(K.bytes >> 10)); K.reads = K.read = 0; return 1;
}
static void show_start(void) { K.now = K.want; if (!K.on) { show_now(); return; } __atomic_store_n(&K.state, 1, __ATOMIC_RELEASE); sceKernelSignalSema(K.go, 1); }
/* the one before stands until this one has been read */
int gfx_show(const body_choice* c) {
    keep_open(); if (g_show_asked && !memcmp(&K.want, c, sizeof *c)) return 1; K.want = *c; g_show_asked = 1; if (!K.state) show_start(); return 1;
}
/* once a picture */
static void show_tick(void) { if (__atomic_load_n(&K.state, __ATOMIC_ACQUIRE) != 2) return; K.state = 0; if (memcmp(&K.want, &K.now, sizeof K.now)) show_start(); else show_now(); }
/* the reader ends, and all it kept goes */
static void show_end(void) {
    if (K.on) { K.quit = 1; sceKernelSignalSema(K.go, 1); sceKernelWaitThreadEnd(K.thread, NULL, NULL); sceKernelDeleteThread(K.thread); sceKernelDeleteSema(K.go); }
    for (int i = 0; i < 2; i++) if (K.file[i] > 0) sceIoClose(K.file[i]); for (int i = 0; i < K.n; i++) free(K.k[i].d); K.n = 0; free(g_several); g_several = NULL; if (B.f) fclose(B.f); if (B.parts) fclose(B.parts); B.f = B.parts = NULL;
}
static void show_rest(void) { while (__atomic_load_n(&K.state, __ATOMIC_ACQUIRE) == 1) sceKernelDelayThread(2000); }
const gfx_shown* gfx_facts(void) { return &g_shown; }
void gfx_body(const float (*bike)[16], int nb, const float (*rider)[16], int nr, const float vp[16], const float lamp[4]) {
    if (!g_shown_body.n) return; memcpy(g_lamp, lamp, sizeof g_lamp); g_gain = 1; depth(SCE_GXM_DEPTH_FUNC_LESS_EQUAL, 1); body_draw(&g_shown_body, bike, nb, rider, nr, vp);
}
/* a track is on the card when its pack and the game's own database of it are */
int gfx_track_here(const char* level) {
    static char all[96][64]; static int n = -1;
    if (n < 0) { n = 0; const SceUID d = sceIoDopen(DIR "tracks"); SceIoDirent e; memset(&e, 0, sizeof e); while (d >= 0 && n < 96 && sceIoDread(d, &e) > 0) { char* c = strstr(e.d_name, ".pack"); if (c && !c[5]) { char* k = strrchr(e.d_name, '-'); if (k) *k = 0; snprintf(all[n++], 64, "%s", e.d_name); } memset(&e, 0, sizeof e); } if (d >= 0) sceIoDclose(d); say("%d track packs", n); }
    for (int i = 0; i < n; i++) if (!strcasecmp(all[i], level)) { char p[200]; snprintf(p, sizeof p, DIR "game/Database/%s.dx9.database", all[i]); FILE* f = fopen(p, "rb"); if (f) { fclose(f); return 1; } }
    return 0;
}

static void screenshot_as(const char* name) {
    vita2d_wait_rendering_done(); for (int i = 0; i < 4; i++) sceDisplayWaitVblankStart();
    SceDisplayFrameBuf f = {sizeof f}; if (sceDisplayGetFrameBuf(&f, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0) return;
    FILE* o = fopen(name, "wb"); for (int r = 0; o && r < 544; r++) fwrite((uint32_t*)f.base + r * f.pitch, 4, 960, o); if (o) fclose(o);
}
static void screenshot(void) { screenshot_as(DIR "shot.raw"); }
/* ux0:data/reflex/script (testing): buttons one after another, U D L R, A cross, B circle, T square, M triangle, S start; . waits half a second, ! waits 2.5 s so that run.sh can take a picture, Q ends, ^ waits for the lot's "Begin Event", * for the results, 1 to 9 is the place a career race is counted with. What is left goes on in the next process */
static char g_script[512]; static int g_script_at = -1, g_shots; static volatile int g_script_a, g_script_gas, g_script_ready, g_script_over, g_script_area, g_script_fast, g_script_place; /* G: throttle held from here on, steering by itself */
static void script_read(void) { FILE* f = fopen(DIR "script", "r"); if (f) { g_script[fread(g_script, 1, 500, f)] = 0; fclose(f); g_script_at = 0; } }
static void script_keep(void) { if (g_script_at < 0) return; FILE* f = fopen(DIR "script", "w"); if (f) { fputs(g_script + g_script_at, f); fclose(f); } }
static int scripted(void) { return g_script_at >= 0 && g_script[0]; } /* a script plays alone: on the Mac a controller held for another game reaches the emulator too */
static unsigned script_step(void) {
    static double when; if (g_script_at >= 0 && g_script[g_script_at] == '@' && g_script_area) when = 0; static int drawn; drawn++; if (g_script_at < 0 || now_ms() < when || drawn < 25) return 0; const char c = g_script[g_script_at]; if (!c || (c == '^' && !g_script_ready) || (c == '*' && !g_script_over) || (c == '@' && !g_script_area)) return 0; g_script_at++; drawn = 0; /* half a second is also 25 pictures: a slow start must not swallow a key */ if (c >= '1' && c <= '9') g_script_place = c - '0'; if (c == 'F') g_script_fast ^= 1; when = now_ms() + (c == '@' ? 50 : 500);
    static const char k[] = "UDLRABTMS"; const char* p = c > 32 ? strchr(k, c) : NULL; g_script_a = c == 'A'; if (c == 'G') g_script_gas = !g_script_gas; if (p) return 1u << (p - k);
    if (c == '!') { say("shot %d", g_shots++); when += 2000; }
    if (c == 'Q') { say("end"); sceKernelExitProcess(0); } return 0;
}
static unsigned menu_keys(void) { /* what went down since the last call */
    static unsigned was = ~0u; SceCtrlData c; memset(&c, 128, sizeof c); c.buttons = 0; if (!scripted()) sceCtrlPeekBufferPositive(0, &c, 1);
    const unsigned b = c.buttons, now = (b & SCE_CTRL_UP || c.ly < 48 ? UI_UP : 0) | (b & SCE_CTRL_DOWN || c.ly > 208 ? UI_DOWN : 0) | (b & SCE_CTRL_LEFT || c.lx < 48 ? UI_LEFT : 0) | (b & SCE_CTRL_RIGHT || c.lx > 208 ? UI_RIGHT : 0)
        | (b & SCE_CTRL_CROSS ? UI_ACCEPT : 0) | (b & SCE_CTRL_CIRCLE ? UI_BACK : 0) | (b & SCE_CTRL_SQUARE ? UI_TOGGLE : 0) | (b & SCE_CTRL_TRIANGLE ? UI_MISC : 0) | (b & SCE_CTRL_START ? UI_START : 0);
    const unsigned down = now & ~was; was = now; return down | script_step();
}
static jmp_buf g_again; static int soft_race(void);
/* a fresh start of this program, with all the memory: the race, or back to the menus. The race after the menus goes on in the same one when it can (soft.inc) */
static void sharp_end(void); /* app/dirt.inc */
static void go_to(int race) {
    if (race) { g_choice.go = 1; FILE* f = fopen(DIR "choice.bin", "wb"); if (f) { fwrite(&g_choice, sizeof g_choice, 1, f); fwrite(g_cells, sizeof *g_cells, g_choice.ncells, f); fclose(f); } }
    else { FILE* f = fopen(DIR "at_menu", "w"); if (f) fclose(f); } /* no title page again */
    sharp_end(); script_keep(); if (race) { if (soft_race()) longjmp(g_again, 1); sound_close(); } say(race ? "to the race" : "to the menus"); if (g_log) fclose(g_log); vita2d_wait_rendering_done(); sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL); sceKernelExitProcess(0);
}
static void read_pad(rx_pad* p) {
    SceCtrlData c; memset(p, 0, sizeof *p); memset(&c, 128, sizeof c); c.buttons = 0; if (!scripted()) sceCtrlPeekBufferPositive(0, &c, 1);
    static const struct { uint32_t vita; uint16_t x; } map[] = {{SCE_CTRL_UP, 1}, {SCE_CTRL_DOWN, 2}, {SCE_CTRL_LEFT, 4}, {SCE_CTRL_RIGHT, 8}, {SCE_CTRL_SELECT, 0x20}, {SCE_CTRL_CROSS, 0x1000}, {SCE_CTRL_CIRCLE, 0x2000}, {SCE_CTRL_SQUARE, 0x4000}, {SCE_CTRL_TRIANGLE, 0x8000}};
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++) if (c.buttons & map[i].vita) p->buttons |= map[i].x;
    p->right_trigger = c.buttons & SCE_CTRL_RTRIGGER ? 255 : 0; p->left_trigger = c.buttons & SCE_CTRL_LTRIGGER ? 255 : 0;
    if (g_script_a) p->buttons |= 0x1000; 
    #define AX(v) (int16_t)((v) == 128 ? 0 : ((v) - 128) * 32767 / 128)
    p->lx = AX(c.lx); p->ly = -AX(c.ly); p->rx = AX(c.rx); p->ry = -AX(c.ry);
}

/* loading is one long call: keeps the Vita from going to sleep meanwhile */
static int awake(SceSize n, void* a) { for (;;) { sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND); sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_OLED_DIMMING); sceKernelDelayThread(5000000); } return 0; }
static vita2d_pgf* g_font;
static void note_small(const char* t) { if (g_font) vita2d_pgf_draw_text(g_font, 280, 512, 0xffa0a0a0, 0.7f, t); }
static void text(int x, int y, float size, const char* t) { if (g_font) vita2d_pgf_draw_text(g_font, x, y, 0xffffffff, size, t); }

/* ---- the game, on a core of its own. It hands over a picture's worth of state after every step (three buffers: one being written, one
 * waiting, one being drawn), so neither side waits for the other. Only this thread calls into the session. ---- */
typedef struct { float bike[96][16], rider[96][16]; int nb, nr, nl, state; moved live[MOVED]; rx_camera cam; rx_bike_state b; float roost; ui_hud hud; float fade[4], clock; int intro, wrecked, inside; } shot; /* clock: 60ths of a second since the race began */
static shot g_shot[3]; static int g_wait = 1; static volatile int g_ready, g_failed, g_quit; static volatile float g_bar; static float g_secs, g_as_slow = 1; /* auto's second number: this many times slower, to stand in for a real Vita in an emulator */
static void slower(double since) { if (g_as_slow > 1) { const double until = since + (now_ms() - since) * g_as_slow; while (now_ms() < until) sceKernelDelayThread(100); } } static uint32_t g_fpscr;
extern uint32_t rx_stage_us[16], (*rx_stage_clock)(void), rx_texels; /* faster.py */
static const char* const STAGE[] = {"ruts", "crash", "rider", "bike", "scene", "camera", "race", "solver", "engine"};
#define STAGES (sizeof STAGE / sizeof *STAGE)
static uint32_t stage_clock(void) { return (uint32_t)sceKernelGetProcessTimeWide(); }
static uint32_t g_stage_sum[STAGES], g_slow[STAGES], g_slow_texels, g_slow_steps; static volatile uint32_t g_game_us; /* game time gone by */
static volatile uint32_t g_steps, g_step_us, g_step_worst; /* totals since the start; the worst since the drawing side cleared it */
static float g_clock;
#include "riders.inc"
static float way_off(float x, float z) { /* how far that is from the race's line; from the middle of the world where there is none */
    if (!A.line || !A.h.points) return sqrtf(x * x + z * z); float best = 1e12f; for (uint32_t i = 0; i < A.h.points; i++) { const float dx = A.line[i][0] - x, dz = A.line[i][2] - z, d = dx * dx + dz * dz; if (d < best) best = d; } return sqrtf(best);
}
static int pack_part(void);
#include "medals.inc"
#include "party.inc"
#include "replay.inc"
#include "race.inc"
#include "guard_watch.inc"
#include "dirt.inc"
int rx_vita_gate(struct rx_session* s, float out[16]); extern int rx_vita_zone;
static int props_moved(struct rx_session* s, moved* out) {
    static rx_prop* now; static int16_t* at; static uint8_t* off; static float (*was)[16]; static int cap, gate[8], ngate; static float unrest[16]; int n = 0;
    if (!cap) {
        cap = rx_session_props(s, NULL, 0); if (cap <= 0) { cap = 0; return parts_hidden(s, out, 0); } /* a Free Ride has none of its own, but the challenges' things in the pack still have to be hidden */ now = malloc(cap * sizeof *now); at = malloc(cap * 2); off = calloc(cap, 1); was = calloc(cap, 64); if (!now || !at || !off || !was) { say("no room for %d props", cap); g_failed = 1; return 0; }
        const int have = rx_session_props(s, now, cap); int lost = 0; for (int i = 0; i < cap; i++) { at[i] = -1; for (uint32_t k = 0; i < have && k < H.nprop; k++) if (g_prop[k].entity == now[i].entity_id && (g_prop[k].gate < PART_FREE || g_prop[k].gate - PART_FREE == pack_part())) { at[i] = k; break; } lost += at[i] < 0; }
        for (uint32_t k = 0; k < H.nprop; k++) if (g_prop[k].gate == 1 && ngate < 8) gate[ngate++] = k; float r[16]; if (!ngate || !rx_vita_gate(s, r)) ngate = 0;
        else { /* the inverse of its place at rest: a turn and a shift */ for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) unrest[i * 4 + j] = r[j * 4 + i]; for (int j = 0; j < 3; j++) unrest[12 + j] = -(r[12] * unrest[j] + r[13] * unrest[4 + j] + r[14] * unrest[8 + j]); unrest[15] = 1; }
        say("%d props can move, %d of them not in the pack; %d gate pieces", have, lost, ngate);
    }
    const int have = rx_session_props(s, now, cap);
    for (int i = 0; i < have && i < cap; i++) {
        if (at[i] < 0) continue; const pack_prop* p = &g_prop[at[i]]; const float* m = now[i].matrix;
        if (memcmp(m, was[i], 64)) { memcpy(was[i], m, 64); off[i] = 0; for (int j = 0; j < 16; j++) if (fabsf(m[j] - p->m[j]) > 0.002f) { off[i] = 1; break; } }
        if ((off[i] || !(now[i].flags & 1)) && n < MOVED - 8) { out[n].prop = at[i]; out[n].shown = now[i].flags & 1; memcpy(out[n++].m, m, 64); }
    }
    static int told; if (n == MOVED - 8 && !told++) say("more than %d props moved", n);
    float g[16], t[16]; if (ngate && rx_vita_gate(s, g)) { mul(g, unrest, t); for (int i = 0; i < ngate; i++) { out[n].prop = gate[i]; out[n].shown = 1; mul(t, g_prop[gate[i]].m, out[n++].m); } }
    return parts_hidden(s, out, n);
}
static float g_sound_dt; static volatile uint32_t g_sound_us; unsigned ev_bytes(void);
static void hand_over(struct rx_session* s, int* mine) {
    shot* o = &g_shot[*mine]; o->state = rx_session_get_state(s); o->nb = rx_session_bike_pose(s, o->bike[0], 96); o->nr = rx_session_rider_pose(s, o->rider[0], 96);
    o->nl = props_moved(s, o->live); rx_session_camera(s, &o->cam); o->inside = !g_in_intro && rx_session_first_person_view(s); rx_session_bike(s, &o->b);
    rx_onboard_state on; o->clock = g_clock; memset(&on, 0, sizeof on); o->roost = !rx_session_onboard_state(s, &on) && on.valid && !on.wrecked && on.contacts_valid && on.rear_grounded ? fminf(fmaxf(o->b.inputs[0], 0), 1) * fminf(fmaxf(o->b.speed / 20.0f, 0.35f), 1) : 0; o->wrecked = on.valid && on.wrecked;
    int32_t r[4]; rx_terrain_info ti; if (!rx_vita_terrain(s, &ti, r)) heights_copy(s, r[0], r[1], r[2], r[3]);
    const int nb = o->nb, nr = o->nr; race_read(s, o); if (RP.on == 2) { static int asked; if (!asked++) { rx_vehicle_info v; memset(&v, 0, sizeof v); rx_session_vehicle_info(s, -1, &v); T.kind = v.type; say("replay: vehicle kind %d", v.type); } tape_put(o); } if (g_online && nb > 0 && nr > 0) { static double told; if (now_ms() - told > 95) { told = now_ms(); net_state(o->hud.laps_done, A.me, o->bike, o->rider); } }
    { const uint32_t t = stage_clock(); sound_race(s, g_sound_dt, &o->cam, nr ? o->rider[0] + 12 : NULL); g_sound_us += stage_clock() - t; }
    *mine = __atomic_exchange_n(&g_wait, *mine | 4, __ATOMIC_ACQ_REL) & 3;
}
/* testing (script key G): rides itself along the race line */
static void self_ride(struct rx_session* s, rx_pad* pad, int tick) {
    static float line[4096 * 3], at[96 * 16], was[2]; static int stuck, resetting; static int16_t steer; static uint8_t gas = 255;
    if (party_ride_self(s, pad, tick)) return;
    if (tick % 4 == 0 && rx_session_bike_pose(s, at, 96) > 0) {
        int n = rx_session_race_line(s, line, 4096);
        if (!strcmp(g_choice.ev.activity, "WaypointRace")) { /* there the next gate, wherever it is */
            static rx_compass_state c; static int was_at = -9; memset(&c, 0, sizeof c); c.size = sizeof c; c.version = RX_COMPASS_API_VERSION; if (!rx_session_compass(s, &c) && c.valid) { if (c.waypoint_gate != was_at) say("self: gate %d behind us, %d marks, finished %d", was_at = c.waypoint_gate, c.count, c.waypoint_finished); for (int i = 0; i < (int)c.count && i < RX_COMPASS_MARKS; i++) if (c.marks[i].type == RX_COMPASS_GATE && c.marks[i].index == c.waypoint_gate + 1) { memcpy(line, c.marks[i].pos, 12); n = 1; } }
        }
        for (int i = 0; i < n; i++) { const float dx = line[3 * i] - at[12], dz = line[3 * i + 2] - at[14]; if (n > 1 && dx * dx + dz * dz < 1600) continue; const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]), x = turn * 45000; steer = x > 32000 ? 32000 : x < -32000 ? -32000 : x; gas = fabsf(turn) < 0.4f ? 230 : 110; break; }
        static int ram = -1; g_chase = ram > 0; if (ram < 0) { FILE* f = fopen(DIR "ram", "r"); ram = f != NULL; if (f) fclose(f); } /* testing: at the other player instead */
        if (ram && g_online && A.n) { const float *b = A.v[0].bike, dx = b[12] - at[12], dz = b[14] - at[14]; if (dx * dx + dz * dz < 90000) { const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]), x = turn * 45000; steer = x > 32000 ? 32000 : x < -32000 ? -32000 : x; gas = fabsf(turn) < 0.4f ? 200 : 45; } }
        if (tick % 360 == 0) { const float dx = at[12] - was[0], dz = at[14] - was[1]; stuck = rx_session_get_state(s) == RX_SESSION_RACING && dx * dx + dz * dz < 64; if (stuck) resetting = 30; was[0] = at[12]; was[1] = at[14]; }
    }
    pad->lx = steer; pad->right_trigger = gas; if (resetting) resetting--, pad->buttons |= 0x20;
}
/* Options' first person view and camera distance; the picture only: the race and what it hears keep the original camera */
static rx_camera inside_eye(const shot* o) {
    rx_camera c = o->cam; if (!o->inside) return c;
    if (g_set.inside_view) c.fov = fminf(fmaxf(c.fov + g_set.inside_view * 0.01745329f, 0.5f), 2.1f);
    if (g_set.rigid) { /* up is up: no leaning to the side. Straight up or down there is no side, so it goes back to the original's there; upside down it stays upside down */
        const float *f = c.forward, h = sqrtf(f[0] * f[0] + f[2] * f[2]); float r[3] = {f[2], 0, -f[0]}, w = fminf(fmaxf((h - 0.1f) * 5, 0), 1), n = 0; if (h > 1e-4f) { const float s = (r[0] * c.right[0] + r[2] * c.right[2] < 0 ? -1 : 1) / h; for (int i = 0; i < 3; i++) r[i] = r[i] * s * w + c.right[i] * (1 - w), n += r[i] * r[i]; n = sqrtf(n); }
        if (n > 0.01f) { const float a[3] = {f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0]}, s = (a[0] * c.up[0] + a[1] * c.up[1] + a[2] * c.up[2] < 0 ? -1 : 1) / n; for (int i = 0; i < 3; i++) c.right[i] = r[i] / n, c.up[i] = a[i] * s; }
    }
    for (int i = 0; i < 3; i++) c.position[i] -= c.forward[i] * g_set.inside_back * 0.1f;
    return c;
}
/* what starts up while the menus are on the screen (soft.inc) */
static struct { volatile int on, up, used, art_done, art_ok, go, failed; pthread_t event, lot, art; track_art a; } g_pre;
#define PRE_SET(x, v) __atomic_store_n(&g_pre.x, v, __ATOMIC_RELEASE)
#define PRE_GET(x) __atomic_load_n(&g_pre.x, __ATOMIC_ACQUIRE)
static void pre_up(void); /* behind the menus' reader and the network, which share their processors */ static void pre_behind(void) { if (g_pre.on) sceKernelChangeThreadPriority(sceKernelGetThreadId(), 180); }
static void pre_wait(void) { if (!g_pre.on) return; while (!PRE_GET(go)) sceKernelDelayThread(2000); sceKernelChangeThreadPriority(sceKernelGetThreadId(), 160); } /* the cores' threads: until the race is chosen */
#include "lot.inc"
/* Options' driving camera: the setting into the race, and back when the camera button has changed it */
static void camera_choice(struct rx_session* s, int tick) {
    static int now = -1; const int want = g_set.camera, state = rx_session_get_state(s); if (tick % 15 || (state != RX_SESSION_RACING && (state != RX_SESSION_COUNTDOWN || g_in_intro))) return;
    if (want != now) { if (!rx_session_set_driving_camera(s, want)) { now = want; RP.camera = want + 1; say("driving camera %d at step %d, state %d", want, tick, state); } return; }
    int32_t v; if (!rx_session_ui_setting(s, "DrivingCamera", 0, 0, &v) && v != now && v >= 0 && v < 4) g_set.camera = now = v, say("driving camera %d at step %d, state %d: the camera button", now, tick, state);
}
static void* game(void* unused) {
    g_loader_id = sceKernelGetThreadId();
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_1); __asm__ volatile("vmsr fpscr, %0" ::"r"(g_fpscr));
    int mine = 0; if (g_lot.on) rx_vita_leaving = lot_no_event; pre_behind(); struct rx_session* s = rx_session_create(DIR "game"); rx_vita_leaving = NULL; if (s) lot_event_begun(); /* before anything is told to it: the lot's core shares what both have alike */ if (g_pre.on) { say("preload: the event's core %s after %.1f s", s ? "is up" : "failed", now_ms() / 1000); if (!s) PRE_SET(failed, 1); else pre_up(); pre_wait(); } rx_event_spec ev; rx_session_event_default(&ev); static rx_camera cam; const ev_choice* c = &g_choice.ev;
    snprintf(ev.location, sizeof ev.location, "%s", c->level); snprintf(ev.event_type, sizeof ev.event_type, "%s", c->activity); snprintf(ev.duration_type, sizeof ev.duration_type, "%s", c->duration_type); g_reads_from = g_reads; g_bar = 0.35f;
    ev.event_type_id = c->type_id; ev.location_id = c->location_id; ev.track_id = c->track_id; ev.duration = c->duration; ev.vehicle_class = c->vehicle_class; ev.riders = 1; ev.ai_difficulty = 0;
    if (!s) { files_say("when the core could not start"); say("no session: %s", rx_session_last_error(NULL)); goto fail; }
    if (RP.on) rx_vita_seed(RP.h.seed); medals_begin(s, &ev); if (g_choice.ncells && rx_session_profile_import(s, g_cells, g_choice.ncells)) say("profile not taken: %s", rx_session_last_error(s));
    if (c->equip && rx_session_set_vehicle(s, c->vehicle_owner, c->vehicle_id)) say("vehicle not set");
    rx_vita_spare = 1;
    if (rx_session_replay_begin_event(s, &g_replay)) say("no replay host: %s", rx_session_last_error(s));
    rx_vita_mode = format() == SERIES_ELIMINATOR ? 5 : format() == SERIES_OVERTAKE ? 6 : format() == SERIES_OUTRUN ? 8 : 0; rx_vita_others = rx_vita_mode ? A.all : 0; party_open();
    if (rx_session_event_load(s, &ev)) { say("event: %s", rx_session_last_error(s)); goto fail; }
    say("event loaded after %.1f s, %u reads", now_ms() / 1000, (unsigned)g_reads); files_say("then");
    g_bar = 0.6f; rx_trim = 21; rx_trim_early = 17 | 32;
    for (int i = 0; i < 4000 && !g_quit; i++) {
        const int state = rx_session_get_state(s); if (state == RX_SESSION_RACING || (!g_secs && state == RX_SESSION_COUNTDOWN && !rx_session_camera(s, &cam))) break;
        if (g_slow_card) sceKernelDelayThread(g_slow_card); replay_confirm(s); if (rx_session_advance_dt(s, 1 / 60.0f)) { say("start: %s", rx_session_last_error(s)); goto fail; }
        g_bar = 0.6f + 0.35f * (i < 1100 ? i / 1100.0f : 1);
    }
    say("started, state %d, after %.1f s", rx_session_get_state(s), now_ms() / 1000); lot_event_loaded(); if (g_quit) return NULL;
    if (!heights_setup(s)) goto fail;
    { const double t = now_ms(); sound_race_open(s, c->level, c->activity); say("sounds: %u KB after %.0f ms", ev_bytes() >> 10, now_ms() - t); } hand_over(s, &mine); g_ready = 1; g_loader_id = 0; rx_stage_clock = stage_clock;
    while (g_online && net_go() == NET_WAIT && !g_quit) sceKernelDelayThread(5000); /* until everyone stands at the gate */
    double last = now_ms(), owed = 0; int held = 1; rx_pad pad[4]; memset(pad, 0, sizeof pad);
    for (int tick = 0; !g_quit;) {
        /* a step moves the game on by 1/60 s; when the last one took longer than that, by the time that really passed (as the original does
         * at a lower frame rate: its physics runs at a fixed 133 Hz inside), so the race stays in real time down to 15 steps a second */
        if ((g_hold && !g_online) || (RP.on == 2 && tape_waits())) { sound_pause(1); sound_idle(0.01f); sceKernelDelayThread(10000); last = now_ms(); held = 1; continue; } /* the pause menu is up */
        sound_pause(0); const double t0 = now_ms(), one = 1000 / 60.0; owed += t0 - last; last = t0; if (owed > 4 * one) owed = 4 * one;
        if ((g_script_fast || RP.fast || T.time < T.want) && owed < one) owed = one; /* F: as fast as it goes */
        if (owed < one) { sceKernelDelayThread((SceUInt)((one - owed) * 1000) + 50); continue; }
        float fdt = (float)((owed > 1.25 * one ? owed : one) / 1000); int skip = 0; float at[3] = {0}; { static rx_bike_state b; if (RP.on && !rx_session_bike(s, &b)) memcpy(at, b.position[0], 12); }
        if (RP.on == 2) { if (RP.done || RP.wrong || !replay_next(s, &fdt, pad, &skip, at)) { RP.done = 1; sceKernelDelayThread(10000); last = now_ms(); continue; } if (skip) rx_session_skip_scenario(s); T.time += fdt; }
        const double dt = fdt * 1000.0; owed -= dt; if (owed < -4 * one) owed = 0;
        if (RP.on == 2) ; else if (g_secs) { pad[0].right_trigger = 255; pad[0].lx = (int16_t)(12000 * sinf(tick * 6.2831853f / 240)); } else if (g_after || g_hold || g_medals.after || (ride_part() && !g_medals.released)) memset(pad, 0, sizeof pad); else { read_pad(&pad[0]); if (g_script_gas) self_ride(s, &pad[0], tick); }
        const int x = pad[0].buttons & 0x1000; if (RP.on != 2 && x && !held && !g_online && rx_session_get_state(s) == RX_SESSION_COUNTDOWN) rx_session_skip_scenario(s), skip = 1; held = x != 0; if (RP.on == 2) g_left.due = 0; else camera_choice(s, tick); const int bumped = __atomic_load_n(&g_bump.due, __ATOMIC_ACQUIRE), left = __atomic_load_n(&g_left.due, __ATOMIC_ACQUIRE); replay_keep(fdt, &pad[0], skip, bumped, left, at);
        memset(rx_stage_us, 0, sizeof rx_stage_us); rx_texels = 0;
        if (g_clock || rx_session_get_state(s) == RX_SESSION_RACING) g_clock += dt * 0.06f; if (bumped) { rx_session_bump(s, g_bump.dv, g_bump.crash); __atomic_store_n(&g_bump.due, 0, __ATOMIC_RELEASE); }
        if (left) { rx_vita_left(s, g_left.left, g_left.out); g_left.due = 0; }
        { static const solid_core solids = {rx_session_solids, rx_session_body, rx_session_solid_body, rx_session_solid_like, rx_session_solid_hit, rx_session_bike_pose}; static uint32_t steps; if (rx_session_get_state(s) == RX_SESSION_RACING) solids_step(&solids, s, 0, steps++); }
        rx_session_set_input(s, NULL, pad, 1); replay_confirm(s); rx_vita_party_step(s); if (rx_session_advance_dt(s, fdt)) { say("step %d: %s", tick, rx_session_last_error(s)); goto fail; }
        g_sound_dt = dt / 1000; party_after(s, g_sound_dt); slower(t0); hand_over(s, &mine); tick++; g_game_us += (uint32_t)(dt * 1000);
        const uint32_t us = (uint32_t)((now_ms() - t0) * 1000); g_step_us += us; g_steps++; g_slow_steps += us > 16667;
        for (unsigned k = 0; k < STAGES; k++) g_stage_sum[k] += rx_stage_us[k];
        if (us > g_step_worst) { g_step_worst = us; memcpy(g_slow, rx_stage_us, sizeof g_slow); g_slow_texels = rx_texels; }
    }
    medals_keep(s); return NULL;
fail: g_failed = 1; lot_event_begun(); return NULL;
}

static void choice_out(const ev_choice* e) {
    ui_choice_out(e, &g_choice); static rx_profile_cell cells[16384]; g_choice.ncells = events_profile_cells(cells, 16384); g_cells = cells;
}
/* The bubble's own picture (start.pal: 256 colours, then 960 x 544) on the screen until the title page is ready */
static vita2d_texture* g_start;
static void start_picture(void) {
    static const char* const back[] = {DIR "at_menu", DIR "at_replays", DIR "career_won", DIR "event"}; SceIoStat st; for (int i = 0; i < 4; i++) if (sceIoGetstat(back[i], &st) >= 0) return; /* from a race */
    FILE* f = fopen("app0:start.pal", "rb"); if (!f) return; g_start = vita2d_create_empty_texture_format(960, 544, SCE_GXM_TEXTURE_FORMAT_P8_ABGR);
    int ok = g_start && fread(vita2d_texture_get_palette(g_start), 1, 1024, f) == 1024; const unsigned row = ok ? vita2d_texture_get_stride(g_start) : 0; uint8_t* d = ok ? vita2d_texture_get_datap(g_start) : NULL;
    static uint8_t line[960]; for (int y = 0; ok && y < 544; y++) { ok = fread(line, 1, 960, f) == 960; memcpy(d + y * row, line, 960); } fclose(f);
    if (ok) { vita2d_start_drawing(); vita2d_clear_screen(); vita2d_draw_texture(g_start, 0, 0); vita2d_end_drawing(); vita2d_swap_buffers(); say("start picture after %.0f ms", now_ms()); }
}
static void start_picture_free(void) { if (g_start) { vita2d_wait_rendering_done(); vita2d_free_texture(g_start); g_start = NULL; } }

#include "soft.inc"
/* the front end, until an event is chosen */
static void menus(void) {
    FILE* b = fopen(DIR "at_menu", "r"); if (b) { fclose(b); sceIoRemove(DIR "at_menu"); ui_start_at_menu(); }
    if ((b = fopen(DIR "at_replays", "r"))) { fclose(b); sceIoRemove(DIR "at_replays"); ui_start_at_replays(); }
    int won = 0, place = 0; b = fopen(DIR "career_won", "r"); if (b) { if (fscanf(b, "%d %d", &won, &place) == 2) ui_start_at_career(won, place); fclose(b); }
    events_unlock(g_set.everything); double t = now_ms(); if (!ui_load("", 960, 544)) { say("the menus' files cannot be read (ui.pack)"); return; }
    sceIoRemove(DIR "career_won"); /* it is in the profile now */
    say("menus ready after %.0f ms; pictures %u KB", now_ms() - t, (unsigned)(g_vram.total >> 10));
    pre_begin();
    FILE* e = fopen(DIR "event", "r"); if (e) { fclose(e); ev_choice ev; if (ui_event_from_file("", DIR "event", &ev)) { FILE* k = fopen(DIR "ai_skill", "r"); if (k) { fscanf(k, "%d %d %d", &ev.ai_skill, &ev.vehicle_class, &ev.duration); fclose(k); } choice_out(&ev); go_to(1); } }
    start_picture_free(); double last = now_ms(), cpu = 0; int n = 0;
    for (;;) {
        const unsigned keys = menu_keys(); const double t0 = now_ms(); const float dt = fminf((t0 - last) / 1000, 0.1f); last = t0;
        const uint32_t r0 = g_reads, b0 = g_read_bytes; show_tick(); begin_picture(); const int r = ui_frame(keys, dt); static int slow; if (now_ms() - t0 > 60 && slow < 40) slow++, say("menu: %.1f ms for one picture (keys %x), %u reads of %u KB", now_ms() - t0, keys, (unsigned)(g_reads - r0), (unsigned)((g_read_bytes - b0) >> 10)); sound_idle(dt); cpu += now_ms() - t0; brightness(); vita2d_end_drawing(); vita2d_swap_buffers(); g_frame++;
        if (++n == 300) { say("menu picture %.2f ms, heap free %u MB, %d corners' room; sounds %u KB, mixing %.2f ms (worst %.2f), %d started", cpu / n, (unsigned)(heap_free() >> 20), g_room_at, ev_bytes() >> 10, snd_us / 1000.0 / (snd_blocks + 1), snd_worst / 1000.0, sound_events_played); n = 0; cpu = 0; }
        if (r == UI_QUIT) { sceIoRemove(DIR "preloading"); sceKernelExitProcess(0); }
        if (r == UI_RACE && ui_replay()) { if (replay_choose(ui_replay())) { begin_picture(); ui_loading(); end_picture(); net_stop(); show_rest(); go_to(1); } }
        else if (r == UI_RACE) { begin_picture(); ui_loading(); end_picture(); choice_out(ui_choice()); net_stop(); show_rest(); go_to(1); }
    }
}

int main(void) {
#ifdef CHECKED
    void checked_main(void); checked_main();
#endif
    const SceUID tick_thread = sceKernelCreateThread("awake", awake, 0x10000100, 0x1000, 0, 0, NULL); if (tick_thread >= 0) sceKernelStartThread(tick_thread, 0, NULL);
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0);
    scePowerSetArmClockFrequency(444); scePowerSetBusClockFrequency(222); scePowerSetGpuClockFrequency(222);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE); setenv("RX_JOB_THREADS", "0", 1);
soft_first(); vita2d_init_advanced(1 << 20); vita2d_set_clear_color(0xff000000); g_ctx = vita2d_get_context(); g_font = vita2d_load_default_pgf(); script_read();
    int again = 0; if (setjmp(g_again)) { again = 1; vita2d_set_clear_color(0xff000000); script_read(); say("%s", g_soft_said); }
    FILE* a = fopen(DIR "choice.bin", "rb"); int race = a && fread(&g_choice, sizeof g_choice, 1, a) == 1 && g_choice.magic == CHOICE_MAGIC && g_choice.go;
    if (race) { g_cells = malloc((g_choice.ncells + 1) * sizeof *g_cells); race = g_cells && fread(g_cells, sizeof *g_cells, g_choice.ncells, a) == g_choice.ncells; } if (a) fclose(a);
    if (race) { if (!again) g_log_name = DIR "view.txt", sceIoRemove(DIR "view-before.txt"), sceIoRename(DIR "view.txt", DIR "view-before.txt"); /* what a crash left is there for one more race */ const uint32_t no = 0; a = fopen(DIR "choice.bin", "r+b"); if (a) { fseek(a, offsetof(choice_file, go), SEEK_SET); fwrite(&no, 4, 1, a); fclose(a); } } /* asked for once: whatever happens, the next start is the menus */
    if (!race) soft_begin(), net_wake(), start_picture(); /* the network's module while there is room for it */
    settings_read(DIR "settings.txt"); int want_lot = g_set.lot; /* apart: the setting itself is saved from the pause menu */ a = fopen(DIR "auto", "r"); if (a) { fclose(a); want_lot = 0; } if (again) want_lot = 1; else if (!race) sound_in_heap = g_set.lot && g_set.preload; { FILE* l = fopen(DIR "less", "r"); int v = 0, m = 0, u = 0, h = 0; void* b; if (l) { int any = 0; fscanf(l, "%d %d %d %d %d %d %d", &v, &m, &g_heap_left, &u, &h, &g_jitter, &any); if (any) g_lot_least = 0; fclose(l); if (race && u) sceKernelAllocMemBlock("less", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, u << 20, NULL); for (; race && h > 0; h--) if (!(b = malloc(1 << 20)) || !memset(b, 1, 1 << 20)) break; if (race && v) sceKernelAllocMemBlock("less", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, v << 20, NULL); if (race && m) sceKernelAllocMemBlock("less", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, m << 20, NULL); } } /* testing: so many MB of video memory and of the memory apart are taken */
    files_limit(); memory_say("at the start"); if (race) guard_loading(); if (g_fell && race) want_lot = 0, g_lot_why = "Practice lot: left out, the last loading failed"; if (g_fell > 1 && race) g_art_after += 12u << 20; if (race && want_lot && !again && !lot_room()) want_lot = 0; if (again) sound_volumes(&g_set.sound); if (g_set.sound.on && !sound_open(DIR "sound/", &g_set.sound)) say("no sound: its files are missing (sound/)"); if (!race) { sound_first(); say("menu music from %.0f ms on", now_ms()); } if ((!again && !programs()) || !room_setup()) { say("no drawing programs"); goto stop; }
    if (!race) { menus(); goto stop; }
    a = fopen(DIR "auto", "r"); if (a) { if (fscanf(a, "%f %f", &g_secs, &g_as_slow) < 1) g_secs = 15; fclose(a); } a = fopen(DIR "slow", "r"); if (a) { fscanf(a, "%f", &g_as_slow); fclose(a); }
    g_ui = ui_load_race(&g_choice); bar(0); *g_said = 0; track_art track; const int lot = want_lot && lot_art(); memory_say("before the art");
    net_parts own = {g_choice.model, g_choice.nparts < 0 || g_choice.nparts > 32 ? 0 : g_choice.nparts}; memcpy(own.part, g_choice.part, sizeof own.part); gfx_parts(g_choice.look.vehicle, own.model, own.part, own.n);
    if (!body_load(&g_me, &g_choice.look, 0, &g_vram)) say("no bike or rider to draw"); { static uint8_t node[2][96]; const uint8_t* const p[2] = {node[0], node[1]}; int n[2] = {0}; online_nodes(&g_choice.look, node, n); g_online = net_race(DIR, APP_ID_TOO, NULL, &g_choice.look, &own, (const uint8_t**)p, n, say); }
    if (g_online) { online_line(&g_choice.ev); rx_vita_zone = net_slot(); ui_online(); say("a race of %d online, gate %d", g_online, rx_vita_zone); } else { replay_open(); if (RP.on == 2 && g_fell > 1) g_fell = 1; riders_open(&g_choice.ev); }
    if (g_online) g_art_after += (g_online - 1) * (3u << 19); /* the others': 0.3 to 0.8 MB each (body_need) */
    if (!lot && !pack_open(track_path(), &track, &g_vram, &g_ram, 1)) { if (!*g_said) say("cannot read all of the track's pack"); goto stop; }
    if (!extras_setup() || !party_art()) goto stop; if (!lot) { lot_room_free(); art_use(&track); }
    __asm__ volatile("vmrs %0, fpscr" : "=r"(g_fpscr)); pthread_t th; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 1 << 20); /* uses 76 KB (tools/checked.sh) */
    if (again) { th = g_pre.event; __atomic_store_n(&g_lot_up, 1, __ATOMIC_RELEASE); PRE_SET(go, 1); } else if (pthread_create(&th, &at, game, NULL)) { say("no thread for the game"); goto stop; }
    if (lot && !lot_ride(&track)) { say("cannot read all of the track's pack"); goto stop; } vita2d_set_clear_color(0xffd0b090);
    while (!g_ready && !g_failed) { bar(g_bar); sceKernelDelayThread(200000); }
    if (g_failed) goto stop;
    riders_start(); if (!ground_setup()) { say("no memory for the ground"); goto stop; } SceKernelFreeMemorySizeInfo left = {sizeof left}; sceKernelGetFreeMemorySize(&left); const struct mallinfo mi = mallinfo(); say("ready after %.1f s, state %d; free: main %d KB, video %d KB, heap %u KB; buffers %u KB, in main memory %u KB; %u points bent, %u still", now_ms() / 1000, g_shot[0].state, left.size_user >> 10, left.size_cdram >> 10, (unsigned)(((unsigned)_newlib_heap_size_user - mi.arena + mi.fordblks) >> 10), (unsigned)(g_ram.total >> 10), (unsigned)(g_spill.total >> 10), (unsigned)g_me.skins, (unsigned)g_me.stills);
    guard_start(); if (g_online) net_loaded();
    int mine = 2, draws = 0; char note[160] = ""; double began = now_ms(), n_began = began, logged = began, n_cpu = 0, n_ground = 0, n_body = 0, n_extra = 0, n_ui = 0, n_riders = 0, n_worst = 0, chip = 0, shown = began; int n_pics = 0; uint32_t s0 = g_steps, us0 = g_step_us, game0 = g_game_us, ls0 = s0, st0[STAGES] = {0}, slow0 = 0;
    for (;;) {
        for (int k = 0; k < 100 && !(__atomic_load_n(&g_wait, __ATOMIC_ACQUIRE) & 4) && !g_failed && !g_hold && !(RP.on == 2 && tape_waits()); k++) sceKernelDelayThread(500); /* nothing new to show yet */
        if (g_failed) goto stop;
        if (__atomic_load_n(&g_wait, __ATOMIC_ACQUIRE) & 4) mine = __atomic_exchange_n(&g_wait, mine, __ATOMIC_ACQ_REL) & 3;
        shot* o = &g_shot[mine]; if (RP.on == 2) o = tape_show(o); const int timed = n_pics == 5; if (timed) vita2d_wait_rendering_done(); /* one picture every 2 seconds is timed on the graphics chip */
        const double t1 = now_ms(); float vp[16]; const rx_camera eye = inside_eye(o); memcpy(g_eye, eye.position, 12); view_projection(&eye, vp); g_draws = g_tris = 0;
        online_load(NET_RIDERS, ~0u); guard_watch(); sharp_next(g_eye, o->b.position[0], o->b.velocity); begin_picture();
        { static int shots; if (shots != g_shots) { shots = g_shots; say("  at the shot: state %d, %d + %d bones, bike %.0f %.0f %.0f, rider %.0f %.0f %.0f, wrecked %d", o->state, o->nb, o->nr, o->bike[0][12], o->bike[0][13], o->bike[0][14], o->rider[0][12], o->rider[0][13], o->rider[0][14], o->wrecked); for (int i = 0; i < A.n; i++) say("  rider %d at %.0f %.0f %.0f, drawn %d", i, A.v[i].bike[12], A.v[i].bike[13], A.v[i].bike[14], A.v[i].shown); } }
        const double t2 = now_ms(); ground_draw(vp, g_eye); const double t3 = now_ms(); g_headless = o->inside ? g_set.inside_back ? 2 : 1 : 0; body_draw(&g_me, o->bike, o->nb, o->rider, o->nr, vp); g_headless = 0; const double tr = now_ms(); static int nr; nr = 0; if (g_online || o->state == RX_SESSION_COUNTDOWN || o->state == RX_SESSION_RACING) riders_pose(o, vp), nr = riders_draw(vp); const double t4 = now_ms(); n_riders += t4 - tr; party_who(o); party_props(o); party_lay(); scenery_draw(o->live, o->nl, vp);
        if (o->nb) { static double at; const double now = now_ms(); extras_draw(o->bike[0], o->b.velocity, o->roost, fminf(at ? (now - at) / 1000 : 0, 0.1f), vp); at = now; n_extra += now_ms() - now; }
        riders_shade(vp); see_through_draw(); party_draw_art(o, vp);
        const double tu = now_ms(); const int asked = race_ui(o); if (g_online && net_go() == NET_WAIT) ui_waiting("STR_WAITING_FOR_PLAYERS"); n_ui += now_ms() - tu; brightness();
        depth(SCE_GXM_DEPTH_FUNC_ALWAYS, 1); if (*note && g_set.show_speed) text(8, 24, 0.9f, note);
        slower(t1); vita2d_end_drawing(); const double t5 = now_ms(); if (timed) { vita2d_wait_rendering_done(); chip = now_ms() - t5; } vita2d_swap_buffers(); g_frame++;
        if (asked) { g_quit = 1; g_hold = 0; pthread_join(th, NULL); net_stop(); sound_close(); go_to(asked == 1 && !g_online); }
        const double t6 = now_ms(); if (t6 - shown > n_worst) n_worst = t6 - shown; shown = t6; n_cpu += t5 - t1; n_ground += t3 - t2; n_body += tr - t3; n_pics++; draws = g_draws;
        /* the last 2 seconds on the screen; every 10 seconds a line in view.txt */
        const double span = t6 - n_began;
        if (span >= 2000) {
            const uint32_t s1 = g_steps, us1 = g_step_us, game1 = g_game_us, n = s1 - s0;
            snprintf(note, sizeof note, "%.0f fps  speed %.0f%%  step %.1f  draw %.1f  gpu %.1f  worst %.0f", n_pics * 1000 / span, (game1 - game0) / 10.0 / span, n ? (us1 - us0) / 1000.0 / n : 0, n_cpu / n_pics, chip, n_worst);
            if (t6 - logged >= 10000 || g_secs) { say("%s | state %d, worst step %.1f, ground %.2f, body %.2f, shadow and dirt %.3f, display %.2f, riders %.2f (%d seen), draws %d, %d k triangles, at %.0f %.0f %.0f", note, o->state, g_step_worst / 1000.0, n_ground / n_pics, n_body / n_pics, n_extra / n_pics, n_ui / n_pics, n_riders / n_pics, nr, draws, g_tris / 1000, o->b.position[0][0], o->b.position[0][1], o->b.position[0][2]); 
                char l[400]; int at = 0; const uint32_t ln = s1 - ls0 ? s1 - ls0 : 1; for (unsigned k = 0; k < STAGES; k++) { const uint32_t v = g_stage_sum[k]; at += snprintf(l + at, sizeof l - at, " %s %.1f/%.1f", STAGE[k], (v - st0[k]) / 1000.0 / ln, g_slow[k] / 1000.0); st0[k] = v; }
                sharp_say();
                say("   steps over 16.7 ms: %u of %u; stages, mean/in the worst step:%s; %u points dug in it", (unsigned)(g_slow_steps - slow0), (unsigned)ln, l, (unsigned)g_slow_texels); { static uint32_t su, mu, mb; const uint32_t blocks = snd_blocks - mb ? snd_blocks - mb : 1; say("   sound: %.2f ms a step, mixing %.2f ms of every 11.6 (worst %.2f), %u voices at most, %u cut off", (g_sound_us - su) / 1000.0 / ln, (snd_us - mu) / 1000.0 / blocks, snd_worst / 1000.0, (unsigned)snd_most, (unsigned)snd_over); su = g_sound_us; mu = snd_us; mb = snd_blocks; snd_worst = 0; } slow0 = g_slow_steps; ls0 = s1; g_step_worst = 0; logged = now_ms(); }
            s0 = s1; us0 = us1; game0 = game1; n_cpu = n_ground = n_body = n_extra = n_ui = n_riders = n_worst = 0; n_pics = 0; n_began = shown = now_ms();
        }
        if (g_secs && now_ms() - began > g_secs * 1000) break;
    }
    g_quit = 1; pthread_join(th, NULL); screenshot(); *g_said = 0;
stop:
    if (race && !g_ready && RP.on != 2) guard_failed();
    if (race && !g_ready && g_fell < 2 && g_set.limit && !g_online && RP.on != 2) { say("again, with less"); vita2d_wait_rendering_done(); net_stop(); sound_close(); go_to(1); }
    { char why[256]; snprintf(why, sizeof why, "%s", g_said); say("end"); if (g_log) fclose(g_log);
      if (!g_secs) { vita2d_wait_rendering_done(); vita2d_start_drawing(); vita2d_clear_screen(); text(40, 240, 1, "Reflex stopped:"); text(40, 280, 1, why); vita2d_end_drawing(); vita2d_swap_buffers(); sceKernelDelayThread(20000000); } }
    sceKernelExitProcess(0); return 0;
}
