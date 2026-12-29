/* What the game's own drawing (app/, ui/, sound/) asks of the Vita, offered on a computer: vita.c does it with OpenGL, off the screen. Only what is used.
 * Forced in front of every one of those files (build.sh), so that their files and their clock are the ones chosen here too. */
#pragma once
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* ---- files: "ux0:data/reflex/..." is the folder of packs. Nothing is ever written there ---- */
extern char vita_data[1024]; extern int vita_talk;
FILE* vita_fopen(const char* path, const char* mode);
#ifndef VITA_C
#define fopen vita_fopen
#define remove(p) (-1)
#define rename(a, b) (-1)
#endif
/* ---- the clock: the film's, not the wall's ---- */
extern double vita_now; /* seconds */
typedef int SceUID; typedef unsigned SceUInt; typedef unsigned SceSize; typedef uint64_t SceKernelSysClock;
#define sceKernelGetProcessTimeWide() ((uint64_t)(vita_now * 1e6))
#define sceKernelGetSystemTimeWide() ((uint64_t)(vita_now * 1e6))
static inline int sceKernelGetProcessTime(SceKernelSysClock* c) { *c = sceKernelGetProcessTimeWide(); return 0; }
static inline int sceKernelDelayThread(SceUInt us) { return 0; }
/* ---- threads: there is one ---- */
typedef int (*SceKernelThreadEntry)(SceSize, void*);
enum { SCE_SEEK_SET }; static inline int sceIoRead(SceUID f, void* p, SceSize n) { return -1; } static inline int sceIoLseek32(SceUID f, int at, int from) { return -1; } /* the sharper dirt's thread, which never starts here */
static inline SceUID sceKernelCreateThread(const char* n, SceKernelThreadEntry e, int p, SceSize s, unsigned a, int c, const void* o) { return -1; }
static inline int sceKernelStartThread(SceUID t, SceSize n, void* p) { return -1; }
#define sceKernelGetThreadId() 0
#define sceKernelChangeThreadCpuAffinityMask(t, m) 0
#define sceKernelChangeThreadPriority(t, p) 0
#define sceKernelCreateSema(n, a, i, m, o) (-1)
#define sceKernelWaitSema(s, n, t) 0
#define sceKernelSignalSema(s, n) 0
#define sceKernelExitProcess(c) exit(c)
#define sceKernelPowerTick(x) 0
enum { SCE_KERNEL_CPU_MASK_USER_0 = 1, SCE_KERNEL_CPU_MASK_USER_1 = 2, SCE_KERNEL_CPU_MASK_USER_2 = 4, SCE_KERNEL_CPU_MASK_USER_ALL = 7 };
/* ---- memory ---- */
enum { SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW };
typedef struct { int size, size_user, size_cdram, size_phycont; } SceKernelFreeMemorySizeInfo;
SceUID sceKernelAllocMemBlock(const char* name, unsigned type, SceSize size, void* o); int sceKernelGetMemBlockBase(SceUID id, void** at); int sceKernelFreeMemBlock(SceUID id);
static inline int sceKernelGetFreeMemorySize(SceKernelFreeMemorySizeInfo* m) { m->size_user = m->size_cdram = 1 << 29; m->size_phycont = 1 << 25; return 0; } /* plenty: every picture at its full size */
struct mallinfo { size_t arena, uordblks, fordblks; }; static inline struct mallinfo mallinfo(void) { struct mallinfo m = {0}; return m; }
#define memalign(to, n) malloc(n) /* only the practice lot asks, which is not here */
struct _reent; typedef long vita_ssize;
#define _ssize_t vita_ssize
/* ---- files, the Vita's own calls ---- */
enum { SCE_O_RDONLY = 1 };
typedef struct { char d_name[256]; } SceIoDirent; typedef struct { int st_mode; int64_t st_size; } SceIoStat;
typedef struct { unsigned short year, month, day, hour, minute, second; unsigned microsecond; } SceDateTime;
typedef int SceMode; SceUID sceIoOpen(const char* p, int f, int m); int sceIoPread(SceUID f, void* d, SceSize n, int64_t at); SceUID sceIoDopen(const char* p); int sceIoDread(SceUID d, SceIoDirent* e); int sceIoDclose(SceUID d); int sceIoGetstat(const char* p, SceIoStat* s);
#define sceIoRemove(p) (-1)
#define sceIoRename(a, b) (-1)
#define sceIoMkdir(p, m) (-1)
#define sceRtcGetCurrentClockLocalTime(d) (-1)
/* ---- buttons: none is pressed ---- */
typedef struct { unsigned buttons; unsigned char lx, ly, rx, ry; } SceCtrlData;
enum { SCE_CTRL_SELECT = 1, SCE_CTRL_START = 8, SCE_CTRL_UP = 16, SCE_CTRL_RIGHT = 32, SCE_CTRL_DOWN = 64, SCE_CTRL_LEFT = 128, SCE_CTRL_LTRIGGER = 256, SCE_CTRL_RTRIGGER = 512, SCE_CTRL_TRIANGLE = 4096, SCE_CTRL_CIRCLE = 8192, SCE_CTRL_CROSS = 16384, SCE_CTRL_SQUARE = 32768, SCE_CTRL_MODE_ANALOG_WIDE = 1, SCE_CTRL_MODE_ANALOG = 1 };
static inline int sceCtrlPeekBufferPositive(int port, SceCtrlData* c, int n) { c->buttons = 0; c->lx = c->ly = c->rx = c->ry = 128; return 1; }
#define sceCtrlSetSamplingMode(m) 0
#define scePowerSetArmClockFrequency(x) 0
#define scePowerSetBusClockFrequency(x) 0
#define scePowerSetGpuClockFrequency(x) 0
#define sceAppMgrLoadExec(a, b, c) exit(1)
enum { SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND, SCE_KERNEL_POWER_TICK_DISABLE_OLED_DIMMING, SCE_DISPLAY_SETBUF_NEXTFRAME };
typedef struct { unsigned size; void* base; unsigned pitch; } SceDisplayFrameBuf;
#define sceDisplayWaitVblankStart() 0
#define sceDisplayGetFrameBuf(f, s) (-1)
/* ---- drawing ---- */
typedef enum { SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR, SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, SCE_GXM_TEXTURE_FORMAT_P8_ABGR } SceGxmTextureFormat;
typedef struct { unsigned gl; const uint8_t* data; int format, w, h, levels, linear, repeat; } SceGxmTexture; /* gl: made when first drawn with */
enum { SCE_GXM_TEXTURE_ADDR_REPEAT, SCE_GXM_TEXTURE_ADDR_CLAMP, SCE_GXM_TEXTURE_FILTER_LINEAR = 1, SCE_GXM_TEXTURE_MIP_FILTER_ENABLED = 1 };
static inline int vita_texture(SceGxmTexture* t, const void* d, int f, int w, int h, int l, int linear) { const SceGxmTexture n = {0, d, f, w, h, l, linear, 1}; *t = n; return 0; }
#define sceGxmTextureInitSwizzled(t, d, f, w, h, l) vita_texture(t, d, f, w, h, l, 0)
#define sceGxmTextureInitLinear(t, d, f, w, h, l) vita_texture(t, d, f, w, h, l, 1)
#define sceGxmTextureSetUAddrMode(t, m) ((t)->repeat = (m) == SCE_GXM_TEXTURE_ADDR_REPEAT)
#define sceGxmTextureSetVAddrMode(t, m) ((void)(m))
#define sceGxmTextureSetMinFilter(t, m) ((void)(m))
#define sceGxmTextureSetMagFilter(t, m) ((void)(m))
#define sceGxmTextureSetMipFilter(t, m) ((void)(m))
#define sceGxmMapMemory(b, n, a) 0
#define sceGxmUnmapMemory(b) 0
#define SCE_GXM_MEMORY_ATTRIB_RW 0
typedef struct { int kind; } SceGxmProgram; typedef int SceGxmProgramParameter; typedef const SceGxmProgram* SceGxmShaderPatcherId; typedef struct { int none; } SceGxmShaderPatcher; typedef struct { int none; } SceGxmContext;
typedef struct { int streamIndex, offset, format, componentCount, regIndex; } SceGxmVertexAttribute; typedef struct { int stride, indexSource; } SceGxmVertexStream;
enum { SCE_GXM_ATTRIBUTE_FORMAT_F32, SCE_GXM_ATTRIBUTE_FORMAT_U8N, SCE_GXM_ATTRIBUTE_FORMAT_U16N, SCE_GXM_INDEX_SOURCE_INDEX_16BIT = 0, SCE_GXM_COLOR_MASK_ALL = 15, SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4 = 0, SCE_GXM_MULTISAMPLE_NONE = 0, SCE_GXM_CULL_NONE = 0, SCE_GXM_PRIMITIVE_TRIANGLES = 0, SCE_GXM_INDEX_FORMAT_U16 = 0 };
enum { SCE_GXM_BLEND_FUNC_ADD, SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT }; enum { SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_SRC_ALPHA, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, SCE_GXM_BLEND_FACTOR_SRC_COLOR, SCE_GXM_BLEND_FACTOR_DST_COLOR };
enum { SCE_GXM_DEPTH_FUNC_LESS_EQUAL, SCE_GXM_DEPTH_FUNC_ALWAYS }; enum { SCE_GXM_DEPTH_WRITE_DISABLED, SCE_GXM_DEPTH_WRITE_ENABLED };
typedef struct { int colorMask, colorFunc, alphaFunc, colorSrc, colorDst, alphaSrc, alphaDst; } SceGxmBlendInfo;
typedef struct { int kind, two; } SceGxmVertexProgram; typedef struct { int kind, blends; SceGxmBlendInfo blend; } SceGxmFragmentProgram;
#define sceGxmShaderPatcherRegisterProgram(sp, p, id) (*(id) = (p), 0)
#define sceGxmProgramFindParameterByName(p, n) ((const SceGxmProgramParameter*)&(p)->kind)
#define sceGxmProgramParameterGetResourceIndex(p) 0
int sceGxmShaderPatcherCreateVertexProgram(SceGxmShaderPatcher* sp, SceGxmShaderPatcherId id, const SceGxmVertexAttribute* a, int na, const SceGxmVertexStream* s, int ns, SceGxmVertexProgram** out);
int sceGxmShaderPatcherCreateFragmentProgram(SceGxmShaderPatcher* sp, SceGxmShaderPatcherId id, int o, int m, const SceGxmBlendInfo* b, const SceGxmProgram* v, SceGxmFragmentProgram** out);
extern float vita_wvp[16], vita_tint[4]; extern const SceGxmVertexProgram* vita_vp; extern const SceGxmFragmentProgram* vita_fp; extern const SceGxmTexture* vita_tex; extern const void* vita_stream[2];
void vita_depth(int func, int write); /* -1: as it is */
#define sceGxmSetVertexProgram(c, p) (vita_vp = (p))
#define sceGxmSetFragmentProgram(c, p) (vita_fp = (p))
#define sceGxmSetFragmentTexture(c, u, t) (vita_tex = (t))
#define sceGxmReserveVertexDefaultUniformBuffer(c, u) (*(u) = vita_wvp)
#define sceGxmReserveFragmentDefaultUniformBuffer(c, u) (*(u) = vita_tint)
#define sceGxmSetUniformDataF(u, p, at, n, d) memcpy(u, d, (n) * 4)
#define sceGxmSetVertexStream(c, i, p) (vita_stream[i] = (p))
#define sceGxmSetFrontDepthFunc(c, f) vita_depth(f, -1)
#define sceGxmSetFrontDepthWriteEnable(c, w) vita_depth(-1, w)
#define sceGxmSetCullMode(c, m) ((void)0)
void vita_draw(const uint16_t* i, unsigned n);
#define sceGxmDraw(c, p, f, i, n) vita_draw(i, n)
/* ---- vita2d ---- */
typedef struct { int none; } vita2d_pgf; typedef struct { int none; } vita2d_texture;
#define vita2d_get_shader_patcher() NULL
#define vita2d_get_context() NULL
#define vita2d_init_advanced(n) 0
#define vita2d_load_default_pgf() NULL
#define vita2d_pgf_draw_text(f, x, y, c, s, t) 0
void vita2d_set_clear_color(unsigned c); void vita2d_start_drawing(void); void vita2d_clear_screen(void); void vita2d_end_drawing(void); void vita2d_swap_buffers(void);
#define vita2d_wait_rendering_done() 0
#define vita2d_draw_rectangle(x, y, w, h, c) ((void)0)
#define vita2d_create_empty_texture_format(w, h, f) NULL
#define vita2d_texture_get_palette(t) NULL
#define vita2d_texture_get_stride(t) 0
#define vita2d_texture_get_datap(t) NULL
#define vita2d_draw_texture(t, x, y) ((void)0)
#define vita2d_free_texture(t) ((void)0)
/* ---- and from render.c: the picture's size, and a finished picture, its lowest row first ---- */
int vita_open(int w, int h, int samples); /* 0: there is no OpenGL here; vita_why says more */
extern char vita_why[256];
int vita_nv12(void); /* after vita_open: pictures as films keep them; 0: not here, they stay as they were */
const uint8_t* vita_read(void); /* 4 bytes a point: the picture of two calls ago, NULL at the first two; after the last picture twice more, for the last two */
#ifndef VITA_SOFT /* what only the change from the menus to the race asks for (app/soft.inc) */
#define VITA_SOFT
#define _REENT ((struct _reent*)0)
static inline int sceKernelWaitThreadEnd(int t, int* a, unsigned* b) { return 0; } static inline int sceKernelDeleteThread(int t) { return 0; } static inline int sceKernelDeleteSema(int s) { return 0; } static inline int sceIoClose(int f) { return 0; }
#endif
