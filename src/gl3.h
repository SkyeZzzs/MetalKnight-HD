// 最小 OpenGL 3.3 声明与加载（Linux 与 macOS 通用，通过 SDL_GL_GetProcAddress 取函数）
#pragma once
#include <stddef.h>
typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef unsigned char GLboolean, GLubyte;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr, GLintptr;
typedef void GLvoid;
#define GL_FUNCS(X)                                                                                                              \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))                                                                          \
    X(void, Finish, (void))                                                                                                      \
    X(void, Flush, (void))                                                                                                       \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) X(void, Clear, (GLbitfield)) X(void, Enable, (GLenum)) X(          \
        void, Disable, (GLenum)) X(void, BlendFunc, (GLenum, GLenum)) X(void, BlendFuncSeparate,                                 \
                                                                        (GLenum, GLenum, GLenum, GLenum))                        \
        X(void, BlendEquation, (GLenum)) X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) X(void, DepthMask, (GLboolean)) X(   \
            void, DepthFunc, (GLenum)) X(void, CullFace, (GLenum))                                                               \
            X(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) X(void, PolygonOffset, (GLfloat, GLfloat)) X(       \
                void,                                                                                                            \
                GenTextures,                                                                                                     \
                (GLsizei, GLuint *)) X(void, DeleteTextures,                                                                     \
                                       (GLsizei, const GLuint *)) X(void, BindTexture, (GLenum, GLuint))                         \
                X(void, ActiveTexture, (GLenum)) X(void, TexParameteri, (GLenum, GLenum, GLint)) X(                              \
                    void,                                                                                                        \
                    TexParameterf,                                                                                               \
                    (GLenum, GLenum, GLfloat)) X(void, TexParameterfv, (GLenum, GLenum, const GLfloat *))                        \
                    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) X(        \
                        void,                                                                                                    \
                        TexSubImage2D,                                                                                           \
                        (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum,                                          \
                         const void                                                                                              \
                             *)) X(void, TexImage3D,                                                                             \
                                   (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *))       \
                        X(void, TexSubImage3D,                                                                                   \
                          (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum,                        \
                           const void *)) X(void, GenerateMipmap, (GLenum)) X(void, PixelStorei, (GLenum, GLint))                \
                            X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) X(                     \
                                GLuint,                                                                                          \
                                CreateShader,                                                                                    \
                                (GLenum)) X(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *))         \
                                X(void, CompileShader, (GLuint)) X(void, GetShaderiv, (GLuint, GLenum, GLint *)) X(              \
                                    void,                                                                                        \
                                    GetShaderInfoLog,                                                                            \
                                    (GLuint, GLsizei, GLsizei *, GLchar *))                                                      \
                                    X(GLuint, CreateProgram, (void)) X(void, AttachShader, (GLuint, GLuint)) X(                  \
                                        void,                                                                                    \
                                        LinkProgram, (GLuint)) X(void, GetProgramiv, (GLuint, GLenum, GLint *))                  \
                                        X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) X(                    \
                                            void,                                                                                \
                                            UseProgram,                                                                          \
                                            (GLuint)) X(void, BindAttribLocation, (GLuint, GLuint, const GLchar *))              \
                                            X(GLint, GetUniformLocation, (GLuint, const GLchar *)) X(                            \
                                                void,                                                                            \
                                                Uniform1i,                                                                       \
                                                (GLint,                                                                          \
                                                 GLint)) X(void, Uniform1f,                                                      \
                                                           (GLint, GLfloat)) X(void, Uniform2f, (GLint, GLfloat, GLfloat))       \
                                                X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) X(                        \
                                                    void,                                                                        \
                                                    Uniform4f,                                                                   \
                                                    (GLint, GLfloat, GLfloat, GLfloat,                                           \
                                                     GLfloat)) X(void, Uniform3fv, (GLint, GLsizei, const GLfloat *))            \
                                                    X(void, Uniform4fv, (GLint, GLsizei, const GLfloat *)) X(                    \
                                                        void,                                                                    \
                                                        UniformMatrix4fv,                                                        \
                                                        (GLint, GLsizei, GLboolean,                                              \
                                                         const GLfloat                                                           \
                                                             *)) X(void, GenBuffers,                                             \
                                                                   (GLsizei, GLuint *)) X(void, BindBuffer, (GLenum, GLuint))    \
                                                        X(void, BufferData, (GLenum, GLsizeiptr, const void *, GLenum)) X(       \
                                                            void,                                                                \
                                                            BufferSubData,                                                       \
                                                            (GLenum, GLintptr, GLsizeiptr,                                       \
                                                             const void                                                          \
                                                                 *)) X(void, GenVertexArrays,                                    \
                                                                       (GLsizei, GLuint *)) X(void, BindVertexArray, (GLuint))   \
                                                            X(void, EnableVertexAttribArray, (GLuint)) X(                        \
                                                                void,                                                            \
                                                                VertexAttribPointer,                                             \
                                                                (GLuint, GLint, GLenum, GLboolean, GLsizei,                      \
                                                                 const void *)) X(void, VertexAttribDivisor, (GLuint, GLuint))   \
                                                                X(void, VertexAttrib4f,                                          \
                                                                  (GLuint, GLfloat, GLfloat, GLfloat,                            \
                                                                   GLfloat)) X(void, DrawArrays, (GLenum, GLint, GLsizei))       \
                                                                    X(void, DrawElements,                                        \
                                                                      (GLenum, GLsizei, GLenum, const void *))                   \
                                                                        X(void, DrawElementsInstanced,                           \
                                                                          (GLenum, GLsizei, GLenum, const void *,                \
                                                                           GLsizei)) X(void, DrawArraysInstanced,                \
                                                                                       (GLenum, GLint, GLsizei, GLsizei))        \
                                                                            X(void, GenFramebuffers, (GLsizei, GLuint *)) X(     \
                                                                                void,                                            \
                                                                                DeleteFramebuffers,                              \
                                                                                (GLsizei, const GLuint *))                       \
                                                                                X(void, BindFramebuffer, (GLenum, GLuint)) X(    \
                                                                                    void,                                        \
                                                                                    FramebufferTexture2D,                        \
                                                                                    (GLenum, GLenum, GLenum, GLuint,             \
                                                                                     GLint)) X(GLenum, CheckFramebufferStatus,   \
                                                                                               (GLenum)) X(void,                 \
                                                                                                           GenRenderbuffers,     \
                                                                                                           (GLsizei, GLuint *))  \
                                                                                    X(void, DeleteRenderbuffers,                 \
                                                                                      (GLsizei,                                  \
                                                                                       const GLuint                              \
                                                                                           *)) X(void, BindRenderbuffer,         \
                                                                                                 (GLenum, GLuint))               \
                                                                                        X(void, RenderbufferStorage,             \
                                                                                          (GLenum, GLenum, GLsizei, GLsizei))    \
                                                                                            X(void,                              \
                                                                                              RenderbufferStorageMultisample,    \
                                                                                              (GLenum, GLsizei, GLenum, GLsizei, \
                                                                                               GLsizei))                         \
                                                                                                X(void, FramebufferRenderbuffer, \
                                                                                                  (GLenum, GLenum, GLenum,       \
                                                                                                   GLuint))                      \
                                                                                                    X(void, BlitFramebuffer,     \
                                                                                                      (GLint, GLint, GLint,      \
                                                                                                       GLint, GLint, GLint,      \
                                                                                                       GLint, GLint, GLbitfield, \
                                                                                                       GLenum)) X(void,          \
                                                                                                                  DrawBuffer,    \
                                                                                                                  (GLenum))      \
                                                                                                        X(void, ReadBuffer,      \
                                                                                                          (GLenum)) X(GLenum,    \
                                                                                                                      GetError,  \
                                                                                                                      (void))    \
                                                                                                            X(const GLubyte *,   \
                                                                                                              GetString,         \
                                                                                                              (GLenum))          \
                                                                                                                X(void,          \
                                                                                                                  GetIntegerv,   \
                                                                                                                  (GLenum,       \
                                                                                                                   GLint *))     \
                                                                                                                    X(void,      \
                                                                                                                      Finish,    \
                                                                                                                      (void))
#define X(r, n, a) extern r(*gl##n) a;
GL_FUNCS(X)
#undef X
enum {
    GL_POINTS = 0,
    GL_LINES = 1,
    GL_TRIANGLES = 4,
    GL_TRIANGLE_STRIP = 5,
    GL_DEPTH_BUFFER_BIT = 0x100,
    GL_COLOR_BUFFER_BIT = 0x4000,
    GL_ZERO = 0,
    GL_ONE = 1,
    GL_SRC_COLOR = 0x300,
    GL_ONE_MINUS_SRC_COLOR = 0x301,
    GL_SRC_ALPHA = 0x302,
    GL_ONE_MINUS_SRC_ALPHA = 0x303,
    GL_DST_ALPHA = 0x304,
    GL_DST_COLOR = 0x306,
    GL_LESS = 0x201,
    GL_LEQUAL = 0x203,
    GL_ALWAYS = 0x207,
    GL_CULL_FACE = 0xb44,
    GL_DEPTH_TEST = 0xb71,
    GL_BLEND = 0xbe2,
    GL_SCISSOR_TEST = 0xc11,
    GL_FRONT = 0x404,
    GL_BACK = 0x405,
    GL_TEXTURE_2D = 0xde1,
    GL_UNSIGNED_BYTE = 0x1401,
    GL_UNSIGNED_SHORT = 0x1403,
    GL_UNSIGNED_INT = 0x1405,
    GL_FLOAT = 0x1406,
    GL_HALF_FLOAT = 0x140b,
    GL_RED = 0x1903,
    GL_RGB = 0x1907,
    GL_RGBA = 0x1908,
    GL_DEPTH_COMPONENT = 0x1902,
    GL_LINEAR = 0x2601,
    GL_NEAREST = 0x2600,
    GL_LINEAR_MIPMAP_LINEAR = 0x2703,
    GL_TEXTURE_MAG_FILTER = 0x2800,
    GL_TEXTURE_MIN_FILTER = 0x2801,
    GL_TEXTURE_WRAP_S = 0x2802,
    GL_TEXTURE_WRAP_T = 0x2803,
    GL_REPEAT = 0x2901,
    GL_CLAMP_TO_EDGE = 0x812f,
    GL_CLAMP_TO_BORDER = 0x812d,
    GL_TEXTURE_BORDER_COLOR = 0x1004,
    GL_POLYGON_OFFSET_FILL = 0x8037,
    GL_UNPACK_ALIGNMENT = 0xcf5,
    GL_PACK_ALIGNMENT = 0xd05,
    GL_TEXTURE0 = 0x84c0,
    GL_TEXTURE_2D_ARRAY = 0x8c1a,
    GL_TEXTURE_BASE_LEVEL = 0x813c,
    GL_TEXTURE_MAX_LEVEL = 0x813d,
    GL_R8 = 0x8229,
    GL_RG8 = 0x822b,
    GL_RGB8 = 0x8051,
    GL_RGBA8 = 0x8058,
    GL_SRGB8_ALPHA8 = 0x8c43,
    GL_RGBA16F = 0x881a,
    GL_DEPTH_COMPONENT24 = 0x81a6,
    GL_DEPTH_COMPONENT32F = 0x8cac,
    GL_TEXTURE_COMPARE_MODE = 0x884c,
    GL_TEXTURE_COMPARE_FUNC = 0x884d,
    GL_COMPARE_REF_TO_TEXTURE = 0x884e,
    GL_ARRAY_BUFFER = 0x8892,
    GL_ELEMENT_ARRAY_BUFFER = 0x8893,
    GL_STREAM_DRAW = 0x88e0,
    GL_STATIC_DRAW = 0x88e4,
    GL_DYNAMIC_DRAW = 0x88e8,
    GL_FRAGMENT_SHADER = 0x8b30,
    GL_VERTEX_SHADER = 0x8b31,
    GL_COMPILE_STATUS = 0x8b81,
    GL_LINK_STATUS = 0x8b82,
    GL_FRAMEBUFFER = 0x8d40,
    GL_READ_FRAMEBUFFER = 0x8ca8,
    GL_DRAW_FRAMEBUFFER = 0x8ca9,
    GL_RENDERBUFFER = 0x8d41,
    GL_COLOR_ATTACHMENT0 = 0x8ce0,
    GL_DEPTH_ATTACHMENT = 0x8d00,
    GL_FRAMEBUFFER_COMPLETE = 0x8cd5,
    GL_FUNC_ADD = 0x8006,
    GL_MAX = 0x8008,
    GL_NONE = 0,
    GL_VERSION = 0x1f02,
    GL_RENDERER = 0x1f01,
    GL_TEXTURE_MAX_ANISOTROPY_EXT = 0x84fe,
    GL_MAX_TEXTURE_SIZE = 0xd33
};
int gl_load(void *(*get)(const char *));
GLuint gl_prog(const char *name, const char *vs, const char *fs);
