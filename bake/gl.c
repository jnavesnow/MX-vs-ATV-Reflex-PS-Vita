#include <GLES2/gl2.h>
#include <stdlib.h>
#include <string.h>
#include "bake.h"
gl_tex g_gltex[65536];
gl_buf g_glbuf[1 << 21];
static GLuint nb, nt, bound[2], btex;
void glGenBuffers(GLsizei n, GLuint* o) { while (n--) *o++ = ++nb; if (nb >= 1 << 21) abort(); }
void glGenTextures(GLsizei n, GLuint* o) { while (n--) *o++ = ++nt; if (nt > 65000) abort(); }
void glBindBuffer(GLenum t, GLuint b) { bound[t == GL_ELEMENT_ARRAY_BUFFER] = b; }
void glBindTexture(GLenum t, GLuint x) { btex = t == GL_TEXTURE_2D ? x : 0; }
void glBufferData(GLenum t, GLsizeiptr n, const void* d, GLenum use) {
    gl_buf* b = &g_glbuf[bound[t == GL_ELEMENT_ARRAY_BUFFER]];
    (void)use; b->n = (size_t)n; b->d = realloc(b->d, (size_t)n + 1); if (d) memcpy(b->d, d, (size_t)n);
}
void glTexImage2D(GLenum t, GLint l, GLint in, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void* px) {
    (void)in; (void)b;
    if (t != GL_TEXTURE_2D || !btex || !px || ty != GL_UNSIGNED_BYTE || l > 15) return;
    gl_tex* x = &g_gltex[btex];
    const int c = f == GL_RGBA ? 4 : f == GL_RGB ? 3 : f == GL_LUMINANCE_ALPHA ? 2 : 1;
    if (!l) { x->w = w; x->h = h; }
    x->px[l] = realloc(x->px[l], (size_t)w * h * 4);
    if (c == 4) memcpy(x->px[l], px, (size_t)w * h * 4);
    else for (int i = 0; i < w * h; i++) {
        const uint8_t* s = (const uint8_t*)px + i * c; uint8_t* o = x->px[l] + i * 4;
        if (c == 3) { memcpy(o, s, 3); o[3] = 255; }
        else { o[0] = o[1] = o[2] = f == GL_ALPHA ? 0 : s[0]; o[3] = c == 2 ? s[1] : f == GL_ALPHA ? s[0] : 255; }
    }
    if (l + 1 > x->levels) x->levels = l + 1;
}
/* numbers are not used twice: the bakers remember them */
void glDeleteBuffers(GLsizei n, const GLuint* b) { while (n--) { gl_buf* x = &g_glbuf[*b++]; free(x->d); x->d = NULL; x->n = 0; } }
void glDeleteTextures(GLsizei n, const GLuint* t) { while (n--) { gl_tex* x = &g_gltex[*t++]; for (int l = 0; l < 16; l++) free(x->px[l]); memset(x, 0, sizeof *x); } }
