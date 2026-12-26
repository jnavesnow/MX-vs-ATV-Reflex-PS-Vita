/* A stand-in for OpenGL: buffers and textures are kept in memory (gl.c) for the pack, everything else does nothing. */
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef unsigned GLuint, GLenum, GLbitfield; typedef int GLint, GLsizei; typedef float GLfloat; typedef unsigned char GLubyte, GLboolean; typedef ptrdiff_t GLsizeiptr, GLintptr; typedef void GLvoid; typedef char GLchar;
#define GL_FALSE 0
#define GL_TRUE 1
enum { GL_TEXTURE_2D = 0xDE1, GL_ARRAY_BUFFER = 0x8892, GL_ELEMENT_ARRAY_BUFFER, GL_RGBA = 0x1908, GL_RGB = 0x1907, GL_LUMINANCE = 0x1909, GL_ALPHA = 0x1906, GL_LUMINANCE_ALPHA = 0x190A, GL_UNSIGNED_BYTE = 0x1401,
       GL_UNSIGNED_SHORT = 0x1403, GL_FLOAT = 0x1406, GL_TEXTURE_CUBE_MAP = 0x8513, GL_TEXTURE_CUBE_MAP_POSITIVE_X = 0x8515, GL_TEXTURE0 = 0x84C0, GL_TEXTURE1, GL_TEXTURE2, GL_TEXTURE3,
       GL_UNPACK_ALIGNMENT = 0xCF5, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T, GL_LINEAR = 0x2601, GL_NEAREST = 0x2600,
       GL_LINEAR_MIPMAP_NEAREST = 0x2701, GL_LINEAR_MIPMAP_LINEAR = 0x2703, GL_REPEAT = 0x2901, GL_CLAMP_TO_EDGE = 0x812F, GL_STATIC_DRAW = 0x88E4, GL_DYNAMIC_DRAW = 0x88E8, GL_STREAM_DRAW = 0x88E0,
       GL_TRIANGLES = 4, GL_TRIANGLE_STRIP = 5, GL_VERTEX_SHADER = 0x8B31, GL_FRAGMENT_SHADER = 0x8B30, GL_COMPILE_STATUS = 0x8B81, GL_LINK_STATUS = 0x8B82, GL_EXTENSIONS = 0x1F03, GL_BLEND = 0xBE2,
       GL_SRC_ALPHA = 0x302, GL_ONE_MINUS_SRC_ALPHA = 0x303, GL_ONE = 1, GL_ZERO = 0, GL_DEPTH_TEST = 0xB71, GL_LEQUAL = 0x203, GL_LESS = 0x201, GL_CULL_FACE = 0xB44, GL_CURRENT_PROGRAM = 0x8B8D,
       GL_MAX_VERTEX_UNIFORM_VECTORS = 0x8DFB, GL_UNSIGNED_SHORT_5_6_5 = 0x8363, GL_LINES = 1, GL_DST_COLOR = 0x306, GL_SRC_COLOR = 0x300, GL_BACK = 0x405, GL_FRONT = 0x404 };
void glGenBuffers(GLsizei n, GLuint* out); void glGenTextures(GLsizei n, GLuint* out);
void glBindBuffer(GLenum t, GLuint b); void glBindTexture(GLenum t, GLuint x);
void glBufferData(GLenum t, GLsizeiptr n, const void* d, GLenum use);
void glTexImage2D(GLenum t, GLint level, GLint in, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void* px);
static inline GLuint fake_id(void) { return 1; }
#define glCreateProgram fake_id
#define glCreateShader(t) fake_id()
#define glGetShaderiv(s, w, o) (*(o) = 1)
#define glGetProgramiv(s, w, o) (*(o) = 1)
#define glGetIntegerv(w, o) (*(o) = 256)
#define glGetTexParameteriv(a, b, o) (*(o) = 0)
#define glGetString(x) ((const GLubyte*)"")
#define glGetUniformLocation(p, n) ((GLint)0)
#define glGetAttribLocation(p, n) ((GLint)0)
#define glGetError() 0
#define NOGL(...) ((void)0)
#define glGetShaderInfoLog(s, n, l, t) (*(t) = 0)
#define glGetProgramInfoLog(s, n, l, t) (*(t) = 0)
#define glShaderSource(s, n, t, l) ((void)(t))
#define glCompressedTexImage2D NOGL
#define glTexSubImage2D NOGL
void glDeleteBuffers(GLsizei n, const GLuint* b);
void glDeleteTextures(GLsizei n, const GLuint* t);
#define glDeleteShader NOGL
#define glDeleteProgram NOGL
#define glPixelStorei NOGL
#define glTexParameteri NOGL
#define glGenerateMipmap NOGL
#define glVertexAttribPointer NOGL
#define glIsEnabled(x) 0
#define glVertexAttrib4f NOGL
#define glEnableVertexAttribArray NOGL
#define glDisableVertexAttribArray NOGL
#define glUseProgram NOGL
#define glUniformMatrix4fv NOGL
#define glUniform1i NOGL
#define glUniform1f NOGL
#define glUniform2f NOGL
#define glUniform3f NOGL
#define glUniform4f NOGL
#define glUniform1fv NOGL
#define glUniform2fv NOGL
#define glUniform3fv NOGL
#define glUniform4fv NOGL
#define glCompileShader NOGL
#define glLinkProgram NOGL
#define glAttachShader NOGL
#define glBindAttribLocation NOGL
#define glActiveTexture NOGL
#define glBlendFunc NOGL
#define glDepthMask NOGL
#define glDepthFunc NOGL
#define glEnable NOGL
#define glDisable NOGL
#define glDrawElements NOGL
#define glDrawArrays NOGL
#define glColorMask NOGL
#define glCullFace NOGL
#define glPolygonOffset NOGL
