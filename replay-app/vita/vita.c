#include "vita.h"
#include <dirent.h>
#include <math.h>
#include <sys/stat.h>
char vita_data[1024], vita_why[256]; double vita_now; int vita_talk;
/* ---- files ---- */
static const char* in_data(const char* p, char* o, size_t n) { static const char D[] = "ux0:data/reflex/"; if (strncmp(p, D, sizeof D - 1)) return p; snprintf(o, n, "%s/%s", vita_data, p + sizeof D - 1); return o; }
FILE* vita_fopen(const char* path, const char* mode) {
    char b[1400]; if (mode[0] != 'r' || strchr(mode, '+')) { /* nothing is written, the program's own talk apart */
        if (vita_talk && strstr(path, "menu.txt")) return stderr;
#ifdef _WIN32
        return fopen("NUL", "wb");
#else
        return fopen("/dev/null", "wb");
#endif
    }
    in_data(path, b, sizeof b); FILE* f = fopen(b, "rb"); if (f || strncmp(path, "ux0:data/reflex/tracks/", 23)) return f;
    snprintf(b, sizeof b, "%s/ev/%s", vita_data, path + 23); return fopen(b, "rb"); /* build/packs has them there */
}
static FILE* g_file[8]; static DIR* g_dir[8];
SceUID sceIoOpen(const char* p, int f, int m) { for (int i = 0; i < 8; i++) if (!g_file[i]) return (g_file[i] = vita_fopen(p, "rb")) ? i : -1; return -1; }
int sceIoPread(SceUID f, void* d, SceSize n, int64_t at) { return fseek(g_file[f], (long)at, SEEK_SET) ? -1 : (int)fread(d, 1, n, g_file[f]); }
SceUID sceIoDopen(const char* p) { char b[1400]; for (int i = 0; i < 8; i++) if (!g_dir[i]) return (g_dir[i] = opendir(in_data(p, b, sizeof b))) ? i : -1; return -1; }
int sceIoDread(SceUID d, SceIoDirent* e) { struct dirent* x = readdir(g_dir[d]); if (!x) return 0; snprintf(e->d_name, sizeof e->d_name, "%s", x->d_name); return 1; }
int sceIoDclose(SceUID d) { closedir(g_dir[d]); g_dir[d] = NULL; return 0; }
int sceIoGetstat(const char* p, SceIoStat* s) { char b[1400]; struct stat st; return stat(in_data(p, b, sizeof b), &st) ? -1 : 0; }
/* ---- memory ---- */
static void* g_mem[1024];
SceUID sceKernelAllocMemBlock(const char* name, unsigned type, SceSize size, void* o) { for (int i = 0; i < 1024; i++) if (!g_mem[i]) return (g_mem[i] = calloc(1, size)) ? i : -1; return -1; }
int sceKernelGetMemBlockBase(SceUID id, void** at) { *at = g_mem[id]; return 0; }
int sceKernelFreeMemBlock(SceUID id) { free(g_mem[id]); g_mem[id] = NULL; return 0; }
/* ---- OpenGL 3.2 without a window ---- */
#define FAIL(...) return snprintf(vita_why, sizeof vita_why, __VA_ARGS__), 0
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
static int context(void) {
    const CGLPixelFormatAttribute a[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL3_Core, kCGLPFAAccelerated, kCGLPFAAllowOfflineRenderers, 0}, b[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL3_Core, 0};
    CGLPixelFormatObj f; GLint n; CGLContextObj c; if ((CGLChoosePixelFormat(a, &f, &n) || !f) && (CGLChoosePixelFormat(b, &f, &n) || !f)) FAIL("no OpenGL 3.2"); if (CGLCreateContext(f, NULL, &c)) FAIL("no OpenGL context"); return !CGLSetCurrentContext(c);
}
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#define ALL(X) X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource) X(PFNGLCOMPILESHADERPROC, glCompileShader) X(PFNGLGETSHADERIVPROC, glGetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) X(PFNGLLINKPROGRAMPROC, glLinkProgram) X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) X(PFNGLUSEPROGRAMPROC, glUseProgram) X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv) X(PFNGLUNIFORM4FVPROC, glUniform4fv) X(PFNGLGENBUFFERSPROC, glGenBuffers) X(PFNGLBINDBUFFERPROC, glBindBuffer) X(PFNGLBUFFERDATAPROC, glBufferData) X(PFNGLMAPBUFFERRANGEPROC, glMapBufferRange) X(PFNGLUNMAPBUFFERPROC, glUnmapBuffer) X(PFNGLFLUSHMAPPEDBUFFERRANGEPROC, glFlushMappedBufferRange) \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer) X(PFNGLCOMPRESSEDTEXIMAGE2DPROC, glCompressedTexImage2D) X(PFNGLBLENDEQUATIONPROC, glBlendEquation) X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate)
#define X(t, n) static t p_##n;
ALL(X)
#undef X
__declspec(dllexport) DWORD NvOptimusEnablement = 1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1; /* a laptop with two graphics chips takes the fast one */
static int context(void) {
    HWND w = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 16, 16, NULL, NULL, NULL, NULL); HDC d = GetDC(w); PIXELFORMATDESCRIPTOR p = {sizeof p, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL, PFD_TYPE_RGBA, 32};
    if (!w || !SetPixelFormat(d, ChoosePixelFormat(d, &p), &p)) FAIL("no OpenGL pixel format"); HGLRC c = wglCreateContext(d); if (!c || !wglMakeCurrent(d, c)) FAIL("no OpenGL context"); /* the driver's newest, with all of the old ones in it */
    typedef HGLRC(WINAPI * make_t)(HDC, HGLRC, const int*); const make_t make = (make_t)(void*)wglGetProcAddress("wglCreateContextAttribsARB"); /* 3.2 core, as on the Mac: some drivers give no more than 2.1 unasked */
    if (make) { const int want[] = {0x2091, 3, 0x2092, 2, 0x9126, 1, 0x2094, 2, 0}; HGLRC n = make(d, NULL, want); if (n && wglMakeCurrent(d, n)) wglDeleteContext(c); else wglMakeCurrent(d, c); }
    #define X(t, n) if (!(p_##n = (t)(void*)wglGetProcAddress(#n))) FAIL("the graphics driver has no %s (OpenGL 3.2 is needed)", #n);
    ALL(X)
    #undef X
    return 1;
}
#define glCreateShader p_glCreateShader
#define glShaderSource p_glShaderSource
#define glCompileShader p_glCompileShader
#define glGetShaderiv p_glGetShaderiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glCreateProgram p_glCreateProgram
#define glAttachShader p_glAttachShader
#define glBindAttribLocation p_glBindAttribLocation
#define glLinkProgram p_glLinkProgram
#define glGetProgramiv p_glGetProgramiv
#define glUseProgram p_glUseProgram
#define glGetUniformLocation p_glGetUniformLocation
#define glUniformMatrix4fv p_glUniformMatrix4fv
#define glUniform4fv p_glUniform4fv
#define glGenBuffers p_glGenBuffers
#define glBindBuffer p_glBindBuffer
#define glBufferData p_glBufferData
#define glMapBufferRange p_glMapBufferRange
#define glUnmapBuffer p_glUnmapBuffer
#define glFlushMappedBufferRange p_glFlushMappedBufferRange
#define glGenVertexArrays p_glGenVertexArrays
#define glBindVertexArray p_glBindVertexArray
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glVertexAttribPointer p_glVertexAttribPointer
#define glGenFramebuffers p_glGenFramebuffers
#define glBindFramebuffer p_glBindFramebuffer
#define glGenRenderbuffers p_glGenRenderbuffers
#define glBindRenderbuffer p_glBindRenderbuffer
#define glRenderbufferStorageMultisample p_glRenderbufferStorageMultisample
#define glFramebufferRenderbuffer p_glFramebufferRenderbuffer
#define glCheckFramebufferStatus p_glCheckFramebufferStatus
#define glFramebufferTexture2D p_glFramebufferTexture2D
#define glBlitFramebuffer p_glBlitFramebuffer
#define glCompressedTexImage2D p_glCompressedTexImage2D
#define glBlendEquation p_glBlendEquation
#define glBlendFuncSeparate p_glBlendFuncSeparate
#else
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <GL/gl.h>
#include <GL/glext.h>
static int context(void) {
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY); EGLConfig f; EGLint n; const EGLint a[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE}, b[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
    if (!eglInitialize(d, NULL, NULL) || !eglBindAPI(EGL_OPENGL_API) || !eglChooseConfig(d, a, &f, 1, &n) || !n) FAIL("no OpenGL"); EGLContext c = eglCreateContext(d, f, EGL_NO_CONTEXT, b); if (!c || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) FAIL("no OpenGL context"); return 1;
}
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif
enum { TEXTURE_V = 1, COLOR_V, TEXTURE_F, TINT_F, COLOR_F }; /* vita2d's own small programs */
const SceGxmProgram texture_v_gxp_start = {TEXTURE_V}, color_v_gxp_start = {COLOR_V}, texture_f_gxp_start = {TEXTURE_F}, texture_tint_f_gxp_start = {TINT_F}, color_f_gxp_start = {COLOR_F};
int sceGxmShaderPatcherCreateVertexProgram(SceGxmShaderPatcher* sp, SceGxmShaderPatcherId id, const SceGxmVertexAttribute* a, int na, const SceGxmVertexStream* s, int ns, SceGxmVertexProgram** out) { SceGxmVertexProgram* p = malloc(sizeof *p); p->kind = id->kind; p->two = ns == 2; *out = p; return 0; }
int sceGxmShaderPatcherCreateFragmentProgram(SceGxmShaderPatcher* sp, SceGxmShaderPatcherId id, int o, int m, const SceGxmBlendInfo* b, const SceGxmProgram* v, SceGxmFragmentProgram** out) { SceGxmFragmentProgram* p = calloc(1, sizeof *p); p->kind = id->kind; if (b) p->blends = 1, p->blend = *b; *out = p; return 0; }
float vita_wvp[16], vita_tint[4]; const SceGxmVertexProgram* vita_vp; const SceGxmFragmentProgram* vita_fp; const SceGxmTexture* vita_tex; const void* vita_stream[2];
static int g_w, g_h, g_func, g_write = 1; static float g_clear[4]; static GLuint g_many, g_one, g_pixels[3], g_vbo[4], g_ibo[4], g_vao, g_nv12, g_flat, g_seen, g_packed, g_pack, g_bare;
#define VROOM (24u << 20)
#define IROOM (8u << 20)
static uint32_t g_vat, g_iat;
static struct { GLuint id; GLint wvp, tint; } g_prog[3]; /* picture, picture x tint, the corners' colours */
static GLuint shader(GLenum kind, const char* s) { GLuint o = glCreateShader(kind); glShaderSource(o, 1, &s, NULL); glCompileShader(o); GLint ok; glGetShaderiv(o, GL_COMPILE_STATUS, &ok); if (!ok) { glGetShaderInfoLog(o, sizeof vita_why, NULL, vita_why); return 0; } return o; }
static GLuint target(int samples) {
    GLuint f, r[2]; glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glGenRenderbuffers(2, r); glBindRenderbuffer(GL_RENDERBUFFER, r[0]); glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, g_w, g_h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, r[0]);
    if (samples || !g_many) { glBindRenderbuffer(GL_RENDERBUFFER, r[1]); glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT32F, g_w, g_h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, r[1]); }
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE ? f : 0;
}
int vita_open(int w, int h, int samples) {
    if (!context()) return 0; g_w = w; g_h = h; GLint most = 0; glGetIntegerv(GL_MAX_SAMPLES, &most); if (samples > most) samples = most; if (samples < 2) samples = 0;
    if (!(g_many = target(samples)) || !(g_one = samples ? target(0) : g_many)) FAIL("no picture of %d x %d", w, h);
    const char* v = "#version 150\nuniform mat4 wvp; in vec3 p; in vec2 t; in vec4 c; out vec2 uv; out vec4 col; void main() { gl_Position = wvp * vec4(p, 1.0); uv = t; col = c; }";
    const char* f[3] = {"#version 150\nuniform sampler2D s; in vec2 uv; out vec4 o; void main() { o = texture(s, uv); }", "#version 150\nuniform sampler2D s; uniform vec4 tint; in vec2 uv; out vec4 o; void main() { o = texture(s, uv) * tint; }", "#version 150\nin vec4 col; out vec4 o; void main() { o = col; }"};
    const GLuint vs = shader(GL_VERTEX_SHADER, v); if (!vs) return 0;
    for (int i = 0; i < 3; i++) { const GLuint fs = shader(GL_FRAGMENT_SHADER, f[i]), p = glCreateProgram(); if (!fs) return 0; glAttachShader(p, vs); glAttachShader(p, fs); glBindAttribLocation(p, 0, "p"); glBindAttribLocation(p, 1, "t"); glBindAttribLocation(p, 2, "c"); glLinkProgram(p); GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) FAIL("drawing program %d", i); g_prog[i].id = p; g_prog[i].wvp = glGetUniformLocation(p, "wvp"); g_prog[i].tint = glGetUniformLocation(p, "tint"); }
    glGenVertexArrays(1, &g_vao); glBindVertexArray(g_vao); glGenBuffers(4, g_vbo); glGenBuffers(4, g_ibo); for (int i = 0; i < 4; i++) { glBindBuffer(GL_ARRAY_BUFFER, g_vbo[i]); glBufferData(GL_ARRAY_BUFFER, VROOM, NULL, GL_STREAM_DRAW); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ibo[i]); glBufferData(GL_ELEMENT_ARRAY_BUFFER, IROOM, NULL, GL_STREAM_DRAW); }
    for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i); glGenBuffers(3, g_pixels); for (int i = 0; i < 3; i++) { glBindBuffer(GL_PIXEL_PACK_BUFFER, g_pixels[i]); glBufferData(GL_PIXEL_PACK_BUFFER, w * h * 4, NULL, GL_STREAM_READ); } glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glPixelStorei(GL_PACK_ALIGNMENT, 1); return glGetError() == GL_NO_ERROR;
}
void vita_depth(int func, int write) { if (func >= 0) g_func = func; if (write >= 0) g_write = write; }
/* the chip's order of a picture's blocks (bake/bake.c, order): bits interleaved, y lowest, over the shorter side */
static unsigned order(unsigned x, unsigned y, unsigned w, unsigned h) {
    unsigned out = 0, s = 0; while ((2u << s) <= (w < h ? w : h)) s++;
    for (unsigned b = 0; b < s; b++) out |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1); return out | ((w > h ? x : y) >> s) << (2 * s);
}
static void texture_use(const SceGxmTexture* t) {
    if (t->gl) return;
    GLuint id; glGenTextures(1, &id); ((SceGxmTexture*)t)->gl = id; glBindTexture(GL_TEXTURE_2D, id); const uint8_t* d = t->data;
    if (t->linear) { int w = (t->w + 7) & ~7; glPixelStorei(GL_UNPACK_ROW_LENGTH, w); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t->w, t->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, d); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); }
    else {
        const int bs = t->format == SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR ? 16 : 8; uint8_t* o = malloc(((t->w + 3) / 4) * ((t->h + 3) / 4) * bs + 16);
        for (int l = 0; l < t->levels; l++) {
            const int w = t->w >> l ? t->w >> l : 1, h = t->h >> l ? t->h >> l : 1, bw = (w + 3) / 4, bh = (h + 3) / 4; for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) memcpy(o + (y * bw + x) * bs, d + order(x, y, bw, bh) * bs, bs);
            glCompressedTexImage2D(GL_TEXTURE_2D, l, bs == 16 ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT : GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, w, h, 0, bw * bh * bs, o); d += bw * bh * bs;
        }
        free(o);
    }
    const int wrap = t->repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE; glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, t->levels - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, t->levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
}
/* What is drawn is kept until the picture is whole and then handed to the driver at once: with a picture of 1000 pieces each on its own, it did little else than change hands. The chip of a Vita reads the corners later too, so
 * the game leaves them as they are until then, and what several pieces share is copied once */
typedef struct { float wvp[16], tint[4]; GLuint tex; uint32_t v, c, i, n; uint8_t prog, two, blends, write; int func; SceGxmBlendInfo blend; } piece;
#define PIECES 4096
#define SHARED 8192
static piece g_piece[PIECES]; static unsigned g_pieces, g_round = 1, g_turn, g_again; static uint8_t *g_vmap, *g_imap; static struct { const void* p; uint32_t n, at, round; } g_shared[SHARED];
static void hand(void) {
    if (g_vmap) { glFlushMappedBufferRange(GL_ARRAY_BUFFER, 0, g_vat); glFlushMappedBufferRange(GL_ELEMENT_ARRAY_BUFFER, 0, g_iat); glUnmapBuffer(GL_ARRAY_BUFFER); glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER); g_vmap = g_imap = NULL; }
    static const GLenum F[] = {GL_ZERO, GL_ONE, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_SRC_COLOR, GL_DST_COLOR}; const piece* was = NULL;
    for (const piece *d = g_piece, *end = d + g_pieces; d < end; was = d++) {
        if (!was || d->prog != was->prog) glUseProgram(g_prog[d->prog].id); if (!was || d->prog != was->prog || memcmp(d->wvp, was->wvp, sizeof d->wvp)) glUniformMatrix4fv(g_prog[d->prog].wvp, 1, GL_FALSE, d->wvp); if (d->prog == 1) glUniform4fv(g_prog[1].tint, 1, d->tint);
        if (d->tex && (!was || d->tex != was->tex)) glBindTexture(GL_TEXTURE_2D, d->tex); if (!was || d->func != was->func) glDepthFunc(d->func == SCE_GXM_DEPTH_FUNC_ALWAYS ? GL_ALWAYS : GL_LEQUAL); if (!was || d->write != was->write) glDepthMask(d->write ? GL_TRUE : GL_FALSE);
        if (!was || d->blends != was->blends || (d->blends && memcmp(&d->blend, &was->blend, sizeof d->blend))) {
            if (d->blends) { const SceGxmBlendInfo* b = &d->blend; glEnable(GL_BLEND); glBlendEquation(b->colorFunc == SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD); glBlendFuncSeparate(F[b->colorSrc], F[b->colorDst], F[b->alphaSrc], F[b->alphaDst]); } else glDisable(GL_BLEND);
        }
        if (!was || d->v != was->v) { const uintptr_t v = d->v; glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (void*)v); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 24, (void*)(v + 12)); }
        if (!was || d->v != was->v || d->two != was->two || d->c != was->c) { if (d->two) glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, (void*)(uintptr_t)d->c); else glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 24, (void*)(uintptr_t)(d->v + 20)); }
        glDrawElements(GL_TRIANGLES, d->n, GL_UNSIGNED_SHORT, (void*)(uintptr_t)d->i);
    }
    g_pieces = 0;
}
static uint32_t corners(const void* p, uint32_t n) { /* where they are for the chip */
    unsigned k = (unsigned)((uintptr_t)p >> 4) * 2654435761u >> 19; while (g_shared[k].round == g_round && g_shared[k].p != p) k = (k + 1) % SHARED;
    if (g_shared[k].round == g_round && g_shared[k].n >= n) return g_shared[k].at;
    memcpy(g_vmap + g_vat, p, n); g_shared[k].p = p; g_shared[k].n = n; g_shared[k].at = g_vat; g_shared[k].round = g_round; const uint32_t at = g_vat; g_vat += (n + 63) & ~63u; return at;
}
void vita_draw(const uint16_t* i, unsigned n) {
    unsigned most = 0; for (unsigned k = 0; k < n; k++) most = i[k] > most ? i[k] : most; const uint32_t nv = most + 1; if (!n || nv * 28 + 128 > VROOM || n * 2 + 64 > IROOM) return;
    if (g_pieces == PIECES || g_vat + nv * 28 + 128 > VROOM || g_iat + n * 2 + 64 > IROOM) hand();
    if (!g_vmap) { /* four take turns: vita_read has waited for the picture before the last one, so the chip is done with the oldest; only a picture that needs a second one has to wait */
        const unsigned k = ++g_turn % 4; const GLbitfield how = GL_MAP_WRITE_BIT | GL_MAP_FLUSH_EXPLICIT_BIT | (g_again ? GL_MAP_INVALIDATE_BUFFER_BIT : GL_MAP_UNSYNCHRONIZED_BIT); g_again = 1; g_vat = g_iat = 0; if (!++g_round) g_round = 1;
        glBindBuffer(GL_ARRAY_BUFFER, g_vbo[k]); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ibo[k]); g_vmap = glMapBufferRange(GL_ARRAY_BUFFER, 0, VROOM, how); g_imap = glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER, 0, IROOM, how);
        if (!g_vmap || !g_imap) { if (g_vmap) glUnmapBuffer(GL_ARRAY_BUFFER); if (g_imap) glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER); g_vmap = g_imap = NULL; return; }
    }
    piece* d = &g_piece[g_pieces++]; d->prog = vita_fp->kind == TEXTURE_F ? 0 : vita_fp->kind == TINT_F ? 1 : 2; memcpy(d->wvp, vita_wvp, sizeof d->wvp); memcpy(d->tint, vita_tint, sizeof d->tint); d->tex = 0; if (d->prog < 2) { texture_use(vita_tex); d->tex = vita_tex->gl; }
    d->blends = vita_fp->blends; d->blend = vita_fp->blend; d->func = g_func; d->write = g_write; d->n = n; d->v = corners(vita_stream[0], nv * 24); d->two = vita_vp->two; d->c = d->two ? corners(vita_stream[1], nv * 4) : 0; memcpy(g_imap + g_iat, i, n * 2); d->i = g_iat; g_iat += (n * 2 + 63) & ~63u;
}
void vita2d_set_clear_color(unsigned c) { for (int k = 0; k < 4; k++) g_clear[k] = (c >> 8 * k & 255) / 255.0f; }
void vita2d_start_drawing(void) { glBindFramebuffer(GL_FRAMEBUFFER, g_many); glViewport(0, 0, g_w, g_h); }
void vita2d_clear_screen(void) { hand(); glDepthMask(GL_TRUE); glClearColor(g_clear[0], g_clear[1], g_clear[2], 1); glClearDepth(1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glDepthMask(g_write ? GL_TRUE : GL_FALSE); }
void vita2d_end_drawing(void) {
    hand(); g_again = 0;
    if (g_nv12) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g_many); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_flat); glBlitFramebuffer(0, 0, g_w, g_h, 0, 0, g_w, g_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, g_packed); glViewport(0, 0, g_w, g_h * 3 / 2); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glUseProgram(g_pack); glBindTexture(GL_TEXTURE_2D, g_seen); glBindVertexArray(g_bare); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(g_vao); glEnable(GL_DEPTH_TEST);
    } else if (g_one != g_many) { glBindFramebuffer(GL_READ_FRAMEBUFFER, g_many); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_one); glBlitFramebuffer(0, 0, g_w, g_h, 0, 0, g_w, g_h, GL_COLOR_BUFFER_BIT, GL_NEAREST); }
}
void vita2d_swap_buffers(void) {}
const uint8_t* vita_read(void) { /* three on their way: the one that comes back is the picture of two calls ago, good until the next call */
    static unsigned n; const uint8_t* out = NULL; if (n > 2) { glBindBuffer(GL_PIXEL_PACK_BUFFER, g_pixels[n % 3]); glUnmapBuffer(GL_PIXEL_PACK_BUFFER); }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_nv12 ? g_packed : g_one); glBindBuffer(GL_PIXEL_PACK_BUFFER, g_pixels[n % 3]); if (g_nv12) glReadPixels(0, 0, g_w, g_h * 3 / 2, GL_RED, GL_UNSIGNED_BYTE, NULL); else glReadPixels(0, 0, g_w, g_h, GL_RGBA, GL_UNSIGNED_BYTE, NULL); n++;
    if (n > 2) { glBindBuffer(GL_PIXEL_PACK_BUFFER, g_pixels[n % 3]); out = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, g_nv12 ? g_w * g_h * 3 / 2 : g_w * g_h * 4, GL_MAP_READ_BIT); }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); return out;
}
/* the pictures as films keep them (NV12: the brightness of every point, then Cb and Cr of every four; BT.709, 16 to 235), the first row on top, made by the graphics chip: 3 bytes instead of 8 to fetch and hand on, and nothing left for ffmpeg to change */
int vita_nv12(void) {
    static const char* v = "#version 150\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }";
    static const char* f = "#version 150\nuniform sampler2D s; out vec4 o; const vec3 k = vec3(0.2126, 0.7152, 0.0722);\n"
        "vec3 at(int x, int y, ivec2 z) { return texelFetch(s, ivec2(clamp(x, 0, z.x - 1), z.y - 1 - y), 0).rgb; }\n"
        "void main() { ivec2 z = textureSize(s, 0), p = ivec2(gl_FragCoord.xy); float r;\n"
        "  if (p.y < z.y) r = (16.0 + 219.0 * dot(at(p.x, p.y, z), k)) / 255.0;\n"
        "  else { int x = p.x & ~1, y = (p.y - z.y) * 2; vec3 c = vec3(0.0); for (int i = 0; i < 2; i++) c += at(x - 1, y + i, z) + 2.0 * at(x, y + i, z) + at(x + 1, y + i, z); c /= 8.0;\n" /* where H.264 has them: beside the left point */
        "    float l = dot(c, k); r = (128.0 + 224.0 * ((p.x & 1) == 0 ? (c.b - l) / 1.8556 : (c.r - l) / 1.5748)) / 255.0; }\n"
        "  o = vec4(r, 0.0, 0.0, 1.0); }";
    const GLuint a = shader(GL_VERTEX_SHADER, v), b = a ? shader(GL_FRAGMENT_SHADER, f) : 0; if (!b || g_w % 2 || g_h % 2) return 0; GLint ok; g_pack = glCreateProgram(); glAttachShader(g_pack, a); glAttachShader(g_pack, b); glLinkProgram(g_pack); glGetProgramiv(g_pack, GL_LINK_STATUS, &ok); if (!ok) return 0;
    GLuint t[2]; glGenTextures(2, t); glGenFramebuffers(1, &g_flat); glGenFramebuffers(1, &g_packed); glGenVertexArrays(1, &g_bare); g_seen = t[0];
    for (int i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, t[i]); glTexImage2D(GL_TEXTURE_2D, 0, i ? GL_R8 : GL_RGBA8, g_w, i ? g_h * 3 / 2 : g_h, 0, i ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, NULL); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, i ? g_packed : g_flat); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[i], 0); if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 0;
    }
    return g_nv12 = glGetError() == GL_NO_ERROR;
}
