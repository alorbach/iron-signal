// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// OpenGL ES 3.0 entry points. Android and the browser link them directly, desktop systems load them through SDL.
#ifndef IRONSIGNAL_GLAPI_H
#define IRONSIGNAL_GLAPI_H

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
#include <GLES3/gl3.h>
inline bool Load_GL()
{
    return true;
}
#else
#include <SDL_opengles2.h>

#ifndef GL_ES_VERSION_3_0
#define GL_R8                   0x8229
#define GL_RED                  0x1903
#define GL_DEPTH_COMPONENT24    0x81A6
#ifndef GL_TEXTURE_2D_ARRAY
#define GL_TEXTURE_2D_ARRAY 0x8C1A
#endif
#define GL_TEXTURE_COMPARE_MODE 0x884C
#define GL_TEXTURE_COMPARE_FUNC 0x884D
#define GL_COMPARE_REF_TO_TEXTURE 0x884E
#define GL_RGBA8                0x8058
#define GL_RGB8                 0x8051
#endif

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif

#define IRONSIGNAL_GL_LIST(X)                                                                                         \
    X(void, BindRenderbuffer, (GLenum, GLuint))                                                                        \
    X(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))             \
    X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                                                 \
    X(void, FramebufferTextureLayer, (GLenum, GLenum, GLuint, GLint, GLint))                                           \
    X(void, GenRenderbuffers, (GLsizei, GLuint*))                                                                      \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))                                       \
    X(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                                                   \
    X(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))                               \
    X(void, ActiveTexture, (GLenum))                                                                                   \
    X(void, AttachShader, (GLuint, GLuint))                                                                            \
    X(void, BindAttribLocation, (GLuint, GLuint, const GLchar*))                                                       \
    X(void, BindBuffer, (GLenum, GLuint))                                                                              \
    X(void, BindFramebuffer, (GLenum, GLuint))                                                                         \
    X(void, BindTexture, (GLenum, GLuint))                                                                             \
    X(void, BindVertexArray, (GLuint))                                                                                 \
    X(void, BlendFunc, (GLenum, GLenum))                                                                               \
    X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))                                                       \
    X(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum))                                                     \
    X(GLenum, CheckFramebufferStatus, (GLenum))                                                                        \
    X(void, Clear, (GLbitfield))                                                                                       \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                                          \
    X(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))                                                   \
    X(void, CompileShader, (GLuint))                                                                                   \
    X(GLuint, CreateProgram, (void))                                                                                   \
    X(GLuint, CreateShader, (GLenum))                                                                                  \
    X(void, DeleteShader, (GLuint))                                                                                    \
    X(void, DepthMask, (GLboolean))                                                                                    \
    X(void, Disable, (GLenum))                                                                                         \
    X(void, DisableVertexAttribArray, (GLuint))                                                                        \
    X(void, DrawArrays, (GLenum, GLint, GLsizei))                                                                      \
    X(void, DrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei))                                                    \
    X(void, DrawElements, (GLenum, GLsizei, GLenum, const void*))                                                      \
    X(void, DrawElementsInstanced, (GLenum, GLsizei, GLenum, const void*, GLsizei))                                    \
    X(void, Enable, (GLenum))                                                                                          \
    X(void, EnableVertexAttribArray, (GLuint))                                                                         \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                                             \
    X(void, GenBuffers, (GLsizei, GLuint*))                                                                            \
    X(void, GenFramebuffers, (GLsizei, GLuint*))                                                                       \
    X(void, GenTextures, (GLsizei, GLuint*))                                                                           \
    X(void, GenVertexArrays, (GLsizei, GLuint*))                                                                       \
    X(void, InvalidateFramebuffer, (GLenum, GLsizei, const GLenum*))                                                   \
    X(void, GenerateMipmap, (GLenum))                                                                                  \
    X(GLenum, GetError, (void))                                                                                        \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                                   \
    X(void, GetProgramiv, (GLuint, GLenum, GLint*))                                                                    \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                                    \
    X(void, GetShaderiv, (GLuint, GLenum, GLint*))                                                                     \
    X(const GLubyte*, GetString, (GLenum))                                                                             \
    X(GLint, GetUniformLocation, (GLuint, const GLchar*))                                                              \
    X(void, LinkProgram, (GLuint))                                                                                     \
    X(void, PixelStorei, (GLenum, GLint))                                                                              \
    X(void, PolygonOffset, (GLfloat, GLfloat))                                                                         \
    X(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))                                       \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))                  \
    X(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))         \
    X(void, TexStorage3D, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei))                                        \
    X(void, TexParameteri, (GLenum, GLenum, GLint))                                                                    \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*))               \
    X(void, TexSubImage3D, (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void*))  \
    X(void, Uniform1f, (GLint, GLfloat))                                                                               \
    X(void, Uniform1i, (GLint, GLint))                                                                                 \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat))                                                                      \
    X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                                             \
    X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                                                    \
    X(void, Uniform4fv, (GLint, GLsizei, const GLfloat*))                                                              \
    X(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*))                                             \
    X(void, UseProgram, (GLuint))                                                                                      \
    X(void, VertexAttribDivisor, (GLuint, GLuint))                                                                     \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))                             \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))

#define IRONSIGNAL_GL_DECLARE(R, NAME, ARGS) extern R(GL_APIENTRY* isgl##NAME) ARGS;
IRONSIGNAL_GL_LIST(IRONSIGNAL_GL_DECLARE)
#undef IRONSIGNAL_GL_DECLARE

bool Load_GL();

#define glBindRenderbuffer isglBindRenderbuffer
#define glBlitFramebuffer isglBlitFramebuffer
#define glFramebufferRenderbuffer isglFramebufferRenderbuffer
#define glFramebufferTextureLayer isglFramebufferTextureLayer
#define glGenRenderbuffers isglGenRenderbuffers
#define glReadPixels isglReadPixels
#define glRenderbufferStorage isglRenderbufferStorage
#define glRenderbufferStorageMultisample isglRenderbufferStorageMultisample
#define glActiveTexture           isglActiveTexture
#define glAttachShader            isglAttachShader
#define glBindAttribLocation      isglBindAttribLocation
#define glBindBuffer              isglBindBuffer
#define glBindFramebuffer         isglBindFramebuffer
#define glBindTexture             isglBindTexture
#define glBindVertexArray         isglBindVertexArray
#define glBlendFunc               isglBlendFunc
#define glBlendFuncSeparate       isglBlendFuncSeparate
#define glBufferData              isglBufferData
#define glCheckFramebufferStatus  isglCheckFramebufferStatus
#define glClear                   isglClear
#define glClearColor              isglClearColor
#define glColorMask               isglColorMask
#define glCompileShader           isglCompileShader
#define glCreateProgram           isglCreateProgram
#define glCreateShader            isglCreateShader
#define glDeleteShader            isglDeleteShader
#define glDepthMask               isglDepthMask
#define glDisable                 isglDisable
#define glDisableVertexAttribArray isglDisableVertexAttribArray
#define glDrawArrays              isglDrawArrays
#define glDrawArraysInstanced     isglDrawArraysInstanced
#define glDrawElements            isglDrawElements
#define glDrawElementsInstanced   isglDrawElementsInstanced
#define glEnable                  isglEnable
#define glEnableVertexAttribArray isglEnableVertexAttribArray
#define glFramebufferTexture2D    isglFramebufferTexture2D
#define glGenBuffers              isglGenBuffers
#define glGenFramebuffers         isglGenFramebuffers
#define glGenTextures             isglGenTextures
#define glGenVertexArrays         isglGenVertexArrays
#define glGenerateMipmap          isglGenerateMipmap
#define glInvalidateFramebuffer   isglInvalidateFramebuffer
#define glGetError                isglGetError
#define glGetProgramInfoLog       isglGetProgramInfoLog
#define glGetProgramiv            isglGetProgramiv
#define glGetShaderInfoLog        isglGetShaderInfoLog
#define glGetShaderiv             isglGetShaderiv
#define glGetString               isglGetString
#define glGetUniformLocation      isglGetUniformLocation
#define glLinkProgram             isglLinkProgram
#define glPixelStorei             isglPixelStorei
#define glPolygonOffset           isglPolygonOffset
#define glShaderSource            isglShaderSource
#define glTexImage2D              isglTexImage2D
#define glTexImage3D              isglTexImage3D
#define glTexParameteri           isglTexParameteri
#define glTexSubImage2D           isglTexSubImage2D
#define glTexStorage3D            isglTexStorage3D
#define glTexSubImage3D           isglTexSubImage3D
#define glUniform1f               isglUniform1f
#define glUniform1i               isglUniform1i
#define glUniform2f               isglUniform2f
#define glUniform3f               isglUniform3f
#define glUniform4f               isglUniform4f
#define glUniform4fv              isglUniform4fv
#define glUniformMatrix4fv        isglUniformMatrix4fv
#define glUseProgram              isglUseProgram
#define glVertexAttribDivisor     isglVertexAttribDivisor
#define glVertexAttribPointer     isglVertexAttribPointer
#define glViewport                isglViewport
#endif

#endif
