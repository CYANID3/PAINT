#pragma once
// Минимальный загрузчик OpenGL 3.3 core через SDL_GL_GetProcAddress.
#include <cstddef>
#ifdef _WIN32
#define GLAPIENTRY __stdcall
#else
#define GLAPIENTRY
#endif
typedef unsigned int GLenum; typedef unsigned int GLuint; typedef int GLint; typedef int GLsizei;
typedef float GLfloat; typedef unsigned char GLboolean; typedef unsigned int GLbitfield; typedef char GLchar;
typedef ptrdiff_t GLsizeiptr; typedef ptrdiff_t GLintptr;

#define GL_ZERO 0
#define GL_ONE 1
#ifndef GL_TEXTURE_SWIZZLE_RGBA
#define GL_TEXTURE_SWIZZLE_RGBA 0x8E46
#endif
#define GL_TRIANGLE_STRIP 0x0005
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ROW_LENGTH 0x0D02
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_TEXTURE_2D 0x0DE1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_RGBA 0x1908
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_FUNC_ADD 0x8006
#define GL_RGBA8 0x8058
#define GL_CLAMP_TO_EDGE 0x812F
#ifndef GL_RG16F
#define GL_RG16F 0x822F
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif
#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_RED
#define GL_RED 0x1903
#endif
#ifndef GL_REPEAT
#define GL_REPEAT 0x2901
#endif
#define GL_TEXTURE_MAX_LEVEL 0x813D
#define GL_TEXTURE0 0x84C0
#define GL_ARRAY_BUFFER 0x8892
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER 0x8D40

#define SH_GL_FUNCS(X) \
 X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
 X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) \
 X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
 X(void, Clear, (GLbitfield)) \
 X(void, Enable, (GLenum)) \
 X(void, Disable, (GLenum)) \
 X(void, BlendFunc, (GLenum, GLenum)) \
 X(void, BlendEquation, (GLenum)) \
 X(void, GetIntegerv, (GLenum, GLint*)) \
 X(GLenum, GetError, (void)) \
 X(void, Finish, (void)) \
 X(void, Flush, (void)) \
 X(void, PixelStorei, (GLenum, GLint)) \
 X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
 X(void, GenTextures, (GLsizei, GLuint*)) \
 X(void, DeleteTextures, (GLsizei, const GLuint*)) \
 X(void, BindTexture, (GLenum, GLuint)) \
 X(void, ActiveTexture, (GLenum)) \
 X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
 X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
 X(void, CopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
 X(void, TexParameteri, (GLenum, GLenum, GLint)) \
 X(void, TexParameteriv, (GLenum, GLenum, const GLint*)) \
 X(void, GenerateMipmap, (GLenum)) \
 X(void, GenFramebuffers, (GLsizei, GLuint*)) \
 X(void, DeleteFramebuffers, (GLsizei, const GLuint*)) \
 X(void, BindFramebuffer, (GLenum, GLuint)) \
 X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
 X(GLenum, CheckFramebufferStatus, (GLenum)) \
 X(GLuint, CreateShader, (GLenum)) \
 X(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
 X(void, CompileShader, (GLuint)) \
 X(void, GetShaderiv, (GLuint, GLenum, GLint*)) \
 X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
 X(void, DeleteShader, (GLuint)) \
 X(GLuint, CreateProgram, (void)) \
 X(void, AttachShader, (GLuint, GLuint)) \
 X(void, LinkProgram, (GLuint)) \
 X(void, GetProgramiv, (GLuint, GLenum, GLint*)) \
 X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
 X(void, UseProgram, (GLuint)) \
 X(GLint, GetUniformLocation, (GLuint, const GLchar*)) \
 X(void, Uniform1i, (GLint, GLint)) \
 X(void, Uniform1f, (GLint, GLfloat)) \
 X(void, Uniform2f, (GLint, GLfloat, GLfloat)) \
 X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) \
 X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
 X(void, UniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat*)) \
 X(void, GenVertexArrays, (GLsizei, GLuint*)) \
 X(void, BindVertexArray, (GLuint)) \
 X(void, GenBuffers, (GLsizei, GLuint*)) \
 X(void, BindBuffer, (GLenum, GLuint)) \
 X(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum)) \
 X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)) \
 X(void, EnableVertexAttribArray, (GLuint)) \
 X(void, VertexAttribDivisor, (GLuint, GLuint)) \
 X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
 X(void, DrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei))

#define SH_GL_DECL(r, n, a) typedef r (GLAPIENTRY *PFN_sh_gl##n) a; extern PFN_sh_gl##n sh_gl##n;
SH_GL_FUNCS(SH_GL_DECL)
#undef SH_GL_DECL

#define glViewport sh_glViewport
#define glScissor sh_glScissor
#define glClearColor sh_glClearColor
#define glClear sh_glClear
#define glEnable sh_glEnable
#define glDisable sh_glDisable
#define glBlendFunc sh_glBlendFunc
#define glBlendEquation sh_glBlendEquation
#define glGetIntegerv sh_glGetIntegerv
#define glGetError sh_glGetError
#define glFinish sh_glFinish
#define glFlush sh_glFlush
#define glPixelStorei sh_glPixelStorei
#define glReadPixels sh_glReadPixels
#define glGenTextures sh_glGenTextures
#define glDeleteTextures sh_glDeleteTextures
#define glBindTexture sh_glBindTexture
#define glActiveTexture sh_glActiveTexture
#define glTexImage2D sh_glTexImage2D
#define glTexSubImage2D sh_glTexSubImage2D
#define glCopyTexSubImage2D sh_glCopyTexSubImage2D
#define glTexParameteri sh_glTexParameteri
#define glTexParameteriv sh_glTexParameteriv
#define glGenerateMipmap sh_glGenerateMipmap
#define glGenFramebuffers sh_glGenFramebuffers
#define glDeleteFramebuffers sh_glDeleteFramebuffers
#define glBindFramebuffer sh_glBindFramebuffer
#define glFramebufferTexture2D sh_glFramebufferTexture2D
#define glCheckFramebufferStatus sh_glCheckFramebufferStatus
#define glCreateShader sh_glCreateShader
#define glShaderSource sh_glShaderSource
#define glCompileShader sh_glCompileShader
#define glGetShaderiv sh_glGetShaderiv
#define glGetShaderInfoLog sh_glGetShaderInfoLog
#define glDeleteShader sh_glDeleteShader
#define glCreateProgram sh_glCreateProgram
#define glAttachShader sh_glAttachShader
#define glLinkProgram sh_glLinkProgram
#define glGetProgramiv sh_glGetProgramiv
#define glGetProgramInfoLog sh_glGetProgramInfoLog
#define glUseProgram sh_glUseProgram
#define glGetUniformLocation sh_glGetUniformLocation
#define glUniform1i sh_glUniform1i
#define glUniform1f sh_glUniform1f
#define glUniform2f sh_glUniform2f
#define glUniform3f sh_glUniform3f
#define glUniform4f sh_glUniform4f
#define glUniformMatrix3fv sh_glUniformMatrix3fv
#define glGenVertexArrays sh_glGenVertexArrays
#define glBindVertexArray sh_glBindVertexArray
#define glGenBuffers sh_glGenBuffers
#define glBindBuffer sh_glBindBuffer
#define glBufferData sh_glBufferData
#define glVertexAttribPointer sh_glVertexAttribPointer
#define glEnableVertexAttribArray sh_glEnableVertexAttribArray
#define glVertexAttribDivisor sh_glVertexAttribDivisor
#define glDrawArrays sh_glDrawArrays
#define glDrawArraysInstanced sh_glDrawArraysInstanced

bool shLoadGL(); // false, если какой-то функции нет
