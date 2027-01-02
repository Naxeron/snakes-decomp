#ifndef SNAKES_GL_PROCS_H
#define SNAKES_GL_PROCS_H

#include <stdbool.h>
#include <stdint.h>

#if defined(__ANDROID__) || defined(SNAKES_USE_GLES3)
#define SNAKES_GLES3 1
#include <GLES3/gl3.h>
#else
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#endif

#ifdef __ANDROID__
#include <android/log.h>
#define GL_LOG(...) __android_log_print(ANDROID_LOG_INFO, "SnakesGL", __VA_ARGS__)
#else
#include <stdio.h>
#define GL_LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

#ifdef SNAKES_GLES3
#define p_glGenVertexArrays                  glGenVertexArrays
#define p_glDeleteVertexArrays               glDeleteVertexArrays
#define p_glBindVertexArray                  glBindVertexArray
#define p_glGenBuffers                       glGenBuffers
#define p_glDeleteBuffers                    glDeleteBuffers
#define p_glBindBuffer                       glBindBuffer
#define p_glBufferData                       glBufferData
#define p_glBufferSubData                    glBufferSubData
#define p_glEnableVertexAttribArray          glEnableVertexAttribArray
#define p_glVertexAttribPointer              glVertexAttribPointer
#define p_glCreateShader                     glCreateShader
#define p_glDeleteShader                     glDeleteShader
#define p_glShaderSource                     glShaderSource
#define p_glCompileShader                    glCompileShader
#define p_glGetShaderiv                      glGetShaderiv
#define p_glGetShaderInfoLog                 glGetShaderInfoLog
#define p_glCreateProgram                    glCreateProgram
#define p_glDeleteProgram                    glDeleteProgram
#define p_glIsProgram                        glIsProgram
#define p_glAttachShader                     glAttachShader
#define p_glLinkProgram                      glLinkProgram
#define p_glGetProgramiv                     glGetProgramiv
#define p_glGetProgramInfoLog                glGetProgramInfoLog
#define p_glUseProgram                       glUseProgram
#define p_glGetUniformLocation               glGetUniformLocation
#define p_glUniform1i                        glUniform1i
#define p_glUniform1f                        glUniform1f
#define p_glUniform2f                        glUniform2f
#define p_glUniform3f                        glUniform3f
#define p_glUniform3fv                       glUniform3fv
#define p_glUniform4f                        glUniform4f
#define p_glUniformMatrix4fv                 glUniformMatrix4fv
#define p_glDrawArraysInstanced              glDrawArraysInstanced
#define p_glDrawElementsInstanced            glDrawElementsInstanced
#define p_glActiveTexture                    glActiveTexture
#define p_glGenFramebuffers                  glGenFramebuffers
#define p_glDeleteFramebuffers               glDeleteFramebuffers
#define p_glIsFramebuffer                    glIsFramebuffer
#define p_glBindFramebuffer                  glBindFramebuffer
#define p_glFramebufferTexture2D             glFramebufferTexture2D
#define p_glFramebufferRenderbuffer          glFramebufferRenderbuffer
#define p_glCheckFramebufferStatus           glCheckFramebufferStatus
#define p_glBlitFramebuffer                  glBlitFramebuffer
#define p_glGenRenderbuffers                 glGenRenderbuffers
#define p_glDeleteRenderbuffers              glDeleteRenderbuffers
#define p_glBindRenderbuffer                 glBindRenderbuffer
#define p_glRenderbufferStorage              glRenderbufferStorage
#define p_glRenderbufferStorageMultisample   glRenderbufferStorageMultisample
#else
#define SNAKES_GL_FUNCS(X) \
    X(PFNGLGENVERTEXARRAYSPROC,                 glGenVertexArrays) \
    X(PFNGLDELETEVERTEXARRAYSPROC,              glDeleteVertexArrays) \
    X(PFNGLBINDVERTEXARRAYPROC,                 glBindVertexArray) \
    X(PFNGLGENBUFFERSPROC,                      glGenBuffers) \
    X(PFNGLDELETEBUFFERSPROC,                   glDeleteBuffers) \
    X(PFNGLBINDBUFFERPROC,                      glBindBuffer) \
    X(PFNGLBUFFERDATAPROC,                      glBufferData) \
    X(PFNGLBUFFERSUBDATAPROC,                   glBufferSubData) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC,         glEnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC,             glVertexAttribPointer) \
    X(PFNGLCREATESHADERPROC,                    glCreateShader) \
    X(PFNGLDELETESHADERPROC,                    glDeleteShader) \
    X(PFNGLSHADERSOURCEPROC,                    glShaderSource) \
    X(PFNGLCOMPILESHADERPROC,                   glCompileShader) \
    X(PFNGLGETSHADERIVPROC,                     glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC,                glGetShaderInfoLog) \
    X(PFNGLCREATEPROGRAMPROC,                   glCreateProgram) \
    X(PFNGLDELETEPROGRAMPROC,                   glDeleteProgram) \
    X(PFNGLISPROGRAMPROC,                       glIsProgram) \
    X(PFNGLATTACHSHADERPROC,                    glAttachShader) \
    X(PFNGLLINKPROGRAMPROC,                     glLinkProgram) \
    X(PFNGLGETPROGRAMIVPROC,                    glGetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC,               glGetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC,                      glUseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC,              glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC,                       glUniform1i) \
    X(PFNGLUNIFORM1FPROC,                       glUniform1f) \
    X(PFNGLUNIFORM2FPROC,                       glUniform2f) \
    X(PFNGLUNIFORM3FPROC,                       glUniform3f) \
    X(PFNGLUNIFORM3FVPROC,                      glUniform3fv) \
    X(PFNGLUNIFORM4FPROC,                       glUniform4f) \
    X(PFNGLUNIFORMMATRIX4FVPROC,                glUniformMatrix4fv) \
    X(PFNGLDRAWARRAYSINSTANCEDPROC,             glDrawArraysInstanced) \
    X(PFNGLDRAWELEMENTSINSTANCEDPROC,           glDrawElementsInstanced) \
    X(PFNGLACTIVETEXTUREPROC,                   glActiveTexture) \
    X(PFNGLGENFRAMEBUFFERSPROC,                 glGenFramebuffers) \
    X(PFNGLDELETEFRAMEBUFFERSPROC,              glDeleteFramebuffers) \
    X(PFNGLISFRAMEBUFFERPROC,                   glIsFramebuffer) \
    X(PFNGLBINDFRAMEBUFFERPROC,                 glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC,            glFramebufferTexture2D) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC,         glFramebufferRenderbuffer) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,          glCheckFramebufferStatus) \
    X(PFNGLBLITFRAMEBUFFERPROC,                 glBlitFramebuffer) \
    X(PFNGLGENRENDERBUFFERSPROC,                glGenRenderbuffers) \
    X(PFNGLDELETERENDERBUFFERSPROC,             glDeleteRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC,                glBindRenderbuffer) \
    X(PFNGLRENDERBUFFERSTORAGEPROC,             glRenderbufferStorage) \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC,  glRenderbufferStorageMultisample)

#define SNAKES_DECL_GL_EXTERN(type, name) extern type p_##name;
SNAKES_GL_FUNCS(SNAKES_DECL_GL_EXTERN)
#undef SNAKES_DECL_GL_EXTERN
#endif

bool gl_procs_load(void);

#endif /* SNAKES_GL_PROCS_H */
