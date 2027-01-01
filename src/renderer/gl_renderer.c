#include "gl_renderer.h"
#include "xbrz_lite.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/font.h"
#include "../runtime/interp.h"
#include "../runtime/ingame_options.h"

#if defined(__ANDROID__) || defined(SNAKES_USE_GLES3)
#define SNAKES_GLES3 1
#include <GLES3/gl3.h>
#else
#include <SDL3/SDL_opengl.h>
#endif

#ifdef __ANDROID__
#include <android/log.h>
#define GL_LOG(...) __android_log_print(ANDROID_LOG_INFO, "SnakesGL", __VA_ARGS__)
#else
#define GL_LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

#include <ft2build.h>
#include FT_FREETYPE_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================= Minimal OpenGL 3.3 Core / OpenGL ES 3.0 Bindings ================= */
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
#define p_glUniform4f                        glUniform4f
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

static bool load_gl_procs(void) {
    return true;
}
#else
#define GL_FUNCS(X) \
    X(PFNGLGENVERTEXARRAYSPROC,           glGenVertexArrays) \
    X(PFNGLDELETEVERTEXARRAYSPROC,        glDeleteVertexArrays) \
    X(PFNGLBINDVERTEXARRAYPROC,           glBindVertexArray) \
    X(PFNGLGENBUFFERSPROC,                glGenBuffers) \
    X(PFNGLDELETEBUFFERSPROC,             glDeleteBuffers) \
    X(PFNGLBINDBUFFERPROC,                glBindBuffer) \
    X(PFNGLBUFFERDATAPROC,                glBufferData) \
    X(PFNGLBUFFERSUBDATAPROC,             glBufferSubData) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC,   glEnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC,       glVertexAttribPointer) \
    X(PFNGLCREATESHADERPROC,              glCreateShader) \
    X(PFNGLDELETESHADERPROC,              glDeleteShader) \
    X(PFNGLSHADERSOURCEPROC,              glShaderSource) \
    X(PFNGLCOMPILESHADERPROC,             glCompileShader) \
    X(PFNGLGETSHADERIVPROC,               glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC,          glGetShaderInfoLog) \
    X(PFNGLCREATEPROGRAMPROC,             glCreateProgram) \
    X(PFNGLDELETEPROGRAMPROC,             glDeleteProgram) \
    X(PFNGLISPROGRAMPROC,                 glIsProgram) \
    X(PFNGLATTACHSHADERPROC,              glAttachShader) \
    X(PFNGLLINKPROGRAMPROC,               glLinkProgram) \
    X(PFNGLGETPROGRAMIVPROC,              glGetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC,         glGetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC,                glUseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC,        glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC,                 glUniform1i) \
    X(PFNGLUNIFORM1FPROC,                 glUniform1f) \
    X(PFNGLUNIFORM2FPROC,                 glUniform2f) \
    X(PFNGLUNIFORM4FPROC,                 glUniform4f) \
    X(PFNGLACTIVETEXTUREPROC,             glActiveTexture) \
    X(PFNGLGENFRAMEBUFFERSPROC,           glGenFramebuffers) \
    X(PFNGLDELETEFRAMEBUFFERSPROC,        glDeleteFramebuffers) \
    X(PFNGLISFRAMEBUFFERPROC,             glIsFramebuffer) \
    X(PFNGLBINDFRAMEBUFFERPROC,           glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC,      glFramebufferTexture2D) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC,   glFramebufferRenderbuffer) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,    glCheckFramebufferStatus) \
    X(PFNGLBLITFRAMEBUFFERPROC,           glBlitFramebuffer) \
    X(PFNGLGENRENDERBUFFERSPROC,          glGenRenderbuffers) \
    X(PFNGLDELETERENDERBUFFERSPROC,       glDeleteRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC,          glBindRenderbuffer) \
    X(PFNGLRENDERBUFFERSTORAGEPROC,       glRenderbufferStorage) \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample)

#define DECL_GL(type, name) static type p_##name = NULL;
GL_FUNCS(DECL_GL)
#undef DECL_GL

static bool load_gl_procs(void) {
#define LOAD_GL(type, name) \
    p_##name = (type)SDL_GL_GetProcAddress(#name); \
    if (!p_##name) { GL_LOG("[GL] missing proc: %s\n", #name); return false; }
    GL_FUNCS(LOAD_GL)
#undef LOAD_GL
    return true;
}
#endif

/* ================= Shaders ================= */
#ifdef SNAKES_GLES3
#define GLSL_VS_HDR "#version 300 es\nprecision highp float;\n"
#define GLSL_FS_HDR "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#else
#define GLSL_VS_HDR "#version 330 core\n"
#define GLSL_FS_HDR "#version 330 core\n"
#endif

static const char *VS_COLOR =
    GLSL_VS_HDR
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec4 aCol;\n"
    "layout(location = 2) in vec2 aFog;\n"
    "layout(location = 3) in vec3 aFx;\n"
    "uniform vec4 uProj;\n"
    "out vec4 vCol;\n"
    "out vec2 vFog;\n"
    "out vec3 vFx;\n"
    "void main() {\n"
    "  float nx = (aPos.x - uProj.x) / (uProj.y - uProj.x) * 2.0 - 1.0;\n"
    "  float ny = 1.0 - (aPos.y - uProj.z) / (uProj.w - uProj.z) * 2.0;\n"
    "  gl_Position = vec4(nx, ny, aPos.z, 1.0);\n"
    "  vCol = aCol;\n"
    "  vFog = aFog;\n"
    "  vFx  = aFx;\n"
    "}\n";

static const char *FS_COLOR =
    GLSL_FS_HDR
    "in vec4 vCol;\n"
    "in vec2 vFog;\n"
    "in vec3 vFx;\n"
    "uniform vec4 uFogColor;\n"
    "uniform vec4 uFogParams;\n"
    "uniform float uHdShaders;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec4 col = vCol;\n"
    "  bool alphaFog = (col.a < 0.999);\n"
    "  if (uHdShaders > 0.5 && vFx.z > 0.5) {\n"
    "    float matId = floor(vFx.z + 0.001);\n"
    "    if (matId < 2.5) {\n"
    "      /* 1 = 3D quad cyber-glass tile, 2 = 3D hex cyber-glass tile */\n"
    "      float e = (matId < 1.5) ? max(abs(vFx.x), abs(vFx.y)) : abs(vFx.x);\n"
    "      float lum = max(col.r, max(col.g, col.b));\n"
    "      float nearF = clamp(1.0 - vFog.x * 0.085, 0.16, 1.0);\n"
    "      float centerDepth = mix(0.84, 1.02, smoothstep(0.0, 0.88, e));\n"
    "      float bevel = smoothstep(0.75, 0.92, e) * (1.0 - smoothstep(0.955, 1.0, e));\n"
    "      float diag = clamp(1.0 - abs(vFx.x * 0.65 + vFx.y * 0.65 - 0.14) * 1.45, 0.0, 1.0);\n"
    "      float sheen = diag * diag * 0.085 * nearF;\n"
    "      float bevelBoost = (0.15 + 0.18 * smoothstep(0.22, 0.85, lum)) * bevel * nearF;\n"
    "      col.rgb = col.rgb * centerDepth\n"
    "              + mix(col.rgb, vec3(1.0), 0.45) * bevelBoost\n"
    "              + mix(col.rgb, vec3(0.82, 0.95, 1.0), 0.52) * sheen;\n"
    "    } else if (matId < 3.5) {\n"
    "      /* 3 = 3D smooth-lit solid (snake/pickups/bix) or pre-shaded solid (walls/pyramids) */\n"
    "      float spec = fract(vFx.z);\n"
    "      if (vFx.y > 0.001) {\n"
    "        float topG = clamp(vFx.y - 0.5, -0.5, 0.5);\n"
    "        col.rgb *= (1.0 + topG * 0.22);\n"
    "        float topRim = smoothstep(0.80, 0.99, vFx.y) * 0.15;\n"
    "        col.rgb += mix(col.rgb, vec3(1.0), 0.62) * topRim;\n"
    "      }\n"
    "      if (spec > 0.001) {\n"
    "        vec3 specCol = mix(col.rgb * 1.15 + vec3(0.08), vec3(1.0), 0.68);\n"
    "        col.rgb += specCol * spec * 0.60;\n"
    "      }\n"
    "    } else if (matId < 4.5) {\n"
    "      /* 4 = Anti-aliased neon wireframe line */\n"
    "      float d = abs(vFx.x);\n"
    "      float aa = smoothstep(1.0, 0.28, d);\n"
    "      float core = exp(-d * d * 4.2);\n"
    "      col.rgb = col.rgb * (0.94 + 0.34 * core) + vec3(0.07) * core;\n"
    "      col.a *= aa;\n"
    "      alphaFog = true;\n"
    "    } else if (matId < 5.5) {\n"
    "      /* 5 = Soft radial glowing plasma orb particle */\n"
    "      float r2 = dot(vFx.xy, vFx.xy);\n"
    "      if (r2 > 1.0) discard;\n"
    "      float halo = exp(-r2 * 3.4) * (1.0 - r2);\n"
    "      float core = exp(-r2 * 13.5);\n"
    "      col.rgb = mix(col.rgb * 1.25, vec3(1.0), core * 0.72);\n"
    "      col.a *= halo;\n"
    "      alphaFog = true;\n"
    "    } else {\n"
    "      /* 6 = 2D menu hex button cyber-glass sheen */\n"
    "      float y = clamp(vFx.y, 0.0, 1.0);\n"
    "      float grad = mix(1.16, 0.80, y);\n"
    "      float topBar = smoothstep(0.24, 0.0, y) * 0.14;\n"
    "      float rim = smoothstep(0.84, 0.99, abs(vFx.x)) * 0.16;\n"
    "      col.rgb = col.rgb * grad + mix(col.rgb, vec3(0.75, 0.92, 1.0), 0.55) * (topBar + rim);\n"
    "    }\n"
    "  }\n"
    "  if (uFogColor.a > 0.5 && vFog.x > 0.0) {\n"
    "    float fStart = mix(uFogParams.x, uFogParams.z, vFog.y);\n"
    "    float fEnd   = mix(uFogParams.y, uFogParams.w, vFog.y);\n"
    "    float t = clamp((vFog.x - fStart) / max(fEnd - fStart, 0.001), 0.0, 1.0);\n"
    "    float fog = t * t * (3.0 - 2.0 * t);\n"
    "    if (alphaFog) {\n"
    "      col.a *= (1.0 - fog);\n"
    "    } else {\n"
    "      col.rgb = mix(col.rgb, uFogColor.rgb, fog);\n"
    "    }\n"
    "  }\n"
    "  FragColor = col;\n"
    "}\n";

static const char *VS_TEX =
    GLSL_VS_HDR
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aUV;\n"
    "uniform vec4 uProj;\n"
    "out vec2 vUV;\n"
    "void main() {\n"
    "  float nx = (aPos.x - uProj.x) / (uProj.y - uProj.x) * 2.0 - 1.0;\n"
    "  float ny = 1.0 - (aPos.y - uProj.z) / (uProj.w - uProj.z) * 2.0;\n"
    "  gl_Position = vec4(nx, ny, 0.0, 1.0);\n"
    "  vUV = aUV;\n"
    "}\n";

static const char *FS_TEX =
    GLSL_FS_HDR
    "in vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec4 uTint;\n"
    "uniform int uMode;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec4 t = texture(uTex, vUV);\n"
    "  if (uMode == 0) {\n"
    "    if (t.a < 0.01) discard;\n"
    "    FragColor = vec4(t.rgb, t.a * uTint.a);\n"
    "  } else if (uMode == 1) {\n"
    "    float a = smoothstep(0.28, 0.72, t.a) * uTint.a;\n"
    "    if (a < 0.01) discard;\n"
    "    FragColor = vec4(uTint.rgb, a);\n"
    "  } else if (uMode == 2) {\n"
    "    float lum = t.r + t.g + t.b;\n"
    "    if (lum < 0.01) discard;\n"
    "    float a = smoothstep(0.01, 0.14, lum) * uTint.a;\n"
    "    FragColor = vec4(uTint.rgb, a);\n"
    "  } else if (uMode == 3) {\n"
    "    float a = t.r * uTint.a;\n"
    "    if (a < 0.01) discard;\n"
    "    FragColor = vec4(uTint.rgb, a);\n"
    "  } else if (uMode == 5) {\n"
    "    FragColor = vec4(t.rgb * uTint.rgb * uTint.a, 1.0);\n"
    "  } else {\n"
    "    FragColor = vec4(t.rgb, 1.0);\n"
    "  }\n"
    "}\n";

static const char *FS_BLOOM_EXTRACT =
    GLSL_FS_HDR
    "in vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec3 c = texture(uTex, vUV).rgb;\n"
    "  float mx = max(c.r, max(c.g, c.b));\n"
    "  float mn = min(c.r, min(c.g, c.b));\n"
    "  float sat = (mx > 0.001) ? ((mx - mn) / mx) : 0.0;\n"
    "  float energy = mx * (0.68 + 0.44 * sat);\n"
    "  float w = smoothstep(0.38, 0.88, energy);\n"
    "  float lum = dot(c, vec3(0.299, 0.587, 0.114));\n"
    "  vec3 vivid = mix(vec3(lum), c, 1.18);\n"
    "  FragColor = vec4(max(vivid, 0.0) * w, 1.0);\n"
    "}\n";

static const char *FS_BLOOM_BLUR =
    GLSL_FS_HDR
    "in vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uStep;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec3 sum = texture(uTex, vUV).rgb * 0.22702703;\n"
    "  sum += texture(uTex, vUV + uStep * 1.38461538).rgb * 0.31621622;\n"
    "  sum += texture(uTex, vUV - uStep * 1.38461538).rgb * 0.31621622;\n"
    "  sum += texture(uTex, vUV + uStep * 3.23076923).rgb * 0.07027027;\n"
    "  sum += texture(uTex, vUV - uStep * 3.23076923).rgb * 0.07027027;\n"
    "  FragColor = vec4(sum, 1.0);\n"
    "}\n";

static const char *FS_SKY =
    GLSL_FS_HDR
    "in vec2 vUV;\n"
    "uniform vec4 uSkyParams;\n"
    "uniform vec4 uSkyTint;\n"
    "out vec4 FragColor;\n"
    "float hash21(vec2 p) {\n"
    "  p = fract(p * vec2(123.34, 456.21));\n"
    "  p += dot(p, p + 45.32);\n"
    "  return fract(p.x * p.y);\n"
    "}\n"
    "void main() {\n"
    "  float y = 1.0 - vUV.y;\n"
    "  float hY = uSkyParams.x;\n"
    "  float t  = uSkyParams.y;\n"
    "  float asp = uSkyParams.z;\n"
    "  vec3 tint = uSkyTint.rgb;\n"
    "  vec3 zenith = vec3(0.008, 0.014, 0.036) + tint * 0.025;\n"
    "  vec3 deep   = vec3(0.005, 0.008, 0.020);\n"
    "  vec3 mist   = vec3(0.018, 0.030, 0.068) + tint * 0.14;\n"
    "  float dy = y - hY;\n"
    "  vec3 col = (dy < 0.0)\n"
    "    ? mix(mist, zenith, clamp((-dy) / max(hY + 0.05, 0.15), 0.0, 1.0))\n"
    "    : mix(mist, deep,   clamp(dy / max(1.0 - hY + 0.05, 0.15), 0.0, 1.0));\n"
    "  float band = exp(-dy * dy * 48.0);\n"
    "  float wave = 0.72 + 0.28 * sin(vUV.x * 5.2 + t * 0.45) * cos(vUV.x * 2.7 - t * 0.25);\n"
    "  col += tint * band * (0.14 * wave);\n"
    "  float upperMask = smoothstep(hY + 0.04, hY - 0.10, y);\n"
    "  if (upperMask > 0.01) {\n"
    "    vec2 p1 = vec2(vUV.x * asp, y) * 34.0;\n"
    "    vec2 id1 = floor(p1);\n"
    "    vec2 f1  = fract(p1) - 0.5;\n"
    "    float r1 = hash21(id1);\n"
    "    if (r1 > 0.90) {\n"
    "      vec2 off = vec2(hash21(id1 + 11.3), hash21(id1 + 27.9)) - 0.5;\n"
    "      float d = length(f1 - off * 0.62);\n"
    "      float tw = 0.65 + 0.35 * sin(t * (1.8 + 2.4 * fract(r1 * 37.0)) + r1 * 62.8);\n"
    "      float star = smoothstep(0.16, 0.02, d) * tw * (0.45 + 0.55 * fract(r1 * 91.0));\n"
    "      vec3 scol = mix(vec3(0.82, 0.92, 1.0), tint * 0.5 + vec3(0.55), 0.35);\n"
    "      col += scol * star * upperMask;\n"
    "    }\n"
    "    vec2 p2 = vec2(vUV.x * asp, y) * 68.0 + vec2(17.3, 9.1);\n"
    "    vec2 id2 = floor(p2);\n"
    "    vec2 f2  = fract(p2) - 0.5;\n"
    "    float r2 = hash21(id2);\n"
    "    if (r2 > 0.93) {\n"
    "      vec2 off = vec2(hash21(id2 + 5.7), hash21(id2 + 19.1)) - 0.5;\n"
    "      float d = length(f2 - off * 0.60);\n"
    "      float tw = 0.70 + 0.30 * sin(t * (2.5 + 3.0 * fract(r2 * 53.0)) + r2 * 41.0);\n"
    "      float star = smoothstep(0.18, 0.03, d) * tw * 0.42;\n"
    "      col += vec3(0.75, 0.88, 1.0) * star * upperMask;\n"
    "    }\n"
    "  }\n"
    "  FragColor = vec4(col * uSkyParams.w, 1.0);\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char *src) {
    GLuint s = p_glCreateShader(type);
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    GLint ok = 0;
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        p_glGetShaderInfoLog(s, sizeof(log), NULL, log);
        GL_LOG("[GL SHADER ERROR] %s\n", log);
        return 0;
    }
    return s;
}

static GLuint create_program(const char *vs, const char *fs) {
    GLuint v = compile_shader(GL_VERTEX_SHADER, vs);
    GLuint f = compile_shader(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = p_glCreateProgram();
    p_glAttachShader(p, v);
    p_glAttachShader(p, f);
    p_glLinkProgram(p);
    GLint ok = 0;
    p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        p_glGetProgramInfoLog(p, sizeof(log), NULL, log);
        fprintf(stderr, "[GL LINK ERROR] %s\n", log);
    }
    p_glDeleteShader(v);
    p_glDeleteShader(f);
    return p;
}

/* ================= Vertex Batching ================= */
typedef struct ColorVert {
    float x, y, z;
    float r, g, b, a;
    float fog_w;    /* 0 = no fog (2D UI/HUD); >0 = 3D clip-space W depth */
    float fog_kind; /* 0 = standard 3D fog; 1 = emissive/glowing (horizon-only fade) */
    float fx_u;     /* local surface U / line cross-coord / orb U */
    float fx_v;     /* local surface V / wall height / orb V */
    float fx_mat;   /* integer part = mat_id (0..6); fractional part = specular/rim */
} ColorVert;

#define MAX_BATCH_VERTS 65536
static ColorVert s_batch[MAX_BATCH_VERTS];
static int       s_batch_cnt = 0;
static bool      s_batch_depth = false;

static uint64_t  s_last_gl_render_us = 0;

/* ================= Sprite Texture Cache ================= */
#define MAX_SPR_CACHE 512
typedef struct SprCacheEntry {
    uint32_t pix_addr;
    int      w, h;
    uint8_t  has_mask;
    uint32_t checksum;
    GLuint   tex;
} SprCacheEntry;

static SprCacheEntry s_spr_cache[MAX_SPR_CACHE];
static int           s_spr_cache_cnt = 0;
static int           s_spr_cache_evict = 0;
static int           s_spr_cache_mode = -1;

/* ================= FreeType HD Glyph Atlas ================= */
#define ATLAS_SZ 1024
#define MAX_GLYPH_CACHE 1024

typedef struct AtlasGlyph {
    uint32_t key;
    float    u0, v0, u1, v1;
    float    bw, bh;
    float    bl, bt;
    float    adv;
} AtlasGlyph;

static FT_Library s_ft_lib = NULL;
static FT_Face    s_ft_faces[3] = { NULL, NULL, NULL };
static bool       s_ft_ready = false;
static GLuint     s_atlas_tex = 0;
static int        s_atlas_x = 1, s_atlas_y = 1, s_atlas_row_h = 0;
static AtlasGlyph s_glyph_cache[MAX_GLYPH_CACHE];
static int        s_glyph_cache_cnt = 0;
static const float FT_OVERSAMPLE = 4.0f;

/* ================= Renderer State ================= */
static bool   s_ready = false;
static bool   s_has_valid_gl_frame = false;
static bool   s_checked_err = false;
static int    s_fb_w = 1280, s_fb_h = 720;
static int    s_msaa_samples = 4;
static int    s_requested_msaa = 4;

static GLuint s_prog_color = 0;
static GLint  s_loc_color_proj = -1;
static GLint  s_loc_color_fog_col = -1;
static GLint  s_loc_color_fog_params = -1;
static GLint  s_loc_color_hd_shaders = -1;
static GLuint s_prog_tex = 0;
static GLint  s_loc_tex_proj = -1, s_loc_tex_tint = -1, s_loc_tex_mode = -1, s_loc_tex_sam = -1;
static GLuint s_prog_bloom_extract = 0;
static GLint  s_loc_bext_proj = -1, s_loc_bext_sam = -1;
static GLuint s_prog_bloom_blur = 0;
static GLint  s_loc_bblur_proj = -1, s_loc_bblur_sam = -1, s_loc_bblur_step = -1;
static GLuint s_prog_sky = 0;
static GLint  s_loc_sky_proj = -1, s_loc_sky_params = -1, s_loc_sky_tint = -1;

static GLuint s_vao_color = 0, s_vbo_color = 0;
static GLuint s_vao_tex = 0,   s_vbo_tex = 0;

static GLuint s_fbo_msaa = 0, s_rbo_color = 0, s_rbo_depth = 0;
static GLuint s_fbo_resolve = 0, s_tex_resolve = 0;
static GLuint s_bloom_fbo[2] = { 0, 0 };
static GLuint s_bloom_tex[2] = { 0, 0 };
static int    s_bloom_w = 0, s_bloom_h = 0;
static GLuint s_bloom2_fbo[2] = { 0, 0 };
static GLuint s_bloom2_tex[2] = { 0, 0 };
static int    s_bloom2_w = 0, s_bloom2_h = 0;
static GLuint s_tex_sw = 0;

static uint64_t s_fps_last_ns = 0;
static uint64_t s_fps_update_ns = 0;
static float    s_fps_dt_ms = 16.67f;
static char     s_fps_label[32] = "";

static int    s_present_x = 0, s_present_y = 0, s_present_w = 0, s_present_h = 0;

static float  s_proj_l = 0.0f, s_proj_r = 176.0f, s_proj_t = 0.0f, s_proj_b = 208.0f;
static bool   s_clear_override = false;
static float  s_clear_ovr_r = 0.0f, s_clear_ovr_g = 0.0f, s_clear_ovr_b = 0.0f;
static float  s_fog_r = 0.0f, s_fog_g = 0.0f, s_fog_b = 0.0f, s_fog_active = 0.0f;
static float  s_fog_std_start = 3.65f, s_fog_std_end = 10.22f;
static float  s_fog_em_start  = 6.57f, s_fog_em_end  = 10.04f;
static bool   s_sky_inited = false;
static float  s_sky_horizon = 0.34f;
static float  s_sky_tint_r = 0.14f, s_sky_tint_g = 0.62f, s_sky_tint_b = 0.96f;

/* ================= Helpers ================= */
static inline void unpack_4k(uint32_t c, float *r, float *g, float *b) {
    *r = (float)((c >> 8) & 0xFu) / 15.0f;
    *g = (float)((c >> 4) & 0xFu) / 15.0f;
    *b = (float)(c & 0xFu) / 15.0f;
}

static inline float norm_z(int32_t z_fixed) {
    float z = (float)z_fixed / 4096.0f;
    float d = z / 262144.0f;
    if (d < 0.0f) d = 0.0f;
    if (d > 1.0f) d = 1.0f;
    return d * 2.0f - 1.0f;
}

static void update_projection(void) {
    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float aspect = (float)s_fb_w / (float)(s_fb_h > 0 ? s_fb_h : 1);
    if (aspect >= orig_aspect) {
        float virt_w = aspect * (float)SCREEN_H;
        float half_w = virt_w * 0.5f;
        s_proj_l = 88.0f - half_w;
        s_proj_r = 88.0f + half_w;
        s_proj_t = 0.0f;
        s_proj_b = (float)SCREEN_H;
    } else {
        /* Portrait / taller-than-4:5: preserve full 0..176 width without horizontal cropping */
        float virt_h = (float)SCREEN_W / (aspect > 0.01f ? aspect : 0.01f);
        float half_h = virt_h * 0.5f;
        s_proj_l = 0.0f;
        s_proj_r = (float)SCREEN_W;
        s_proj_t = 104.0f - half_h;
        s_proj_b = 104.0f + half_h;
    }
}

void gl_renderer_get_proj_x(float *out_l, float *out_r) {
    if (out_l) *out_l = s_proj_l;
    if (out_r) *out_r = s_proj_r;
}

bool gl_widescreen_active(void) {
    return s_ready && g_cfg.hd_renderer && g_cfg.widescreen && (s_proj_l < -1.0f);
}

int32_t gl_widescreen_hud_shift(void) {
    if (!gl_widescreen_active()) return 0;
    float extra = -s_proj_l;
    if (extra <= 1.0f) return 0;
    float shift = extra * 0.78f;
    if (shift > 180.0f) shift = 180.0f;
    return (int32_t)lroundf(shift);
}

void gl_renderer_set_clear_override(bool enable, float r, float g, float b) {
    s_clear_override = enable;
    s_clear_ovr_r = r;
    s_clear_ovr_g = g;
    s_clear_ovr_b = b;
}

void gl_renderer_set_present_rect(int x, int y, int w, int h) {
    if (w > 0 && h > 0) {
        s_present_x = x;
        s_present_y = y;
        s_present_w = w;
        s_present_h = h;
    } else {
        s_present_x = 0;
        s_present_y = 0;
        s_present_w = 0;
        s_present_h = 0;
    }
}

static void apply_base_scissor(void) {
    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float aspect = (float)s_fb_w / (float)(s_fb_h > 0 ? s_fb_h : 1);
    if (aspect < orig_aspect - 0.002f) {
        float scale = (float)s_fb_w / (float)SCREEN_W;
        int h = (int)roundf((float)SCREEN_H * scale);
        int y = (s_fb_h - h) / 2;
        if (y < 0) { y = 0; h = s_fb_h; }
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, y, s_fb_w, h);
    } else if (g_cfg.widescreen) {
        glDisable(GL_SCISSOR_TEST);
    } else {
        float scale = (float)s_fb_h / (float)SCREEN_H;
        int w = (int)roundf((float)SCREEN_W * scale);
        int x = (s_fb_w - w) / 2;
        if (x < 0) { x = 0; w = s_fb_w; }
        glEnable(GL_SCISSOR_TEST);
        glScissor(x, 0, w, s_fb_h);
    }
}

static void apply_virt_scissor(float vx0, float vy0, float vx1, float vy1) {
    float scale_x = (float)s_fb_w / (s_proj_r - s_proj_l);
    float scale_y = (float)s_fb_h / (s_proj_b - s_proj_t);
    int sx0 = (int)floorf((vx0 - s_proj_l) * scale_x);
    int sx1 = (int)ceilf((vx1 - s_proj_l) * scale_x);
    int sy_top = (int)floorf((vy0 - s_proj_t) * scale_y);
    int sy_bot = (int)ceilf((vy1 - s_proj_t) * scale_y);
    int gl_y = s_fb_h - sy_bot;
    int gl_h = sy_bot - sy_top;
    int gl_w = sx1 - sx0;
    if (gl_w < 0) gl_w = 0;
    if (gl_h < 0) gl_h = 0;
    glEnable(GL_SCISSOR_TEST);
    glScissor(sx0, gl_y, gl_w, gl_h);
}

static void batch_flush(void) {
    if (s_batch_cnt == 0) return;
    if (s_batch_depth) {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);
    } else {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
    }
    p_glUseProgram(s_prog_color);
    p_glUniform4f(s_loc_color_proj, s_proj_l, s_proj_r, s_proj_t, s_proj_b);
    p_glUniform4f(s_loc_color_fog_col, s_fog_r, s_fog_g, s_fog_b, s_fog_active);
    p_glUniform4f(s_loc_color_fog_params, s_fog_std_start, s_fog_std_end, s_fog_em_start, s_fog_em_end);
    if (s_loc_color_hd_shaders >= 0) {
        p_glUniform1f(s_loc_color_hd_shaders, g_cfg.hd_shaders ? 1.0f : 0.0f);
    }
    p_glBindVertexArray(s_vao_color);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_color);
    p_glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(s_batch_cnt * (int)sizeof(ColorVert)), s_batch);
    glDrawArrays(GL_TRIANGLES, 0, s_batch_cnt);
    s_batch_cnt = 0;
}

static inline void batch_ensure(int needed, bool depth) {
    if (s_batch_cnt + needed > MAX_BATCH_VERTS || (s_batch_cnt > 0 && s_batch_depth != depth)) {
        batch_flush();
    }
    s_batch_depth = depth;
}

static inline void batch_tri(ColorVert a, ColorVert b, ColorVert c, bool depth) {
    batch_ensure(3, depth);
    s_batch[s_batch_cnt++] = a;
    s_batch[s_batch_cnt++] = b;
    s_batch[s_batch_cnt++] = c;
}

static void batch_line(const ColorVert *p0, const ColorVert *p1, float thickness, bool depth, bool is_3d_neon) {
    float x0 = p0->x, y0 = p0->y, x1 = p1->x, y1 = p1->y;
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    float eff_t = thickness;
    float mat_flag = 0.0f;
    if (is_3d_neon && g_cfg.hd_shaders) {
        float avg_w = 0.5f * (p0->fog_w + p1->fog_w);
        float dscale = (avg_w > 0.01f) ? (1.28f / (0.68f + 0.14f * avg_w)) : 1.0f;
        if (dscale < 0.52f) dscale = 0.52f;
        if (dscale > 1.38f) dscale = 1.38f;
        eff_t = thickness * dscale * 1.32f; /* slightly wider quad to carry smooth AA fringe */
        mat_flag = 4.0f;
    }
    float half_t = eff_t * 0.5f;
    float nx, ny;
    if (len < 1e-4f) {
        nx = half_t; ny = 0.0f;
        x0 -= half_t; x1 += half_t;
    } else {
        nx = (-dy / len) * half_t;
        ny = ( dx / len) * half_t;
    }
    ColorVert v0 = { x0 - nx, y0 - ny, p0->z, p0->r, p0->g, p0->b, p0->a, p0->fog_w, p0->fog_kind, -1.0f, 0.0f, mat_flag };
    ColorVert v1 = { x0 + nx, y0 + ny, p0->z, p0->r, p0->g, p0->b, p0->a, p0->fog_w, p0->fog_kind,  1.0f, 0.0f, mat_flag };
    ColorVert v2 = { x1 + nx, y1 + ny, p1->z, p1->r, p1->g, p1->b, p1->a, p1->fog_w, p1->fog_kind,  1.0f, 0.0f, mat_flag };
    ColorVert v3 = { x1 - nx, y1 - ny, p1->z, p1->r, p1->g, p1->b, p1->a, p1->fog_w, p1->fog_kind, -1.0f, 0.0f, mat_flag };
    batch_tri(v0, v1, v2, depth);
    batch_tri(v0, v2, v3, depth);
}

static void draw_tex_quad(GLuint tex, float x0, float y0, float x1, float y1,
                          float u0, float v0, float u1, float v1,
                          float tr, float tg, float tb, float ta, int mode) {
    batch_flush();
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    p_glUseProgram(s_prog_tex);
    p_glUniform4f(s_loc_tex_proj, s_proj_l, s_proj_r, s_proj_t, s_proj_b);
    p_glUniform4f(s_loc_tex_tint, tr, tg, tb, ta);
    p_glUniform1i(s_loc_tex_mode, mode);
    p_glUniform1i(s_loc_tex_sam, 0);
    p_glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);

    float verts[24] = {
        x0, y0, u0, v0,
        x1, y0, u1, v0,
        x1, y1, u1, v1,
        x0, y0, u0, v0,
        x1, y1, u1, v1,
        x0, y1, u0, v1,
    };
    p_glBindVertexArray(s_vao_tex);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_tex);
    p_glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(verts), verts);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

/* ================= FBO Creation ================= */
static int sanitize_msaa_req(int req) {
    if (req <= 0) return 0;
    if (req <= 2) return 2;
    return 4;
}

static void destroy_bloom_fbos(void) {
    for (int i = 0; i < 2; i++) {
        if (s_bloom_fbo[i])  { p_glDeleteFramebuffers(1, &s_bloom_fbo[i]);  s_bloom_fbo[i] = 0; }
        if (s_bloom_tex[i])  { glDeleteTextures(1, &s_bloom_tex[i]);        s_bloom_tex[i] = 0; }
        if (s_bloom2_fbo[i]) { p_glDeleteFramebuffers(1, &s_bloom2_fbo[i]); s_bloom2_fbo[i] = 0; }
        if (s_bloom2_tex[i]) { glDeleteTextures(1, &s_bloom2_tex[i]);       s_bloom2_tex[i] = 0; }
    }
    s_bloom_w = 0;
    s_bloom_h = 0;
    s_bloom2_w = 0;
    s_bloom2_h = 0;
}

static bool create_bloom_pair(GLuint fbos[2], GLuint texs[2], int bw, int bh) {
    for (int i = 0; i < 2; i++) {
        glGenTextures(1, &texs[i]);
        glBindTexture(GL_TEXTURE_2D, texs[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        p_glGenFramebuffers(1, &fbos[i]);
        p_glBindFramebuffer(GL_FRAMEBUFFER, fbos[i]);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texs[i], 0);
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            return false;
        }
    }
    return true;
}

static void create_bloom_fbos(int w, int h) {
    destroy_bloom_fbos();
    int bw = w / 4;
    int bh = h / 4;
    if (bw < 2) bw = 2;
    if (bh < 2) bh = 2;
    if (!create_bloom_pair(s_bloom_fbo, s_bloom_tex, bw, bh)) {
        destroy_bloom_fbos();
        return;
    }
    s_bloom_w = bw;
    s_bloom_h = bh;

    int bw2 = bw / 2;
    int bh2 = bh / 2;
    if (bw2 < 2) bw2 = 2;
    if (bh2 < 2) bh2 = 2;
    if (create_bloom_pair(s_bloom2_fbo, s_bloom2_tex, bw2, bh2)) {
        s_bloom2_w = bw2;
        s_bloom2_h = bh2;
    } else {
        for (int i = 0; i < 2; i++) {
            if (s_bloom2_fbo[i]) { p_glDeleteFramebuffers(1, &s_bloom2_fbo[i]); s_bloom2_fbo[i] = 0; }
            if (s_bloom2_tex[i]) { glDeleteTextures(1, &s_bloom2_tex[i]);       s_bloom2_tex[i] = 0; }
        }
    }
}

static bool create_fbos(int w, int h) {
    if (s_fbo_resolve && s_fbo_resolve != s_fbo_msaa) { p_glDeleteFramebuffers(1, &s_fbo_resolve); }
    s_fbo_resolve = 0;
    if (s_fbo_msaa)    { p_glDeleteFramebuffers(1, &s_fbo_msaa); s_fbo_msaa = 0; }
    if (s_rbo_color)   { p_glDeleteRenderbuffers(1, &s_rbo_color); s_rbo_color = 0; }
    if (s_rbo_depth)   { p_glDeleteRenderbuffers(1, &s_rbo_depth); s_rbo_depth = 0; }
    if (s_tex_resolve) { glDeleteTextures(1, &s_tex_resolve); s_tex_resolve = 0; }
    destroy_bloom_fbos();

    s_fb_w = w > 1 ? w : 1;
    s_fb_h = h > 1 ? h : 1;
    update_projection();

    int req = sanitize_msaa_req(g_cfg.msaa_samples);
    s_requested_msaa = req;

    GLint max_s = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &max_s);
    int top_s = req;
    if (top_s > max_s) top_s = (max_s >= 2) ? 2 : 0;
    if (top_s == 3) top_s = 2;
    if (top_s < 2) top_s = 0;

    int candidates[3] = {
        top_s,
        (top_s >= 4 && max_s >= 2) ? 2 : 0,
        0
    };

    bool ok = false;
    for (int ci = 0; ci < 3 && !ok; ci++) {
        int samples = candidates[ci];
        if (ci > 0 && samples == candidates[ci - 1]) continue;

        if (s_fbo_resolve && s_fbo_resolve != s_fbo_msaa) p_glDeleteFramebuffers(1, &s_fbo_resolve);
        s_fbo_resolve = 0;
        if (s_fbo_msaa)    { p_glDeleteFramebuffers(1, &s_fbo_msaa); s_fbo_msaa = 0; }
        if (s_rbo_color)   { p_glDeleteRenderbuffers(1, &s_rbo_color); s_rbo_color = 0; }
        if (s_rbo_depth)   { p_glDeleteRenderbuffers(1, &s_rbo_depth); s_rbo_depth = 0; }
        if (s_tex_resolve) { glDeleteTextures(1, &s_tex_resolve); s_tex_resolve = 0; }

        glGenTextures(1, &s_tex_resolve);
        glBindTexture(GL_TEXTURE_2D, s_tex_resolve);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s_fb_w, s_fb_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        /* Always separate draw FBO (s_fbo_msaa) from resolve FBO (s_fbo_resolve) so
           bloom post-process never feeds back into Clear Mode 2/3 motion-trail frames. */
        p_glGenFramebuffers(1, &s_fbo_msaa);
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_msaa);

        p_glGenRenderbuffers(1, &s_rbo_color);
        p_glBindRenderbuffer(GL_RENDERBUFFER, s_rbo_color);
        if (samples >= 2) {
            p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, s_fb_w, s_fb_h);
        } else {
            p_glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, s_fb_w, s_fb_h);
        }
        p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_rbo_color);

        p_glGenRenderbuffers(1, &s_rbo_depth);
        p_glBindRenderbuffer(GL_RENDERBUFFER, s_rbo_depth);
        if (samples >= 2) {
            p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, s_fb_w, s_fb_h);
        } else {
            p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, s_fb_w, s_fb_h);
        }
        p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_rbo_depth);

        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE && samples == 0) {
            p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, s_fb_w, s_fb_h);
        }
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            continue;
        }

        p_glGenFramebuffers(1, &s_fbo_resolve);
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_resolve);
        p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex_resolve, 0);
        if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            continue;
        }
        s_msaa_samples = samples;
        ok = true;
    }

    if (!ok) {
        GL_LOG("[GL] FBO creation failed for %dx%d!\n", s_fb_w, s_fb_h);
        return false;
    }

    create_bloom_fbos(s_fb_w, s_fb_h);

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_msaa);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    s_has_valid_gl_frame = false;
    return true;
}

/* ================= FreeType HD Font Initialization & Atlas ================= */
static void ft_init(void) {
    if (FT_Init_FreeType(&s_ft_lib) != 0) return;

    const char *reg_paths[] = {
#ifdef __ANDROID__
        "/system/fonts/RobotoStatic-Regular.ttf",
        "/system/fonts/Roboto-Regular.ttf",
        "/system/fonts/NotoSans-Regular.ttf",
        "/system/fonts/DroidSans.ttf",
        "/system/fonts/Roboto-Medium.ttf",
#elif defined(_WIN32)
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/tahoma.ttf",
        "C:/Windows/Fonts/calibri.ttf",
#elif defined(__APPLE__)
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "/System/Library/Fonts/SFNS.ttf",
        "/Library/Fonts/Arial.ttf",
#endif
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        NULL
    };
    const char *bold_paths[] = {
#ifdef __ANDROID__
        "/system/fonts/RobotoStatic-Bold.ttf",
        "/system/fonts/Roboto-Bold.ttf",
        "/system/fonts/NotoSans-Bold.ttf",
        "/system/fonts/DroidSans-Bold.ttf",
        "/system/fonts/Roboto-Medium.ttf",
#elif defined(_WIN32)
        "C:/Windows/Fonts/segoeuib.ttf",
        "C:/Windows/Fonts/arialbd.ttf",
        "C:/Windows/Fonts/tahomabd.ttf",
        "C:/Windows/Fonts/calibrib.ttf",
#elif defined(__APPLE__)
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "/System/Library/Fonts/SFNS.ttf",
        "/Library/Fonts/Arial Bold.ttf",
#endif
        "/usr/share/fonts/noto/NotoSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        NULL
    };
    const char *reg = NULL, *bold = NULL;
    for (int i = 0; reg_paths[i]; i++)  if (FT_New_Face(s_ft_lib, reg_paths[i], 0, &s_ft_faces[0]) == 0) { reg = reg_paths[i]; break; }
    for (int i = 0; bold_paths[i]; i++) if (FT_New_Face(s_ft_lib, bold_paths[i], 0, &s_ft_faces[1]) == 0) { bold = bold_paths[i]; break; }
    if (bold) FT_New_Face(s_ft_lib, bold, 0, &s_ft_faces[2]);
    else if (reg) FT_New_Face(s_ft_lib, reg, 0, &s_ft_faces[2]);

    if (!s_ft_faces[0] && s_ft_faces[1]) FT_New_Face(s_ft_lib, bold, 0, &s_ft_faces[0]);
    if (!s_ft_faces[1] && s_ft_faces[0]) FT_New_Face(s_ft_lib, reg, 0, &s_ft_faces[1]);
    if (!s_ft_faces[0] || !s_ft_faces[1] || !s_ft_faces[2]) return;

    FT_Set_Pixel_Sizes(s_ft_faces[0], 0, (FT_UInt)(10.0f * FT_OVERSAMPLE));
    FT_Set_Pixel_Sizes(s_ft_faces[1], 0, (FT_UInt)(10.5f * FT_OVERSAMPLE));
    FT_Set_Pixel_Sizes(s_ft_faces[2], 0, (FT_UInt)(16.0f * FT_OVERSAMPLE));

    glGenTextures(1, &s_atlas_tex);
    glBindTexture(GL_TEXTURE_2D, s_atlas_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    uint8_t *zeros = (uint8_t *)calloc((size_t)ATLAS_SZ * (size_t)ATLAS_SZ, 1u);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_SZ, ATLAS_SZ, 0, GL_RED, GL_UNSIGNED_BYTE, zeros);
    free(zeros);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    s_ft_ready = true;
    GL_LOG("[GL] FreeType HD font ready (%s / %s)\n", reg ? reg : "?", bold ? bold : "?");
}

static const AtlasGlyph *ft_get_glyph(int style, uint16_t cp) {
    if (style < 0 || style > 2) style = 0;
    uint32_t key = ((uint32_t)style << 24) | cp;
    for (int i = 0; i < s_glyph_cache_cnt; i++) {
        if (s_glyph_cache[i].key == key) return &s_glyph_cache[i];
    }
    if (s_glyph_cache_cnt >= MAX_GLYPH_CACHE) return &s_glyph_cache[0];

    FT_Face face = s_ft_faces[style];
    if (FT_Load_Char(face, cp, FT_LOAD_RENDER) != 0) {
        FT_Load_Char(face, '?', FT_LOAD_RENDER);
    }
    FT_GlyphSlot g = face->glyph;
    int gw = (int)g->bitmap.width;
    int gh = (int)g->bitmap.rows;

    if (s_atlas_x + gw + 2 >= ATLAS_SZ) {
        s_atlas_x = 1;
        s_atlas_y += s_atlas_row_h + 2;
        s_atlas_row_h = 0;
    }
    if (s_atlas_y + gh + 2 >= ATLAS_SZ) {
        s_atlas_x = 1; s_atlas_y = 1; s_atlas_row_h = 0; s_glyph_cache_cnt = 0;
    }

    if (gw > 0 && gh > 0) {
        glBindTexture(GL_TEXTURE_2D, s_atlas_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, s_atlas_x, s_atlas_y, gw, gh, GL_RED, GL_UNSIGNED_BYTE, g->bitmap.buffer);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }

    AtlasGlyph *ag = &s_glyph_cache[s_glyph_cache_cnt++];
    ag->key = key;
    ag->u0 = (float)s_atlas_x / (float)ATLAS_SZ;
    ag->v0 = (float)s_atlas_y / (float)ATLAS_SZ;
    ag->u1 = (float)(s_atlas_x + gw) / (float)ATLAS_SZ;
    ag->v1 = (float)(s_atlas_y + gh) / (float)ATLAS_SZ;
    ag->bw = (float)gw / FT_OVERSAMPLE;
    ag->bh = (float)gh / FT_OVERSAMPLE;
    ag->bl = (float)g->bitmap_left / FT_OVERSAMPLE;
    ag->bt = (float)g->bitmap_top / FT_OVERSAMPLE;
    ag->adv = (float)(g->advance.x >> 6) / FT_OVERSAMPLE;

    s_atlas_x += gw + 2;
    if (gh > s_atlas_row_h) s_atlas_row_h = gh;
    return ag;
}

/* ================= Sprite Texture Cache Lookup ================= */
static uint32_t quick_checksum(const uint16_t *p, int count) {
    uint32_t h = 2166136261u;
    int step = count > 64 ? (count / 64) : 1;
    for (int i = 0; i < count; i += step) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static GLuint get_sprite_texture(uint32_t pix_addr, int w, int h, uint8_t has_mask) {
    if (!pix_addr || w <= 0 || h <= 0) return 0;

    int mode = g_cfg.hd_sprites;
    if (mode < 0) mode = 0;
    if (mode > 2) mode = 2;
    if (s_spr_cache_mode != mode) {
        for (int i = 0; i < s_spr_cache_cnt; i++) {
            if (s_spr_cache[i].tex) glDeleteTextures(1, &s_spr_cache[i].tex);
        }
        memset(s_spr_cache, 0, sizeof(s_spr_cache));
        s_spr_cache_cnt = 0;
        s_spr_cache_evict = 0;
        s_spr_cache_mode = mode;
    }

    const uint16_t *src = (const uint16_t *)mem_ptr(pix_addr);
    uint32_t csum = quick_checksum(src, w * h);

    for (int i = 0; i < s_spr_cache_cnt; i++) {
        SprCacheEntry *e = &s_spr_cache[i];
        if (e->pix_addr == pix_addr && e->w == w && e->h == h &&
            e->has_mask == has_mask && e->checksum == csum) {
            return e->tex;
        }
    }

    SprCacheEntry *slot = NULL;
    if (s_spr_cache_cnt < MAX_SPR_CACHE) {
        slot = &s_spr_cache[s_spr_cache_cnt++];
        glGenTextures(1, &slot->tex);
    } else {
        slot = &s_spr_cache[s_spr_cache_evict];
        s_spr_cache_evict = (s_spr_cache_evict + 1) % MAX_SPR_CACHE;
    }

    uint32_t *rgba = (uint32_t *)malloc((size_t)(w * h) * 4u);
    if (!rgba) return 0;
    for (int i = 0; i < w * h; i++) {
        uint16_t v = src[i];
        if (has_mask && (v & 0xF000u) == 0) {
            rgba[i] = 0x00000000u;
        } else {
            uint32_t R = ((v >> 8) & 0xFu) * 17u;
            uint32_t G = ((v >> 4) & 0xFu) * 17u;
            uint32_t B = (v & 0xFu) * 17u;
            rgba[i] = 0xFF000000u | (B << 16) | (G << 8) | R;
        }
    }

    int up_w = w, up_h = h;
    uint32_t *upload = rgba;
    uint32_t *upscaled = NULL;
    GLint filt = GL_NEAREST;

    if (mode == 2) {
        upscaled = xbrz_upscale_rgba(rgba, w, h, has_mask != 0, &up_w, &up_h);
        if (upscaled) {
            upload = upscaled;
            filt = GL_LINEAR;
        } else {
            if (has_mask) xbrz_bleed_alpha(rgba, w, h);
            filt = GL_LINEAR;
        }
    } else if (mode == 1) {
        if (has_mask) xbrz_bleed_alpha(rgba, w, h);
        filt = GL_LINEAR;
    }

    glBindTexture(GL_TEXTURE_2D, slot->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, up_w, up_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, upload);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(upscaled);
    free(rgba);

    slot->pix_addr = pix_addr;
    slot->w = w;
    slot->h = h;
    slot->has_mask = has_mask;
    slot->checksum = csum;
    return slot->tex;
}

/* ================= Public Lifecycle ================= */
static void gl_renderer_cleanup_internal(bool delete_gl_objects, bool reset_present_rect) {
    if (delete_gl_objects) {
        for (int i = 0; i < s_spr_cache_cnt; i++) {
            if (s_spr_cache[i].tex) glDeleteTextures(1, &s_spr_cache[i].tex);
        }
        destroy_bloom_fbos();
        if (s_atlas_tex)   glDeleteTextures(1, &s_atlas_tex);
        if (s_tex_sw)      glDeleteTextures(1, &s_tex_sw);
        if (s_tex_resolve) glDeleteTextures(1, &s_tex_resolve);
        if (s_rbo_color)   p_glDeleteRenderbuffers(1, &s_rbo_color);
        if (s_rbo_depth)   p_glDeleteRenderbuffers(1, &s_rbo_depth);
        if (s_fbo_resolve && s_fbo_resolve != s_fbo_msaa) p_glDeleteFramebuffers(1, &s_fbo_resolve);
        if (s_fbo_msaa)    p_glDeleteFramebuffers(1, &s_fbo_msaa);
        if (s_vbo_color)   p_glDeleteBuffers(1, &s_vbo_color);
        if (s_vao_color)   p_glDeleteVertexArrays(1, &s_vao_color);
        if (s_vbo_tex)     p_glDeleteBuffers(1, &s_vbo_tex);
        if (s_vao_tex)     p_glDeleteVertexArrays(1, &s_vao_tex);
        if (s_prog_color)  p_glDeleteProgram(s_prog_color);
        if (s_prog_tex)    p_glDeleteProgram(s_prog_tex);
        if (s_prog_bloom_extract) p_glDeleteProgram(s_prog_bloom_extract);
        if (s_prog_bloom_blur)    p_glDeleteProgram(s_prog_bloom_blur);
        if (s_prog_sky)           p_glDeleteProgram(s_prog_sky);
    }

    memset(s_spr_cache, 0, sizeof(s_spr_cache));
    s_spr_cache_cnt = 0;
    s_spr_cache_evict = 0;
    s_spr_cache_mode = -1;
    s_bloom_fbo[0] = s_bloom_fbo[1] = 0;
    s_bloom_tex[0] = s_bloom_tex[1] = 0;
    s_bloom_w = 0;
    s_bloom_h = 0;
    s_bloom2_fbo[0] = s_bloom2_fbo[1] = 0;
    s_bloom2_tex[0] = s_bloom2_tex[1] = 0;
    s_bloom2_w = 0;
    s_bloom2_h = 0;
    s_atlas_tex = 0;
    s_tex_sw = 0;
    s_tex_resolve = 0;
    s_rbo_color = 0;
    s_rbo_depth = 0;
    s_fbo_resolve = 0;
    s_fbo_msaa = 0;
    s_vbo_color = 0;
    s_vao_color = 0;
    s_vbo_tex = 0;
    s_vao_tex = 0;
    s_prog_color = 0;
    s_prog_tex = 0;
    s_prog_bloom_extract = 0;
    s_prog_bloom_blur = 0;
    s_prog_sky = 0;
    s_loc_color_proj = s_loc_color_fog_col = s_loc_color_fog_params = s_loc_color_hd_shaders = -1;
    s_loc_tex_proj = s_loc_tex_tint = s_loc_tex_mode = s_loc_tex_sam = -1;
    s_loc_bext_proj = s_loc_bext_sam = -1;
    s_loc_bblur_proj = s_loc_bblur_sam = s_loc_bblur_step = -1;
    s_loc_sky_proj = s_loc_sky_params = s_loc_sky_tint = -1;
    s_sky_inited = false;

    for (int i = 0; i < 3; i++) {
        if (s_ft_faces[i]) { FT_Done_Face(s_ft_faces[i]); s_ft_faces[i] = NULL; }
    }
    if (s_ft_lib) { FT_Done_FreeType(s_ft_lib); s_ft_lib = NULL; }
    s_ft_ready = false;
    s_glyph_cache_cnt = 0;
    s_atlas_x = 1;
    s_atlas_y = 1;
    s_atlas_row_h = 0;
    if (reset_present_rect) {
        s_present_x = s_present_y = s_present_w = s_present_h = 0;
    }
    s_last_gl_render_us = 0;
    s_fps_last_ns = 0;
    s_fps_update_ns = 0;
    s_fps_label[0] = '\0';
    s_clear_override = false;
    s_batch_cnt = 0;
    s_has_valid_gl_frame = false;
    s_checked_err = false;
    s_ready = false;
}

bool gl_renderer_init(int fb_w, int fb_h) {
    if (!load_gl_procs()) return false;

    const char *gl_rend = (const char *)glGetString(GL_RENDERER);
    const char *gl_ver  = (const char *)glGetString(GL_VERSION);
    GL_LOG("[GL] Renderer: %s | Version: %s\n",
           gl_rend ? gl_rend : "(null)",
           gl_ver  ? gl_ver  : "(null)");

    s_prog_color = create_program(VS_COLOR, FS_COLOR);
    s_prog_tex   = create_program(VS_TEX, FS_TEX);
    if (!s_prog_color || !s_prog_tex) {
        gl_renderer_cleanup_internal(true, false);
        return false;
    }

    s_prog_bloom_extract = create_program(VS_TEX, FS_BLOOM_EXTRACT);
    s_prog_bloom_blur    = create_program(VS_TEX, FS_BLOOM_BLUR);
    s_prog_sky           = create_program(VS_TEX, FS_SKY);

    s_loc_color_proj       = p_glGetUniformLocation(s_prog_color, "uProj");
    s_loc_color_fog_col    = p_glGetUniformLocation(s_prog_color, "uFogColor");
    s_loc_color_fog_params = p_glGetUniformLocation(s_prog_color, "uFogParams");
    s_loc_color_hd_shaders = p_glGetUniformLocation(s_prog_color, "uHdShaders");
    s_loc_tex_proj   = p_glGetUniformLocation(s_prog_tex, "uProj");
    s_loc_tex_tint   = p_glGetUniformLocation(s_prog_tex, "uTint");
    s_loc_tex_mode   = p_glGetUniformLocation(s_prog_tex, "uMode");
    s_loc_tex_sam    = p_glGetUniformLocation(s_prog_tex, "uTex");
    if (s_prog_bloom_extract) {
        s_loc_bext_proj = p_glGetUniformLocation(s_prog_bloom_extract, "uProj");
        s_loc_bext_sam  = p_glGetUniformLocation(s_prog_bloom_extract, "uTex");
    }
    if (s_prog_bloom_blur) {
        s_loc_bblur_proj = p_glGetUniformLocation(s_prog_bloom_blur, "uProj");
        s_loc_bblur_sam  = p_glGetUniformLocation(s_prog_bloom_blur, "uTex");
        s_loc_bblur_step = p_glGetUniformLocation(s_prog_bloom_blur, "uStep");
    }
    if (s_prog_sky) {
        s_loc_sky_proj   = p_glGetUniformLocation(s_prog_sky, "uProj");
        s_loc_sky_params = p_glGetUniformLocation(s_prog_sky, "uSkyParams");
        s_loc_sky_tint   = p_glGetUniformLocation(s_prog_sky, "uSkyTint");
    }

    p_glGenVertexArrays(1, &s_vao_color);
    p_glBindVertexArray(s_vao_color);
    p_glGenBuffers(1, &s_vbo_color);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_color);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(MAX_BATCH_VERTS * (int)sizeof(ColorVert)), NULL, GL_DYNAMIC_DRAW);
    p_glEnableVertexAttribArray(0);
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ColorVert), (void *)0);
    p_glEnableVertexAttribArray(1);
    p_glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(ColorVert), (void *)(3 * sizeof(float)));
    p_glEnableVertexAttribArray(2);
    p_glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ColorVert), (void *)(7 * sizeof(float)));
    p_glEnableVertexAttribArray(3);
    p_glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(ColorVert), (void *)(9 * sizeof(float)));

    p_glGenVertexArrays(1, &s_vao_tex);
    p_glBindVertexArray(s_vao_tex);
    p_glGenBuffers(1, &s_vbo_tex);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_tex);
    p_glBufferData(GL_ARRAY_BUFFER, 24 * (GLsizeiptr)sizeof(float), NULL, GL_DYNAMIC_DRAW);
    p_glEnableVertexAttribArray(0);
    p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
    p_glEnableVertexAttribArray(1);
    p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)(2 * sizeof(float)));

    glGenTextures(1, &s_tex_sw);
    glBindTexture(GL_TEXTURE_2D, s_tex_sw);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SCREEN_W, SCREEN_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, GL_GREEN);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ALPHA);

    s_last_gl_render_us = 0;
    s_fps_last_ns = 0;
    s_fps_update_ns = 0;
    s_fps_dt_ms = 16.67f;
    s_fps_label[0] = '\0';
    s_has_valid_gl_frame = false;
    s_checked_err = false;
    s_spr_cache_evict = 0;
    s_spr_cache_mode = -1;
    s_sky_inited = false;

    if (!create_fbos(fb_w, fb_h)) {
        gl_renderer_cleanup_internal(true, false);
        return false;
    }
    ft_init();

    s_ready = true;
#ifdef SNAKES_GLES3
    const char *gl_api = "OpenGL ES 3.0";
#else
    const char *gl_api = "OpenGL 3.3";
#endif
    GL_LOG("[GL] HD %s Renderer initialized (%dx%d, %dx MSAA, bloom=%s, sky=%s)\n",
           gl_api, s_fb_w, s_fb_h, s_msaa_samples,
           (s_prog_bloom_extract && s_prog_bloom_blur && s_bloom_fbo[0]) ? (s_bloom2_fbo[0] ? "dual" : "single") : "off",
           s_prog_sky ? "ready" : "off");
    return true;
}

void gl_renderer_resize(int fb_w, int fb_h) {
    if (!s_ready) return;
    if (fb_w <= 0 || fb_h <= 0) return;
    if (fb_w == s_fb_w && fb_h == s_fb_h &&
        sanitize_msaa_req(g_cfg.msaa_samples) == s_requested_msaa) return;
    create_fbos(fb_w, fb_h);
}

bool gl_renderer_is_ready(void) { return s_ready; }

bool gl_renderer_has_valid_frame(void) { return s_ready && s_has_valid_gl_frame; }

bool gl_renderer_verify_context(void) {
    if (!s_ready) return false;
    if (!s_prog_color  || !p_glIsProgram(s_prog_color))          return false;
    if (!s_prog_tex    || !p_glIsProgram(s_prog_tex))            return false;
    if (!s_fbo_msaa    || !p_glIsFramebuffer(s_fbo_msaa))        return false;
    if (!s_fbo_resolve || !p_glIsFramebuffer(s_fbo_resolve))     return false;
    if (!s_tex_resolve || !glIsTexture(s_tex_resolve))           return false;
    if (!s_tex_sw      || !glIsTexture(s_tex_sw))                return false;
    return true;
}

void gl_renderer_shutdown(void) {
    if (!s_ready && !s_ft_lib) return;
    gl_renderer_cleanup_internal(true, true);
}

void gl_renderer_on_context_lost(void) {
    /* Old GL object IDs belonged to a destroyed EGLContext; drop handles without calling glDelete*
     * so we never delete objects in a newly created context's namespace, and keep s_present_* intact. */
    gl_renderer_cleanup_internal(false, false);
}

/* ================= Text Drawing from Snapshot ================= */
static void draw_text_prim(const uint16_t *chars, int len, int style, int align,
                           float box_x, float box_w, float box_y, float box_h, float scroll,
                           float cr, float cg, float cb) {
    if (len <= 0) return;

    if (g_cfg.hd_font && s_ft_ready) {
        float total_w = 0.0f;
        for (int i = 0; i < len; i++) {
            uint16_t ch = chars[i];
            if (ch == '\r' || ch == '\n' || ch == 0) continue;
            total_w += ft_get_glyph(style, ch)->adv;
        }
        float x = box_x;
        if (box_w > 0.0f) {
            if (align == 0)      x += (box_w - total_w) * 0.5f;
            else if (align == 2) x += (box_w - total_w);
        }
        float font_h = (style == 2) ? 16.0f : (style == 1 ? 10.5f : 10.0f);
        float cap_h  = (style == 2) ? 12.0f : (style == 1 ? 7.8f : 7.4f);
        float base_y = box_y + ((box_h > 0.0f) ? ((box_h + cap_h) * 0.5f) : font_h);

        bool overflow = (box_w > 0.0f && total_w > box_w);
        float scroll_off = 0.0f;
        float wrap_gap = (style == 2) ? 12.0f : 7.0f;
        if (overflow) {
            float period = total_w + wrap_gap;
            scroll_off = fmodf(scroll, period);
            if (scroll_off < 0.0f) scroll_off += period;
            x = box_x - scroll_off;
            apply_virt_scissor(box_x, box_y - 2.0f,
                               box_x + box_w, box_y + (box_h > 0.0f ? box_h : font_h + 4.0f));
        }

        bool draw_shadow = g_cfg.hd_shaders && (cr + cg + cb >= 0.30f);
        int passes = (overflow && scroll_off > 0.0f) ? 2 : 1;
        for (int pass = 0; pass < passes; pass++) {
            float start_x = (pass == 0) ? x : (x + total_w + wrap_gap);
            if (draw_shadow) {
                float sx = start_x;
                for (int i = 0; i < len; i++) {
                    uint16_t ch = chars[i];
                    if (ch == '\r' || ch == '\n' || ch == 0) continue;
                    const AtlasGlyph *ag = ft_get_glyph(style, ch);
                    if (ag->bw > 0.0f && ag->bh > 0.0f) {
                        float gx0 = sx + ag->bl + 0.55f;
                        float gy0 = base_y - ag->bt + 0.65f;
                        draw_tex_quad(s_atlas_tex, gx0, gy0, gx0 + ag->bw, gy0 + ag->bh,
                                      ag->u0, ag->v0, ag->u1, ag->v1,
                                      0.0f, 0.0f, 0.04f, 0.72f, 3);
                    }
                    sx += ag->adv;
                }
            }
            float cx = start_x;
            for (int i = 0; i < len; i++) {
                uint16_t ch = chars[i];
                if (ch == '\r' || ch == '\n' || ch == 0) continue;
                const AtlasGlyph *ag = ft_get_glyph(style, ch);
                if (ag->bw > 0.0f && ag->bh > 0.0f) {
                    float gx0 = cx + ag->bl;
                    float gy0 = base_y - ag->bt;
                    draw_tex_quad(s_atlas_tex, gx0, gy0, gx0 + ag->bw, gy0 + ag->bh,
                                  ag->u0, ag->v0, ag->u1, ag->v1,
                                  cr, cg, cb, 1.0f, 3);
                }
                cx += ag->adv;
            }
        }
        if (overflow) apply_base_scissor();
        return;
    }

    /* Pixel-font fallback (F8 off) */
    int total_w = 0;
    for (int i = 0; i < len; i++) total_w += font_char_advance(chars[i], style);
    int fh = (style == 2) ? 18 : (style == 1 ? 12 : 11);
    float x = box_x;
    if (box_w > 0.0f) {
        if (align == 0)      x += (box_w - (float)total_w) * 0.5f;
        else if (align == 2) x += (box_w - (float)total_w);
    }
    float y = box_y + ((box_h > 0.0f) ? ((box_h - (float)fh) * 0.5f) : 0.0f);
    float by = y + (float)fh;
    float top_y = (style == 2) ? (by - 16.0f) : (by - 9.0f);

    bool overflow = (box_w > 0.0f && (float)total_w > box_w);
    if (overflow) {
        float period = (float)total_w + ((style == 2) ? 12.0f : 7.0f);
        float so = fmodf(scroll, period);
        if (so < 0.0f) so += period;
        x = box_x - so;
        apply_virt_scissor(box_x, box_y, box_x + box_w, box_y + (box_h > 0.0f ? box_h : (float)fh));
    }
    float cx = x;
    for (int i = 0; i < len; i++) {
        uint16_t ch = chars[i];
        if (ch == '\r' || ch == '\n' || ch == 0) continue;
        const BitmapGlyph *g = font_get_glyph(ch);
        const BitmapGlyph *bo = (style == 1) ? font_get_bold_override(ch) : NULL;
        float sc = (style == 2) ? 2.0f : 1.0f;
        for (int ry = 0; ry < 9; ry++) {
            uint8_t bits = bo ? bo->rows[ry] : g->rows[ry];
            if (!bits) continue;
            uint16_t row = (style == 1 && !bo) ? ((uint16_t)bits | ((uint16_t)bits >> 1)) : (uint16_t)bits;
            for (int rx = 0; rx < 8; rx++) {
                if (row & (0x80u >> rx)) {
                    float px0 = cx + (float)rx * sc, py0 = top_y + (float)ry * sc;
                    float px1 = px0 + sc, py1 = py0 + sc;
                    ColorVert v0 = { px0, py0, 0, cr, cg, cb, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
                    ColorVert v1 = { px1, py0, 0, cr, cg, cb, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
                    ColorVert v2 = { px1, py1, 0, cr, cg, cb, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
                    ColorVert v3 = { px0, py1, 0, cr, cg, cb, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
                    batch_tri(v0, v1, v2, false);
                    batch_tri(v0, v2, v3, false);
                }
            }
        }
        cx += (float)font_char_advance(ch, style);
    }
    batch_flush();
    if (overflow) apply_base_scissor();
}

/* ================= Direct Single-Pass Display-List Renderer ================= */
static inline ColorVert read_vert(uint32_t v, float fr, float fg, float fb, float fa,
                                  bool use_vc, bool has_alpha, int32_t z_bias,
                                  bool *out_is_3d, uint32_t *out_mat) {
    ColorVert o;
    o.x = (float)(int32_t)mem_r32(v + 0x00) / 4096.0f;
    o.y = (float)(int32_t)mem_r32(v + 0x04) / 4096.0f;
    int32_t z_raw = (int32_t)mem_r32(v + 0x08);
    o.z = norm_z(z_raw - z_bias);
    uint32_t clip = mem_r32(v + 0x10);
    bool is_3d = (clip & 0x20000000u) != 0;
    uint32_t mat = is_3d ? ((clip >> 27) & 3u) : 0u;
    if (out_is_3d) *out_is_3d = is_3d;
    if (out_mat)   *out_mat   = mat;

    if (g_cfg.hd_fog && (clip & 0x80000000u)) {
        o.fog_w    = (z_raw > 0) ? ((float)z_raw / 4096.0f) : 0.0f;
        o.fog_kind = (clip & 0x40000000u) ? 1.0f : 0.0f;
    } else {
        o.fog_w    = 0.0f;
        o.fog_kind = 0.0f;
    }
    if (use_vc) {
        uint32_t c = mem_r32(v + 0x0C);
        unpack_4k(c, &o.r, &o.g, &o.b);
        o.a = has_alpha ? ((float)((c >> 12) & 0xFu) / 15.0f) : 1.0f;
    } else {
        o.r = fr; o.g = fg; o.b = fb; o.a = fa;
    }

    o.fx_u   = 0.0f;
    o.fx_v   = 0.0f;
    o.fx_mat = 0.0f;
    if (g_cfg.hd_shaders && is_3d) {
        if (mat == 2u) {
            float diff = (float)((clip >> 8) & 0xFFu) * (1.35f / 255.0f);
            float spec = (float)((clip >> 16) & 0xFFu) * (0.95f / 255.0f);
            o.r *= diff;
            o.g *= diff;
            o.b *= diff;
            o.fx_mat = 3.0f + spec;
        } else if (mat == 3u) {
            o.fx_mat = 3.06f;
        }
    }
    return o;
}

static void apply_preshaded_tri_sheen(ColorVert *v0, ColorVert *v1, ColorVert *v2) {
    float ymin = v0->y;
    if (v1->y < ymin) ymin = v1->y;
    if (v2->y < ymin) ymin = v2->y;
    float ymax = v0->y;
    if (v1->y > ymax) ymax = v1->y;
    if (v2->y > ymax) ymax = v2->y;
    float span = ymax - ymin;
    if (span > 1.5f) {
        float inv = 1.0f / span;
        v0->fx_v = 0.05f + 0.95f * (1.0f - (v0->y - ymin) * inv);
        v1->fx_v = 0.05f + 0.95f * (1.0f - (v1->y - ymin) * inv);
        v2->fx_v = 0.05f + 0.95f * (1.0f - (v2->y - ymin) * inv);
        v0->fx_mat = v1->fx_mat = v2->fx_mat = 3.06f;
    } else {
        v0->fx_v = v1->fx_v = v2->fx_v = 0.85f;
        v0->fx_mat = v1->fx_mat = v2->fx_mat = 3.10f;
    }
}

typedef struct ScenePrescan {
    int   total_3d_prims;
    bool  has_horizon;
    float horizon_norm;
    bool  has_tint;
    float tint_r, tint_g, tint_b;
} ScenePrescan;

static ScenePrescan prescan_display_list(uint32_t list, float base_far) {
    ScenePrescan ps;
    memset(&ps, 0, sizeof(ps));
    int32_t far_thresh = (int32_t)(base_far * 0.45f * 4096.0f);
    float min_far_y = 1e9f;
    float tr = 0.0f, tg = 0.0f, tb = 0.0f, tw = 0.0f;

    while (list) {
        uint32_t pkt = mem_r32(list);
        if (!pkt) break;
        list += 4;
        uint32_t op = mem_r32(pkt + 4) - 0x70000001u;
        if (op > 24u) continue;
        uint32_t pay = pkt + 8;
        uint32_t clip = mem_r32(pay + 0x10u);
        if ((clip & 0x20000000u) == 0u) continue;

        ps.total_3d_prims++;
        int32_t z_raw = (int32_t)mem_r32(pay + 0x08u);
        if (z_raw > far_thresh) {
            float vy = (float)(int32_t)mem_r32(pay + 0x04u) / 4096.0f;
            if (vy >= s_proj_t - 40.0f && vy <= s_proj_b && vy < min_far_y) {
                min_far_y = vy;
                ps.has_horizon = true;
            }
        }
        float cr, cg, cb;
        unpack_4k(mem_r32(pay + 0x0Cu), &cr, &cg, &cb);
        float mx = cr > cg ? (cr > cb ? cr : cb) : (cg > cb ? cg : cb);
        float mn = cr < cg ? (cr < cb ? cr : cb) : (cg < cb ? cg : cb);
        float sat = (mx > 0.05f) ? ((mx - mn) / mx) : 0.0f;
        if (sat > 0.25f && mx > 0.25f) {
            tr += cr * sat;
            tg += cg * sat;
            tb += cb * sat;
            tw += sat;
        }
    }

    if (ps.has_horizon) {
        float h = (min_far_y - s_proj_t) / (s_proj_b - s_proj_t);
        if (h < 0.16f) h = 0.16f;
        if (h > 0.62f) h = 0.62f;
        ps.horizon_norm = h;
    }
    if (tw > 0.5f) {
        tr /= tw; tg /= tw; tb /= tw;
        float mx = tr > tg ? (tr > tb ? tr : tb) : (tg > tb ? tg : tb);
        if (mx > 0.05f) {
            float s = 0.92f / mx;
            tr *= s; tg *= s; tb *= s;
        }
        ps.has_tint = true;
        ps.tint_r = tr;
        ps.tint_g = tg;
        ps.tint_b = tb;
    }
    return ps;
}

static void capture_3d_bloom(const float *fs_verts) {
    batch_flush();
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);

    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, s_fbo_msaa);
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo_resolve);
    p_glBlitFramebuffer(0, 0, s_fb_w, s_fb_h, 0, 0, s_fb_w, s_fb_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    p_glBindVertexArray(s_vao_tex);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_tex);
    p_glBufferSubData(GL_ARRAY_BUFFER, 0, 24 * (GLsizeiptr)sizeof(float), fs_verts);
    p_glActiveTexture(GL_TEXTURE0);

    /* Bright-pass extract -> bloom tier 1 (1/4 res) */
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom_fbo[0]);
    glViewport(0, 0, s_bloom_w, s_bloom_h);
    p_glUseProgram(s_prog_bloom_extract);
    p_glUniform4f(s_loc_bext_proj, 0.0f, 1.0f, 0.0f, 1.0f);
    p_glUniform1i(s_loc_bext_sam, 0);
    glBindTexture(GL_TEXTURE_2D, s_tex_resolve);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    /* Tier 1 separable Gaussian blur (tight neon core) */
    p_glUseProgram(s_prog_bloom_blur);
    p_glUniform4f(s_loc_bblur_proj, 0.0f, 1.0f, 0.0f, 1.0f);
    p_glUniform1i(s_loc_bblur_sam, 0);

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom_fbo[1]);
    p_glUniform2f(s_loc_bblur_step, 1.15f / (float)s_bloom_w, 0.0f);
    glBindTexture(GL_TEXTURE_2D, s_bloom_tex[0]);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom_fbo[0]);
    p_glUniform2f(s_loc_bblur_step, 0.0f, 1.15f / (float)s_bloom_h);
    glBindTexture(GL_TEXTURE_2D, s_bloom_tex[1]);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    /* Tier 2 separable Gaussian blur at 1/8 res (wide atmospheric neon halo) */
    if (s_bloom2_fbo[0] && s_bloom2_fbo[1] && s_bloom2_w > 0 && s_bloom2_h > 0) {
        glViewport(0, 0, s_bloom2_w, s_bloom2_h);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[1]);
        p_glUniform2f(s_loc_bblur_step, 1.25f / (float)s_bloom2_w, 0.0f);
        glBindTexture(GL_TEXTURE_2D, s_bloom_tex[0]);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[0]);
        p_glUniform2f(s_loc_bblur_step, 0.0f, 1.25f / (float)s_bloom2_h);
        glBindTexture(GL_TEXTURE_2D, s_bloom2_tex[1]);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[1]);
        p_glUniform2f(s_loc_bblur_step, 2.05f / (float)s_bloom2_w, 0.0f);
        glBindTexture(GL_TEXTURE_2D, s_bloom2_tex[0]);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        p_glBindFramebuffer(GL_FRAMEBUFFER, s_bloom2_fbo[0]);
        p_glUniform2f(s_loc_bblur_step, 0.0f, 2.05f / (float)s_bloom2_h);
        glBindTexture(GL_TEXTURE_2D, s_bloom2_tex[1]);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    /* Restore main render FBO and state */
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_msaa);
    glViewport(0, 0, s_fb_w, s_fb_h);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    apply_base_scissor();
}

/* Step authoritative clear-mode-4 BG pulse & post-fade counters (mirrors scene3d.c) */
static InterpRenderFx step_authoritative_render_fx(uint32_t rend) {
    InterpRenderFx fx;
    memset(&fx, 0, sizeof(fx));

    uint32_t cm = mem_r32(rend + 0x2A4u);
    if (cm == 4u) {
        uint32_t cb  = mem_r32(rend + 0x2A8u);
        uint8_t  dir = mem_r8(rend + 0x2ACu);
        if (dir) {
            cb++;
            if (cb == 15u) dir = 0;
        } else {
            cb--;
            if (cb == 0u) dir = 1;
        }
        mem_w32(rend + 0x2A8u, cb);
        mem_w8(rend + 0x2ACu, dir);

        uint32_t bg_col = mem_r32(rend + 0x290u) & 0x0FFFu;
        uint32_t lut = mem_r32(rend + 0x268u);
        uint16_t fill16 = mem_r8(rend + 0x299u) ? 0xFFFFu :
                          (lut ? mem_r16(lut + (((cb & 0xFu) << 12) | bg_col) * 2u) : (uint16_t)bg_col);
        fx.bg_pulse_active = true;
        unpack_4k(fill16, &fx.bg_pulse_r, &fx.bg_pulse_g, &fx.bg_pulse_b);
    }

    uint32_t fade_mode = mem_r32(rend + 0x29Cu);
    if (fade_mode >= 1u && fade_mode <= 4u) {
        uint32_t fade_val = mem_r32(rend + 0x2A0u) & 0xFu;
        bool     is_white = (fade_mode == 1u || fade_mode == 2u);
        /* Match scene3d.c rend_apply_post_fade exactly:
         * 1=to white (level=step), 2=from white (level=15-step),
         * 3=from black (level=step), 4=to black (level=15-step) */
        uint32_t level = (fade_mode == 2u || fade_mode == 4u) ? (15u - fade_val) : fade_val;
        uint32_t tbl   = mem_r32(rend + (is_white ? 0x26Cu : 0x268u));
        float alpha = 0.0f;
        if (tbl) {
            if (is_white) {
                uint16_t mapped = mem_r16(tbl + ((level << 12) | 0x0000u) * 2u);
                alpha = (float)((mapped >> 8) & 0xFu) / 15.0f;
            } else {
                uint16_t mapped = mem_r16(tbl + ((level << 12) | 0x0FFFu) * 2u);
                alpha = (float)(15u - ((mapped >> 8) & 0xFu)) / 15.0f;
            }
        }
        fx.fade_active = (alpha > 0.001f);
        fx.fade_white  = is_white;
        fx.fade_alpha  = alpha;

        uint32_t next_fv = mem_r32(rend + 0x2A0u) + 1u;
        if ((int32_t)next_fv > 15) {
            mem_w32(rend + 0x29Cu, 0u);
            mem_w32(rend + 0x2A0u, 0u);
        } else {
            mem_w32(rend + 0x2A0u, next_fv);
        }
    }

    interp_record_render_fx(&fx);
    return fx;
}

bool gl_renderer_render_display_list(Cpu *cpu, uint32_t rend) {
    if (!s_ready) return false;
    (void)cpu;

    InterpRenderFx fx;
    if (!g_interp_subframe) {
        fx = step_authoritative_render_fx(rend);

        /* In interactive high-FPS mode, defer the actual GL draw to interp_render_frame()
         * so we never waste a GPU pass or double-darken Clear Mode 2/3 motion trails! */
        if (interp_is_active()) {
            s_clear_override = false;
            g_rt.gl_frame_ready = true;
            g_rt.frame_count++;
            g_rt.frame_dirty = true;
            return true;
        }
    } else {
        interp_get_subframe_fx(&fx);
    }

    /* Frame-rate-independent dt_ticks for Clear Mode 2/3 motion trails */
    uint64_t now_us = rt_now_us();
    float dt_ticks = 1.0f;
    if (g_interp_subframe && s_last_gl_render_us > 0 && now_us > s_last_gl_render_us) {
        float period = (float)interp_get_period_us();
        dt_ticks = (float)(now_us - s_last_gl_render_us) / (period > 1000.0f ? period : 46875.0f);
        if (dt_ticks < 0.01f) dt_ticks = 0.01f;
        if (dt_ticks > 1.5f)  dt_ticks = 1.5f;
    }
    s_last_gl_render_us = now_us;

    if (sanitize_msaa_req(g_cfg.msaa_samples) != s_requested_msaa) {
        create_fbos(s_fb_w, s_fb_h);
    }

    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_msaa);
    glViewport(0, 0, s_fb_w, s_fb_h);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
#ifndef SNAKES_GLES3
    if (s_msaa_samples >= 2) glEnable(GL_MULTISAMPLE);
    else glDisable(GL_MULTISAMPLE);
#endif
    glDisable(GL_SCISSOR_TEST);

    s_batch_cnt = 0;

    static const float kFullscreenVerts[24] = {
        0.0f, 0.0f, 0.0f, 1.0f,
        1.0f, 0.0f, 1.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
    };

    /* 1. Clear / Motion Trail + Smooth HD Horizon Fog Target Color */
    uint32_t cm = mem_r32(rend + 0x2A4u);
    bool clear_white = (mem_r8(rend + 0x299u) != 0);
    s_fog_r = 0.0f; s_fog_g = 0.0f; s_fog_b = 0.0f;
    s_fog_active = g_cfg.hd_fog ? 1.0f : 0.0f;
    float base_far = (float)(int32_t)mem_r32(rend + 0x160u) / 4096.0f;
    if (base_far < 2.0f) base_far = 9.125f;
    s_fog_std_start = base_far * 0.40f; /* ~3.65: foreground & immediate tiles 100% vivid */
    s_fog_std_end   = base_far * 1.12f; /* ~10.22: 100% faded strictly before 1.375x far clip */
    s_fog_em_start  = base_far * 0.72f; /* ~6.57: pickups & glowing tiles stay bright in mid-field */
    s_fog_em_end    = base_far * 1.10f; /* ~10.04: glowing objects smoothly dissolve before clip */

    uint32_t list_head = mem_r32(rend + 0x240u);
    ScenePrescan ps = prescan_display_list(list_head, base_far);

    if (s_clear_override && cm == 1u && !clear_white) {
        s_fog_r = s_clear_ovr_r; s_fog_g = s_clear_ovr_g; s_fog_b = s_clear_ovr_b;
        glClearColor(s_clear_ovr_r, s_clear_ovr_g, s_clear_ovr_b, 1.0f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (cm == 1u) {
        if (clear_white) {
            s_fog_r = 1.0f; s_fog_g = 1.0f; s_fog_b = 1.0f;
            glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        } else {
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        }
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (cm == 2u || cm == 3u) {
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        float alpha_tick = 2.0f / 15.0f;
        if (cm == 2u) {
            uint32_t tbl = mem_r32(rend + 0x268u);
            if (tbl) {
                uint16_t mapped = mem_r16(tbl + ((0xEu << 12) | 0x0FFFu) * 2u);
                float a = (float)(15u - ((mapped >> 8) & 0xFu)) / 15.0f;
                if (a >= 0.05f) alpha_tick = a;
            }
        } else {
            uint32_t tbl = mem_r32(rend + 0x26Cu);
            if (tbl) {
                uint16_t mapped = mem_r16(tbl + ((0xEu << 12) | 0x0000u) * 2u);
                float a = (float)((mapped >> 8) & 0xFu) / 15.0f;
                if (a >= 0.05f) alpha_tick = a;
            }
        }
        float alpha_sub = (dt_ticks == 1.0f) ? alpha_tick : (1.0f - powf(1.0f - alpha_tick, dt_ticks));
        float c = (cm == 3u) ? 1.0f : 0.0f;
        s_fog_r = c; s_fog_g = c; s_fog_b = c;
        ColorVert q[4] = {
            { s_proj_l, s_proj_t, 0, c, c, c, alpha_sub, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
            { s_proj_r, s_proj_t, 0, c, c, c, alpha_sub, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
            { s_proj_r, s_proj_b, 0, c, c, c, alpha_sub, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
            { s_proj_l, s_proj_b, 0, c, c, c, alpha_sub, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        };
        batch_tri(q[0], q[1], q[2], false);
        batch_tri(q[0], q[2], q[3], false);
        batch_flush();
    } else if (cm == 4u) {
        if (clear_white) {
            s_fog_r = 1.0f; s_fog_g = 1.0f; s_fog_b = 1.0f;
            glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        } else if (fx.bg_pulse_active) {
            s_fog_r = fx.bg_pulse_r; s_fog_g = fx.bg_pulse_g; s_fog_b = fx.bg_pulse_b;
            glClearColor(fx.bg_pulse_r, fx.bg_pulse_g, fx.bg_pulse_b, 1.0f);
        } else {
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        }
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else if (cm == 5u) {
        if (clear_white) {
            s_fog_r = 1.0f; s_fog_g = 1.0f; s_fog_b = 1.0f;
            glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        } else {
            float br, bg, bb;
            unpack_4k(mem_r32(rend + 0x290u), &br, &bg, &bb);
            s_fog_r = br; s_fog_g = bg; s_fog_b = bb;
            glClearColor(br, bg, bb, 1.0f);
        }
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else {
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
    }

    apply_base_scissor();

    /* 1b. Atmospheric Cyber-Horizon Backdrop & Starfield on dark 3D gameplay frames */
    if (g_cfg.hd_shaders && s_prog_sky && cm == 1u && !clear_white && !s_clear_override &&
        ps.total_3d_prims >= 12) {
        if (ps.has_horizon) {
            s_sky_horizon = s_sky_inited ? (s_sky_horizon * 0.85f + ps.horizon_norm * 0.15f) : ps.horizon_norm;
        }
        if (ps.has_tint) {
            if (!s_sky_inited) {
                s_sky_tint_r = ps.tint_r; s_sky_tint_g = ps.tint_g; s_sky_tint_b = ps.tint_b;
            } else {
                s_sky_tint_r = s_sky_tint_r * 0.90f + ps.tint_r * 0.10f;
                s_sky_tint_g = s_sky_tint_g * 0.90f + ps.tint_g * 0.10f;
                s_sky_tint_b = s_sky_tint_b * 0.90f + ps.tint_b * 0.10f;
            }
        }
        s_sky_inited = true;

        float sky_t = interp_is_active()
                    ? (float)fmod((double)rt_now_us() * 1e-6, 3600.0)
                    : (float)(g_rt.frame_count % 60000u) * 0.047f;
        float asp = (float)s_fb_w / (float)(s_fb_h > 0 ? s_fb_h : 1);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        p_glUseProgram(s_prog_sky);
        p_glUniform4f(s_loc_sky_proj, 0.0f, 1.0f, 0.0f, 1.0f);
        p_glUniform4f(s_loc_sky_params, s_sky_horizon, sky_t, asp, 1.0f);
        p_glUniform4f(s_loc_sky_tint, s_sky_tint_r, s_sky_tint_g, s_sky_tint_b, 1.0f);
        p_glBindVertexArray(s_vao_tex);
        p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo_tex);
        p_glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(kFullscreenVerts), kFullscreenVerts);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        /* Match horizon fog mist seamlessly to the cyber-horizon band */
        if (g_cfg.hd_fog) {
            s_fog_r = 0.018f + s_sky_tint_r * 0.24f;
            s_fog_g = 0.030f + s_sky_tint_g * 0.24f;
            s_fog_b = 0.068f + s_sky_tint_b * 0.24f;
        }
    }

    bool bloom_eligible = (g_cfg.hd_bloom && !clear_white && cm != 3u &&
                           s_prog_bloom_extract != 0 && s_prog_bloom_blur != 0 &&
                           s_bloom_fbo[0] != 0 && s_bloom_fbo[1] != 0 &&
                           s_bloom_w > 0 && s_bloom_h > 0);
    bool bloom_captured = false;
    int  prim_3d_count  = 0;

    /* 2. Stream all display-list packets directly to GPU batches */
    int32_t z_bias = (int32_t)mem_r32(rend + 0x250u);
    uint32_t list  = list_head;
    uint16_t text_buf[256];

    while (list) {
        uint32_t pkt = mem_r32(list);
        if (!pkt) break;
        list += 4;

        uint32_t op  = mem_r32(pkt + 4) - 0x70000001u;
        uint32_t pay = pkt + 8;

        /* Snapshot 3D neon scene for bloom right before post-3D 2D HUD / text / sprites */
        bool is_post_3d_hud = (op == 26u || op == 27u) ||
                              (op <= 24u && (mem_r32(pay + 0x10u) & 0x20000000u) == 0u);
        if (bloom_eligible && !bloom_captured && prim_3d_count >= 12 && is_post_3d_hud) {
            capture_3d_bloom(kFullscreenVerts);
            bloom_captured = true;
        }

        switch (op) {
            case 0: case 2: case 16: {
                float r, g, b; unpack_4k(mem_r32(pay + 0x0C), &r, &g, &b);
                bool is_3d = false;
                ColorVert v0 = read_vert(pay,      r, g, b, 1.0f, false, false, 0, &is_3d, NULL);
                ColorVert v1 = read_vert(pay + 20, r, g, b, 1.0f, false, false, 0, NULL,   NULL);
                batch_line(&v0, &v1, (op == 16) ? 0.90f : 1.00f, false, is_3d);
                if (is_3d) prim_3d_count++;
                break;
            }
            case 5: {
                bool is_3d = false;
                ColorVert v0 = read_vert(pay,      0, 0, 0, 1.0f, true, false, 0, &is_3d, NULL);
                ColorVert v1 = read_vert(pay + 20, 0, 0, 0, 1.0f, true, false, 0, NULL,   NULL);
                batch_line(&v0, &v1, 1.00f, false, is_3d);
                if (is_3d) prim_3d_count++;
                break;
            }
            case 8: case 15: {
                float r, g, b; unpack_4k(mem_r32(pay + 0x0C), &r, &g, &b);
                int32_t zb = (op == 15) ? z_bias : 0;
                bool is_3d = false;
                ColorVert v0 = read_vert(pay,      r, g, b, 1.0f, false, false, zb, &is_3d, NULL);
                ColorVert v1 = read_vert(pay + 20, r, g, b, 1.0f, false, false, zb, NULL,   NULL);
                batch_line(&v0, &v1, 1.00f, true, is_3d || true);
                prim_3d_count++;
                break;
            }
            case 11: {
                ColorVert v0 = read_vert(pay,      0, 0, 0, 1.0f, true, false, 0, NULL, NULL);
                ColorVert v1 = read_vert(pay + 20, 0, 0, 0, 1.0f, true, false, 0, NULL, NULL);
                batch_line(&v0, &v1, 1.00f, true, true);
                prim_3d_count++;
                break;
            }
            case 1: case 3: case 9: {
                float r, g, b; unpack_4k(mem_r32(pay + 0x0C), &r, &g, &b);
                bool depth = (op == 9);
                bool is_3d = false;
                uint32_t mat = 0u;
                ColorVert v0 = read_vert(pay,      r, g, b, 1.0f, false, false, 0, &is_3d, &mat);
                ColorVert v1 = read_vert(pay + 20, r, g, b, 1.0f, false, false, 0, NULL,   NULL);
                ColorVert v2 = read_vert(pay + 40, r, g, b, 1.0f, false, false, 0, NULL,   NULL);
                if (g_cfg.hd_shaders && is_3d && mat == 3u) {
                    apply_preshaded_tri_sheen(&v0, &v1, &v2);
                }
                batch_tri(v0, v1, v2, depth);
                if (depth || is_3d) prim_3d_count++;
                break;
            }
            case 6: case 12: case 13: {
                bool alpha = (op == 13);
                bool depth = (op != 6);
                bool is_3d = false;
                uint32_t mat = 0u;
                ColorVert v0 = read_vert(pay,      0, 0, 0, 1.0f, true, alpha, 0, &is_3d, &mat);
                ColorVert v1 = read_vert(pay + 20, 0, 0, 0, 1.0f, true, alpha, 0, NULL,   NULL);
                ColorVert v2 = read_vert(pay + 40, 0, 0, 0, 1.0f, true, alpha, 0, NULL,   NULL);
                if (g_cfg.hd_shaders && is_3d && mat == 3u) {
                    apply_preshaded_tri_sheen(&v0, &v1, &v2);
                }
                batch_tri(v0, v1, v2, depth);
                if (depth || is_3d) prim_3d_count++;
                break;
            }
            case 14: {
                ColorVert v0 = read_vert(pay, 0, 0, 0, 1.0f, true, false, 0, NULL, NULL);
                if (g_cfg.hd_shaders) {
                    float rad = 2.35f;
                    ColorVert q0 = { v0.x - rad, v0.y - rad, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind, -1.0f, -1.0f, 5.0f };
                    ColorVert q1 = { v0.x + rad, v0.y - rad, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind,  1.0f, -1.0f, 5.0f };
                    ColorVert q2 = { v0.x + rad, v0.y + rad, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind,  1.0f,  1.0f, 5.0f };
                    ColorVert q3 = { v0.x - rad, v0.y + rad, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind, -1.0f,  1.0f, 5.0f };
                    batch_tri(q0, q1, q2, false);
                    batch_tri(q0, q2, q3, false);
                } else {
                    ColorVert q0 = { v0.x - 1.5f, v0.y - 1.5f, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind, 0.0f, 0.0f, 0.0f };
                    ColorVert q1 = { v0.x + 1.5f, v0.y - 1.5f, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind, 0.0f, 0.0f, 0.0f };
                    ColorVert q2 = { v0.x + 1.5f, v0.y + 1.5f, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind, 0.0f, 0.0f, 0.0f };
                    ColorVert q3 = { v0.x - 1.5f, v0.y + 1.5f, v0.z, v0.r, v0.g, v0.b, 1.0f, v0.fog_w, v0.fog_kind, 0.0f, 0.0f, 0.0f };
                    batch_tri(q0, q1, q2, true);
                    batch_tri(q0, q2, q3, true);
                }
                prim_3d_count++;
                break;
            }
            case 17: {
                float r, g, b; unpack_4k(mem_r32(pay + 0x0C), &r, &g, &b);
                ColorVert v[4];
                bool is_3d = false;
                uint32_t mat = 0u;
                for (int k = 0; k < 4; k++) {
                    v[k] = read_vert(pay + (uint32_t)k * 20u, r, g, b, 1.0f, false, false, 0,
                                     k == 0 ? &is_3d : NULL, k == 0 ? &mat : NULL);
                }
                if (g_cfg.hd_shaders && is_3d && mat == 1u) {
                    static const float q_u[4] = { -1.0f,  1.0f, 1.0f, -1.0f };
                    static const float q_v[4] = { -1.0f, -1.0f, 1.0f,  1.0f };
                    for (int k = 0; k < 4; k++) {
                        v[k].fx_u = q_u[k];
                        v[k].fx_v = q_v[k];
                        v[k].fx_mat = 1.0f;
                    }
                }
                batch_tri(v[0], v[1], v[2], false);
                batch_tri(v[0], v[2], v[3], false);
                if (is_3d) prim_3d_count++;
                break;
            }
            case 21: {
                float r, g, b; unpack_4k(mem_r32(pay + 0x0C), &r, &g, &b);
                ColorVert v[6];
                bool is_3d = false;
                uint32_t mat = 0u;
                for (int k = 0; k < 6; k++) {
                    v[k] = read_vert(pay + (uint32_t)k * 20u, r, g, b, 1.0f, false, false, 0,
                                     k == 0 ? &is_3d : NULL, k == 0 ? &mat : NULL);
                }
                if (g_cfg.hd_shaders && is_3d && mat == 1u) {
                    ColorVert vc = v[0];
                    vc.x = vc.y = vc.z = vc.fog_w = 0.0f;
                    for (int k = 0; k < 6; k++) {
                        vc.x += v[k].x; vc.y += v[k].y; vc.z += v[k].z; vc.fog_w += v[k].fog_w;
                        v[k].fx_u = 1.0f;
                        v[k].fx_v = (k == 0 || k == 5) ? -0.6f : ((k == 2 || k == 3) ? 0.6f : 0.0f);
                        v[k].fx_mat = 2.0f;
                    }
                    vc.x /= 6.0f; vc.y /= 6.0f; vc.z /= 6.0f; vc.fog_w /= 6.0f;
                    vc.fx_u = 0.0f; vc.fx_v = 0.0f; vc.fx_mat = 2.0f;
                    for (int k = 0; k < 6; k++) {
                        batch_tri(vc, v[k], v[(k + 1) % 6], false);
                    }
                } else if (g_cfg.hd_shaders && !is_3d && (r + g + b >= 0.04f)) {
                    float ymin = v[0].y, ymax = v[0].y;
                    ColorVert vc = v[0];
                    vc.x = vc.y = vc.z = 0.0f;
                    for (int k = 0; k < 6; k++) {
                        if (v[k].y < ymin) ymin = v[k].y;
                        if (v[k].y > ymax) ymax = v[k].y;
                        vc.x += v[k].x; vc.y += v[k].y; vc.z += v[k].z;
                    }
                    vc.x /= 6.0f; vc.y /= 6.0f; vc.z /= 6.0f;
                    float inv_span = (ymax - ymin > 1.0f) ? (1.0f / (ymax - ymin)) : 0.0f;
                    vc.fx_u = 0.0f;
                    vc.fx_v = (vc.y - ymin) * inv_span;
                    vc.fx_mat = 6.0f;
                    for (int k = 0; k < 6; k++) {
                        v[k].fx_u = 1.0f;
                        v[k].fx_v = (v[k].y - ymin) * inv_span;
                        v[k].fx_mat = 6.0f;
                    }
                    for (int k = 0; k < 6; k++) {
                        batch_tri(vc, v[k], v[(k + 1) % 6], false);
                    }
                } else {
                    for (int k = 1; k < 5; k++) batch_tri(v[0], v[k], v[k + 1], false);
                }
                if (is_3d) prim_3d_count++;
                break;
            }
            case 26: {
                uint32_t slen = mem_r32(pay + 0x20);
                if (slen == 0 || slen > 256) break;
                batch_flush();
                int32_t box_x  = (int32_t)mem_r32(pay + 0x00);
                int32_t box_w  = (int32_t)mem_r32(pay + 0x04);
                int32_t scroll = (int32_t)mem_r32(pay + 0x08);
                int32_t box_y  = (int32_t)mem_r32(pay + 0x0C);
                int32_t box_h  = (int32_t)mem_r32(pay + 0x10);
                int32_t fid    = (int32_t)mem_r32(pay + 0x14);
                int     style  = (fid == 1) ? 1 : ((fid == 2) ? 2 : 0);
                int     align  = (int)mem_r32(pay + 0x18);
                float   tr, tg, tb;
                unpack_4k(mem_r32(pay + 0x1C), &tr, &tg, &tb);
                for (uint32_t i = 0; i < slen; i++) {
                    text_buf[i] = mem_r16(pay + 0x24 + i * 2u);
                }
                draw_text_prim(text_buf, (int)slen, style, align,
                               (float)box_x, (float)box_w, (float)box_y, (float)box_h,
                               (float)scroll, tr, tg, tb);
                break;
            }
            case 27: {
                uint32_t spr = mem_r32(pay + 0x1C);
                if (!spr || mem_r8(spr + 0x2C) == 0) break;
                int32_t  cmd_x    = (int32_t)mem_r32(pay + 0x00);
                int32_t  cmd_y    = (int32_t)mem_r32(pay + 0x04);
                int32_t  crop_fp  = (int32_t)mem_r32(pay + 0x08);
                uint16_t tint_val = mem_r16(pay + 0x0C);
                uint32_t alpha_lv = mem_r32(pay + 0x10) & 0xFu;
                int32_t  req_frm  = (int32_t)mem_r32(pay + 0x14);
                uint8_t  flags    = mem_r8(pay + 0x18);

                int32_t  hot_x    = (int32_t)mem_r32(spr + 0x04);
                int32_t  hot_y    = (int32_t)mem_r32(spr + 0x08);
                uint32_t frms_arr = mem_r32(spr + 0x0C);
                int32_t  num_frms = (int32_t)mem_r32(spr + 0x18);
                int32_t  w        = (int32_t)mem_r32(spr + 0x1C);
                int32_t  h        = (int32_t)mem_r32(spr + 0x20);
                uint8_t  has_mask = mem_r8(spr + 0x24);
                int32_t  def_frm  = (int32_t)mem_r32(spr + 0x28);
                int32_t  scale    = (int32_t)mem_r32(spr + 0x30) + 1;
                if (!frms_arr || num_frms <= 0 || w <= 0 || h <= 0) break;

                int frame = (flags & 0x02u) ? req_frm : def_frm;
                while (frame < 0) frame += num_frms;
                while (frame >= num_frms) frame -= num_frms;

                uint32_t pix_addr = mem_r32(frms_arr + (uint32_t)frame * 4u);
                GLuint tex = get_sprite_texture(pix_addr, w, h, has_mask);
                if (!tex) break;

                float u_max = 1.0f, draw_w = (float)w;
                if (flags & 0x20u) {
                    float frac = (float)crop_fp / 4096.0f;
                    if (frac < 0.0f) frac = 0.0f;
                    if (frac > 1.0f) frac = 1.0f;
                    draw_w = (float)w * frac;
                    u_max = frac;
                    if (draw_w <= 0.0f) break;
                }

                float dx0 = (float)(cmd_x - hot_x * scale);
                float dy0 = (float)(cmd_y - hot_y * scale);
                if (g_interp_subframe && (spr == g_gl_bg_spr_a || spr == g_gl_bg_spr_b)) {
                    dx0 += g_gl_sprite_subpx_x;
                    dy0 += g_gl_sprite_subpx_y;
                }
                float dx1 = dx0 + draw_w * (float)scale;
                float dy1 = dy0 + (float)(h * scale);

                float tr = 1.0f, tg = 1.0f, tb = 1.0f, ta = 1.0f;
                int spr_mode = 0;
                if (flags & 0x01u) {
                    unpack_4k(tint_val, &tr, &tg, &tb);
                    spr_mode = has_mask ? 1 : 2;
                } else if (flags & 0x10u) {
                    uint32_t tbl = mem_r32(rend + 0x268u);
                    if (tbl) {
                        uint16_t mapped = mem_r16(tbl + ((alpha_lv << 12) | 0x0FFFu) * 2u);
                        ta = (float)((mapped >> 8) & 0xFu) / 15.0f;
                    } else {
                        ta = (float)(15u - alpha_lv) / 15.0f;
                    }
                }
                batch_flush();
                draw_tex_quad(tex, dx0, dy0, dx1, dy1, 0.0f, 0.0f, u_max, 1.0f,
                              tr, tg, tb, ta, spr_mode);
                break;
            }
            default:
                break;
        }
    }
    batch_flush();

    /* Capture bloom at end of 3D pass if the frame had 3D geometry with no trailing 2D HUD */
    if (bloom_eligible && !bloom_captured && prim_3d_count >= 12) {
        capture_3d_bloom(kFullscreenVerts);
        bloom_captured = true;
    }

    /* 3. Fade post-process */
    if (fx.fade_active && fx.fade_alpha > 0.001f) {
        glDisable(GL_SCISSOR_TEST);
        float c = fx.fade_white ? 1.0f : 0.0f;
        ColorVert q[4] = {
            { s_proj_l, s_proj_t, 0, c, c, c, fx.fade_alpha, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
            { s_proj_r, s_proj_t, 0, c, c, c, fx.fade_alpha, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
            { s_proj_r, s_proj_b, 0, c, c, c, fx.fade_alpha, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
            { s_proj_l, s_proj_b, 0, c, c, c, fx.fade_alpha, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        };
        batch_tri(q[0], q[1], q[2], false);
        batch_tri(q[0], q[2], q[3], false);
        batch_flush();
    }

    /* 4. Resolve draw FBO -> texture FBO + dual-scale Screen-Blended 3D Neon Bloom */
    glDisable(GL_SCISSOR_TEST);
    if (s_fbo_msaa != s_fbo_resolve) {
        p_glBindFramebuffer(GL_READ_FRAMEBUFFER, s_fbo_msaa);
        p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo_resolve);
        p_glBlitFramebuffer(0, 0, s_fb_w, s_fb_h, 0, 0, s_fb_w, s_fb_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    if (bloom_captured) {
        float fade_atten = fx.fade_active ? (1.0f - fx.fade_alpha) : 1.0f;
        float int1 = (g_cfg.hd_shaders ? 0.36f : 0.44f) * fade_atten;
        float int2 = (g_cfg.hd_shaders && s_bloom2_tex[0]) ? (0.30f * fade_atten) : 0.0f;
        if (int1 > 0.01f || int2 > 0.01f) {
            p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo_resolve);
            glViewport(0, 0, s_fb_w, s_fb_h);
            glDisable(GL_SCISSOR_TEST);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            /* Screen blend prevents overlapping neon glows from clipping to flat white */
            glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ONE);
            float old_l = s_proj_l, old_r = s_proj_r, old_t = s_proj_t, old_b = s_proj_b;
            s_proj_l = 0.0f; s_proj_r = 1.0f;
            s_proj_t = 0.0f; s_proj_b = 1.0f;
            if (int1 > 0.01f) {
                draw_tex_quad(s_bloom_tex[0], 0.0f, 0.0f, 1.0f, 1.0f,
                              0.0f, 1.0f, 1.0f, 0.0f,
                              1.0f, 1.0f, 1.0f, int1, 5);
            }
            if (int2 > 0.01f) {
                draw_tex_quad(s_bloom2_tex[0], 0.0f, 0.0f, 1.0f, 1.0f,
                              0.0f, 1.0f, 1.0f, 0.0f,
                              1.0f, 1.0f, 1.0f, int2, 5);
            }
            s_proj_l = old_l; s_proj_r = old_r; s_proj_t = old_t; s_proj_b = old_b;
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!s_checked_err) {
        GLenum err = glGetError();
        if (err != GL_NO_ERROR) GL_LOG("[GL WARN] first frame glGetError() = 0x%X\n", err);
        s_checked_err = true;
    }

    s_has_valid_gl_frame = true;
    g_rt.gl_frame_ready = true;
    s_clear_override = false;
    if (!g_interp_subframe) {
        g_rt.frame_count++;
        g_rt.frame_dirty = true;
    }
    return true;
}

/* ================= Optional Compact FPS / Frame-Time HUD ================= */
static void draw_fps_overlay(int dst_w, int dst_h) {
    uint64_t now_ns = SDL_GetTicksNS();
    if (s_fps_last_ns != 0 && now_ns > s_fps_last_ns) {
        float dt_ms = (float)(now_ns - s_fps_last_ns) / 1000000.0f;
        if (dt_ms >= 0.5f && dt_ms <= 250.0f) {
            s_fps_dt_ms = s_fps_dt_ms * 0.90f + dt_ms * 0.10f;
        }
    }
    s_fps_last_ns = now_ns;

    if (s_fps_label[0] == '\0' || now_ns - s_fps_update_ns >= 250000000ull) {
        s_fps_update_ns = now_ns;
        float fps = (s_fps_dt_ms > 0.05f) ? (1000.0f / s_fps_dt_ms) : 0.0f;
        snprintf(s_fps_label, sizeof(s_fps_label), "%d FPS  %.1fms",
                 (int)(fps + 0.5f), (double)s_fps_dt_ms);
    }

    int len = (int)strlen(s_fps_label);
    if (len <= 0 || len > 31) return;
    uint16_t u16[32];
    for (int i = 0; i < len; i++) u16[i] = (uint16_t)(unsigned char)s_fps_label[i];

    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float aspect = (float)dst_w / (float)(dst_h > 0 ? dst_h : 1);
    if (aspect >= orig_aspect) {
        float half_w = aspect * (float)SCREEN_H * 0.5f;
        s_proj_l = 88.0f - half_w;
        s_proj_r = 88.0f + half_w;
        s_proj_t = 0.0f;
        s_proj_b = (float)SCREEN_H;
    } else {
        float half_h = ((float)SCREEN_W / (aspect > 0.01f ? aspect : 0.01f)) * 0.5f;
        s_proj_l = 0.0f;
        s_proj_r = (float)SCREEN_W;
        s_proj_t = 104.0f - half_h;
        s_proj_b = 104.0f + half_h;
    }

    float text_w = 0.0f;
    if (g_cfg.hd_font && s_ft_ready) {
        for (int i = 0; i < len; i++) text_w += ft_get_glyph(1, u16[i])->adv;
    } else {
        for (int i = 0; i < len; i++) text_w += (float)font_char_advance(u16[i], 1);
    }
    float pill_w = text_w + 10.0f;
    float pill_h = 12.0f;
    float cx = (s_proj_l + s_proj_r) * 0.5f;
    float x0 = cx - pill_w * 0.5f;
    float x1 = cx + pill_w * 0.5f;
    float y1 = s_proj_b - 2.5f;
    float y0 = y1 - pill_h;

    float old_fog = s_fog_active;
    s_fog_active = 0.0f;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    /* Semi-transparent dark pill + crisp neon border */
    ColorVert bg[4] = {
        { x0, y0, 0, 0.02f, 0.05f, 0.08f, 0.74f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x1, y0, 0, 0.02f, 0.05f, 0.08f, 0.74f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x1, y1, 0, 0.02f, 0.05f, 0.08f, 0.74f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x0, y1, 0, 0.02f, 0.05f, 0.08f, 0.74f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    };
    batch_tri(bg[0], bg[1], bg[2], false);
    batch_tri(bg[0], bg[2], bg[3], false);
    ColorVert bd[4] = {
        { x0, y0, 0, 0.15f, 0.90f, 0.78f, 0.55f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x1, y0, 0, 0.15f, 0.90f, 0.78f, 0.55f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x1, y1, 0, 0.15f, 0.90f, 0.78f, 0.55f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x0, y1, 0, 0.15f, 0.90f, 0.78f, 0.55f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    };
    batch_line(&bd[0], &bd[1], 0.55f, false, false);
    batch_line(&bd[1], &bd[2], 0.55f, false, false);
    batch_line(&bd[2], &bd[3], 0.55f, false, false);
    batch_line(&bd[3], &bd[0], 0.55f, false, false);
    batch_flush();

    draw_text_prim(u16, len, 1, 0, x0, pill_w, y0, pill_h, 0.0f, 0.52f, 1.0f, 0.86f);
    s_fog_active = old_fog;
}

/* ================= Snakes-Styled 2D UI Overlay Primitives ================= */
static int   s_ui_vp_x = 0, s_ui_vp_y_gl = 0, s_ui_vp_w = 1, s_ui_vp_h = 1;
static float s_ui_saved_fog = 0.0f;
static float s_ui_saved_l = 0.0f, s_ui_saved_r = 176.0f, s_ui_saved_t = 0.0f, s_ui_saved_b = 208.0f;

void gl_ui_begin(int vp_x, int vp_y_gl, int vp_w, int vp_h,
                 float *out_l, float *out_r, float *out_t, float *out_b) {
    s_ui_vp_x    = vp_x;
    s_ui_vp_y_gl = vp_y_gl;
    s_ui_vp_w    = (vp_w > 0) ? vp_w : 1;
    s_ui_vp_h    = (vp_h > 0) ? vp_h : 1;
    s_ui_saved_fog = s_fog_active;
    s_ui_saved_l = s_proj_l; s_ui_saved_r = s_proj_r;
    s_ui_saved_t = s_proj_t; s_ui_saved_b = s_proj_b;

    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float aspect = (float)s_ui_vp_w / (float)s_ui_vp_h;
    if (aspect >= orig_aspect) {
        float half_w = aspect * (float)SCREEN_H * 0.5f;
        s_proj_l = 88.0f - half_w;
        s_proj_r = 88.0f + half_w;
        s_proj_t = 0.0f;
        s_proj_b = (float)SCREEN_H;
    } else {
        float half_h = ((float)SCREEN_W / (aspect > 0.01f ? aspect : 0.01f)) * 0.5f;
        s_proj_l = 0.0f;
        s_proj_r = (float)SCREEN_W;
        s_proj_t = 104.0f - half_h;
        s_proj_b = 104.0f + half_h;
    }
    if (out_l) *out_l = s_proj_l;
    if (out_r) *out_r = s_proj_r;
    if (out_t) *out_t = s_proj_t;
    if (out_b) *out_b = s_proj_b;

    s_fog_active = 0.0f;
    glViewport(s_ui_vp_x, s_ui_vp_y_gl, s_ui_vp_w, s_ui_vp_h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void gl_ui_end(void) {
    batch_flush();
    glDisable(GL_SCISSOR_TEST);
    s_fog_active = s_ui_saved_fog;
    s_proj_l = s_ui_saved_l; s_proj_r = s_ui_saved_r;
    s_proj_t = s_ui_saved_t; s_proj_b = s_ui_saved_b;
}

void gl_ui_set_scissor(bool enable, float vx0, float vy0, float vx1, float vy1) {
    batch_flush();
    if (!enable) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    float sx = (float)s_ui_vp_w / (s_proj_r - s_proj_l);
    float sy = (float)s_ui_vp_h / (s_proj_b - s_proj_t);
    int x0 = s_ui_vp_x + (int)floorf((vx0 - s_proj_l) * sx);
    int x1 = s_ui_vp_x + (int)ceilf((vx1 - s_proj_l) * sx);
    int y_top = (int)floorf((vy0 - s_proj_t) * sy);
    int y_bot = (int)ceilf((vy1 - s_proj_t) * sy);
    int gl_y = s_ui_vp_y_gl + (s_ui_vp_h - y_bot);
    int gl_w = x1 - x0;
    int gl_h = y_bot - y_top;
    if (gl_w < 0) gl_w = 0;
    if (gl_h < 0) gl_h = 0;
    glEnable(GL_SCISSOR_TEST);
    glScissor(x0, gl_y, gl_w, gl_h);
}

void gl_ui_fill_rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
    ColorVert q[4] = {
        { x0, y0, 0, r, g, b, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x1, y0, 0, r, g, b, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x1, y1, 0, r, g, b, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
        { x0, y1, 0, r, g, b, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    };
    batch_tri(q[0], q[1], q[2], false);
    batch_tri(q[0], q[2], q[3], false);
}

void gl_ui_line(float x0, float y0, float x1, float y1, float r, float g, float b, float a, float width) {
    ColorVert v0 = { x0, y0, 0, r, g, b, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    ColorVert v1 = { x1, y1, 0, r, g, b, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    batch_line(&v0, &v1, width, false, false);
}

void gl_ui_hex_bar(float x0, float y0, float x1, float y1, float chamfer,
                   float r_top, float g_top, float b_top,
                   float r_bot, float g_bot, float b_bot, float a,
                   float br, float bg, float bb, float ba, float border_w, bool with_rails) {
    float w = x1 - x0;
    float h = y1 - y0;
    if (w <= 0.5f || h <= 0.5f) return;
    float c = chamfer;
    if (c > w * 0.35f) c = w * 0.35f;
    if (c > h * 0.5f)  c = h * 0.5f;
    float ym = (y0 + y1) * 0.5f;
    float rm = (r_top + r_bot) * 0.5f;
    float gm = (g_top + g_bot) * 0.5f;
    float bm = (b_top + b_bot) * 0.5f;

    /* 6-vertex pointed hexagon (matches Snakes' CMenuItem geometry) */
    ColorVert p[6] = {
        { x0,     ym, 0, rm,    gm,    bm,    a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* Left tip */
        { x0 + c, y0, 0, r_top, g_top, b_top, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* Top-left */
        { x1 - c, y0, 0, r_top, g_top, b_top, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* Top-right */
        { x1,     ym, 0, rm,    gm,    bm,    a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* Right tip */
        { x1 - c, y1, 0, r_bot, g_bot, b_bot, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* Bottom-right */
        { x0 + c, y1, 0, r_bot, g_bot, b_bot, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* Bottom-left */
    };
    batch_tri(p[0], p[1], p[5], false);
    batch_tri(p[1], p[2], p[4], false);
    batch_tri(p[1], p[4], p[5], false);
    batch_tri(p[2], p[3], p[4], false);

    if (ba > 0.01f && border_w > 0.05f) {
        ColorVert o[6];
        for (int i = 0; i < 6; i++) {
            o[i] = p[i];
            o[i].r = br; o[i].g = bg; o[i].b = bb; o[i].a = ba;
        }
        for (int i = 0; i < 6; i++) {
            batch_line(&o[i], &o[(i + 1) % 6], border_w, false, false);
        }
        if (with_rails) {
            ColorVert rl0 = { x0 - 4.0f, ym, 0, br, bg, bb, ba * 0.72f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            ColorVert rl1 = { x0,        ym, 0, br, bg, bb, ba * 0.90f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            ColorVert rr0 = { x1,        ym, 0, br, bg, bb, ba * 0.90f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            ColorVert rr1 = { x1 + 4.0f, ym, 0, br, bg, bb, ba * 0.72f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            batch_line(&rl0, &rl1, border_w * 0.85f, false, false);
            batch_line(&rr0, &rr1, border_w * 0.85f, false, false);
        }
    }
}

void gl_ui_panel(float x0, float y0, float x1, float y1, float bevel,
                 float r_top, float g_top, float b_top,
                 float r_bot, float g_bot, float b_bot, float a,
                 float br, float bg, float bb, float ba, float border_w) {
    float w = x1 - x0;
    float h = y1 - y0;
    if (w <= 0.1f || h <= 0.1f) return;
    float c = bevel;
    if (c > w * 0.25f) c = w * 0.25f;
    if (c > h * 0.25f) c = h * 0.25f;
    if (c < 0.0f) c = 0.0f;

    float t1 = c / h;
    float t2 = 1.0f - t1;
    float r1 = r_top + (r_bot - r_top) * t1;
    float g1 = g_top + (g_bot - g_top) * t1;
    float b1 = b_top + (b_bot - b_top) * t1;
    float r2 = r_top + (r_bot - r_top) * t2;
    float g2 = g_top + (g_bot - g_top) * t2;
    float b2 = b_top + (b_bot - b_top) * t2;

    /* 8-vertex chamfered octagon: crisp straight vertical sides + Snakes 45-deg corner bevels */
    ColorVert p[8] = {
        { x0 + c, y0,     0, r_top, g_top, b_top, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 0: top-left */
        { x1 - c, y0,     0, r_top, g_top, b_top, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 1: top-right */
        { x1,     y0 + c, 0, r1,    g1,    b1,    a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 2: right-top */
        { x1,     y1 - c, 0, r2,    g2,    b2,    a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 3: right-bot */
        { x1 - c, y1,     0, r_bot, g_bot, b_bot, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 4: bot-right */
        { x0 + c, y1,     0, r_bot, g_bot, b_bot, a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 5: bot-left */
        { x0,     y1 - c, 0, r2,    g2,    b2,    a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 6: left-bot */
        { x0,     y0 + c, 0, r1,    g1,    b1,    a, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, /* 7: left-top */
    };
    for (int i = 1; i <= 6; i++) {
        batch_tri(p[0], p[i], p[i + 1], false);
    }

    if (ba > 0.01f && border_w > 0.05f) {
        ColorVert o[8];
        for (int i = 0; i < 8; i++) {
            o[i] = p[i];
            o[i].r = br; o[i].g = bg; o[i].b = bb; o[i].a = ba;
        }
        for (int i = 0; i < 8; i++) {
            batch_line(&o[i], &o[(i + 1) % 8], border_w, false, false);
        }
    }
}

void gl_ui_text(const char *ascii, float x, float y, float w, float h,
                int style, int align, float scale,
                float r, float g, float b, float a) {
    if (!ascii || !ascii[0]) return;
    batch_flush();
    int len = (int)strlen(ascii);
    if (len > 127) len = 127;

    if (s_ft_ready) {
        float total_w = 0.0f;
        for (int i = 0; i < len; i++) {
            total_w += ft_get_glyph(style, (uint16_t)(unsigned char)ascii[i])->adv * scale;
        }
        /* Auto-fit gently if text is slightly wider than its box */
        float eff_scale = scale;
        if (w > 2.0f && total_w > w) {
            eff_scale = scale * (w / total_w);
            total_w = w;
        }
        float tx = x;
        if (w > 0.0f) {
            if (align == 0)      tx += (w - total_w) * 0.5f;
            else if (align == 2) tx += (w - total_w);
        }
        float cap_h = ((style == 2) ? 12.0f : (style == 1 ? 7.8f : 7.4f)) * eff_scale;
        float base_y = y + ((h > 0.0f) ? ((h + cap_h) * 0.5f) : (10.0f * eff_scale));

        /* Subtle drop shadow for razor-sharp contrast over bright neon arenas */
        float sx = tx;
        for (int i = 0; i < len; i++) {
            const AtlasGlyph *ag = ft_get_glyph(style, (uint16_t)(unsigned char)ascii[i]);
            if (ag->bw > 0.0f && ag->bh > 0.0f) {
                float gx0 = sx + ag->bl * eff_scale + 0.45f;
                float gy0 = base_y - ag->bt * eff_scale + 0.50f;
                draw_tex_quad(s_atlas_tex, gx0, gy0,
                              gx0 + ag->bw * eff_scale, gy0 + ag->bh * eff_scale,
                              ag->u0, ag->v0, ag->u1, ag->v1,
                              0.0f, 0.0f, 0.04f, a * 0.72f, 3);
            }
            sx += ag->adv * eff_scale;
        }
        float cx = tx;
        for (int i = 0; i < len; i++) {
            const AtlasGlyph *ag = ft_get_glyph(style, (uint16_t)(unsigned char)ascii[i]);
            if (ag->bw > 0.0f && ag->bh > 0.0f) {
                float gx0 = cx + ag->bl * eff_scale;
                float gy0 = base_y - ag->bt * eff_scale;
                draw_tex_quad(s_atlas_tex, gx0, gy0,
                              gx0 + ag->bw * eff_scale, gy0 + ag->bh * eff_scale,
                              ag->u0, ag->v0, ag->u1, ag->v1,
                              r, g, b, a, 3);
            }
            cx += ag->adv * eff_scale;
        }
        return;
    }

    /* Pixel-font fallback if FreeType unavailable */
    uint16_t u16[128];
    for (int i = 0; i < len; i++) u16[i] = (uint16_t)(unsigned char)ascii[i];
    draw_text_prim(u16, len, style, align, x, w, y, h, 0.0f, r, g, b);
}

/* ================= Presentation & Screenshot ================= */
void gl_renderer_present(int win_w, int win_h, const uint32_t *sw_rgba, bool use_gl_frame) {
    if (!s_ready) return;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, win_w, win_h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    int dst_x = 0, dst_y_gl = 0, dst_w = win_w, dst_h = win_h;
    if (s_present_w > 0 && s_present_h > 0) {
        dst_x = s_present_x;
        dst_w = s_present_w;
        dst_h = s_present_h;
        dst_y_gl = win_h - (s_present_y + s_present_h);
        if (dst_x < 0) dst_x = 0;
        if (dst_y_gl < 0) dst_y_gl = 0;
        if (dst_x + dst_w > win_w) dst_w = win_w - dst_x;
        if (dst_y_gl + dst_h > win_h) dst_h = win_h - dst_y_gl;
        if (dst_w <= 0 || dst_h <= 0) {
            dst_x = 0; dst_y_gl = 0; dst_w = win_w; dst_h = win_h;
        }
    }
    glViewport(dst_x, dst_y_gl, dst_w, dst_h);

    float old_l = s_proj_l, old_r = s_proj_r, old_t = s_proj_t, old_b = s_proj_b;
    if (use_gl_frame) {
        /* Draw resolved FBO texture via full-viewport quad (100% portable across GL 3.3 and GLES 3.0) */
        s_proj_l = 0.0f; s_proj_r = 1.0f;
        s_proj_t = 0.0f; s_proj_b = 1.0f;
        draw_tex_quad(s_tex_resolve, 0.0f, 0.0f, 1.0f, 1.0f,
                      0.0f, 1.0f, 1.0f, 0.0f,
                      1.0f, 1.0f, 1.0f, 1.0f, 4);
    } else if (sw_rgba) {
        glBindTexture(GL_TEXTURE_2D, s_tex_sw);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SCREEN_W, SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, sw_rgba);
        const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
        float aspect = (float)dst_w / (float)(dst_h > 0 ? dst_h : 1);
        if (aspect >= orig_aspect) {
            float half_w = aspect * (float)SCREEN_H * 0.5f;
            s_proj_l = 88.0f - half_w;
            s_proj_r = 88.0f + half_w;
            s_proj_t = 0.0f;
            s_proj_b = (float)SCREEN_H;
        } else {
            float half_h = ((float)SCREEN_W / (aspect > 0.01f ? aspect : 0.01f)) * 0.5f;
            s_proj_l = 0.0f;
            s_proj_r = (float)SCREEN_W;
            s_proj_t = 104.0f - half_h;
            s_proj_b = 104.0f + half_h;
        }
        draw_tex_quad(s_tex_sw, 0.0f, 0.0f, (float)SCREEN_W, (float)SCREEN_H,
                      0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 4);
    }
    if (g_cfg.show_fps && !ingame_options_is_open()) {
        draw_fps_overlay(dst_w, dst_h);
    }
    if (ingame_options_is_open()) {
        ingame_options_render(dst_x, dst_y_gl, dst_w, dst_h);
    }
    s_proj_l = old_l; s_proj_r = old_r; s_proj_t = old_t; s_proj_b = old_b;
}

static bool write_fbo_ppm(GLuint read_fbo, int w, int h, const char *path) {
    if (!s_ready || w <= 0 || h <= 0) return false;
    uint8_t *rgba = (uint8_t *)malloc((size_t)(w * h) * 4u);
    if (!rgba) return false;
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, read_fbo);
    glFinish();
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);

    FILE *f = fopen(path, "wb");
    if (!f) { free(rgba); return false; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t *row_rgb = (uint8_t *)malloc((size_t)w * 3u);
    if (!row_rgb) { fclose(f); free(rgba); return false; }
    for (int y = h - 1; y >= 0; y--) {
        const uint8_t *src = rgba + (size_t)y * (size_t)w * 4u;
        for (int x = 0; x < w; x++) {
            row_rgb[x * 3 + 0] = src[x * 4 + 0];
            row_rgb[x * 3 + 1] = src[x * 4 + 1];
            row_rgb[x * 3 + 2] = src[x * 4 + 2];
        }
        fwrite(row_rgb, 1, (size_t)w * 3u, f);
    }
    free(row_rgb);
    fclose(f);
    free(rgba);
    return true;
}

bool gl_renderer_dump_ppm(const char *path) {
    if (!s_ready || !s_fbo_resolve) return false;
    return write_fbo_ppm(s_fbo_resolve, s_fb_w, s_fb_h, path);
}

bool gl_renderer_dump_window_ppm(int w, int h, const char *path) {
    return write_fbo_ppm(0, w, h, path);
}
