#include "gl_shaders.h"
#include <string.h>

#ifdef SNAKES_GLES3
#define GLSL_VS_HDR "#version 300 es\nprecision highp float;\n"
#define GLSL_FS_HDR "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#else
#define GLSL_VS_HDR "#version 330 core\n"
#define GLSL_FS_HDR "#version 330 core\n"
#endif

/* =========================================================================
 * 1. Native Float32 3D Opaque Mesh Shader
 * ========================================================================= */
static const char *VS_MESH3D =
    GLSL_VS_HDR
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec3 aNorm;\n"
    "layout(location = 2) in vec4 aCol;\n"
    "layout(location = 3) in vec2 aFxUV;\n"
    "layout(location = 4) in vec4 aMeta;\n"   /* x=matId(0..4), y=fogKind(0/1), z=hiEnc(100=1.0x), w=0 */
    "uniform mat4 uViewProj;\n"
    "uniform vec3 uWorldOffsets[49];\n"
    "uniform vec4 uDepthParams;\n"            /* x=A, y=B, z=zNear, w=primaryCopy */
    "uniform vec4 uLightDir;\n"               /* xyz=unit light dir, w=intensity */
    "uniform float uHdShaders;\n"
    "out vec4 vCol;\n"
    "out vec2 vFog;\n"
    "out vec3 vFx;\n"
    "void main() {\n"
    "  vec3 wp = aPos + uWorldOffsets[gl_InstanceID];\n"
    "  vec4 clip = uViewProj * vec4(wp, 1.0);\n"
    "  float cw = clip.w;\n"
    "  float glz = uDepthParams.x * cw + uDepthParams.y;\n"
    "  gl_Position = vec4(clip.x, clip.y, glz, cw);\n"
    "  vec4 col = aCol;\n"
    "  float hiScale = aMeta.z * 0.01;\n"
    "  if (uDepthParams.w > 0.5 && gl_InstanceID == 0 && hiScale > 1.01) {\n"
    "    col.rgb = min(col.rgb * hiScale, vec3(1.0));\n"
    "  }\n"
    "  float matId = aMeta.x;\n"
    "  float outMat = matId;\n"
    "  if (matId > 2.5 && matId < 3.5) {\n"
    "    /* Mat 3: dynamically lit 3D solid (snake, pickups, bix) */\n"
    "    vec3 n = aNorm;\n"
    "    float nlen = length(n);\n"
    "    n = (nlen > 1e-4) ? (n / nlen) : vec3(0.0, 1.0, 0.0);\n"
    "    float ndotl = dot(n, uLightDir.xyz);\n"
    "    float l_int = clamp(uLightDir.w, 0.25, 1.50);\n"
    "    if (uHdShaders > 0.5) {\n"
    "      float diff = clamp(0.54 + 0.52 * l_int * ndotl + 0.10 * n.y, 0.22, 1.25);\n"
    "      col.rgb *= diff;\n"
    "      vec3 viewDir = normalize(vec3(0.16, 0.72, -0.68));\n"
    "      vec3 hvec = normalize(uLightDir.xyz + viewDir);\n"
    "      float ndoth = max(dot(n, hvec), 0.0);\n"
    "      float spec = pow(ndoth, 8.0) * 0.54;\n"
    "      float rimF = 1.0 - abs(n.z);\n"
    "      float rim = (rimF * rimF) * 0.26 * (n.y > -0.2 ? (0.45 + 0.55 * max(n.y, 0.0)) : 0.2);\n"
    "      float sheen = min(spec + rim, 0.95);\n"
    "      outMat = 3.0 + sheen;\n"
    "    } else {\n"
    "      float lum = 0.5 * uLightDir.w * ndotl + 0.5;\n"
    "      float lvl = clamp(floor(0.5 * (lum + 1.0) * 16.0), 0.0, 15.0) / 15.0;\n"
    "      col.rgb *= lvl;\n"
    "      outMat = 0.0;\n"
    "    }\n"
    "  } else if (matId > 3.5) {\n"
    "    /* Mat 4: pre-shaded 3D solid (walls / pyramids) -> shader mat 3.06 */\n"
    "    outMat = 3.06;\n"
    "  }\n"
    "  vCol = col;\n"
    "  vFog = vec2(max(cw, 0.0), aMeta.y);\n"
    "  vFx  = vec3(aFxUV.x, aFxUV.y, outMat);\n"
    "}\n";

static const char *FS_MESH3D =
    GLSL_FS_HDR
    "in vec4 vCol;\n"
    "in vec2 vFog;\n"
    "in vec3 vFx;\n"
    "uniform vec4 uFogColor;\n"   /* rgb + a=fogMode (0=off, 1=HD smooth, 2=retro 16-step) */
    "uniform vec4 uFogParams;\n"  /* std_start, std_end, em_start, em_end */
    "uniform vec4 uRetroFog;\n"   /* near_z, fog_range, fog_scale, 0 */
    "uniform float uHdShaders;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec4 col = vCol;\n"
    "  if (uHdShaders > 0.5 && vFx.z > 0.5) {\n"
    "    float matId = floor(vFx.z + 0.001);\n"
    "    if (matId < 2.5) {\n"
    "      /* 1 = quad cyber-glass tile, 2 = hex cyber-glass tile */\n"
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
    "    }\n"
    "  }\n"
    "  if (uFogColor.a > 1.5) {\n"
    "    /* Retro 16-level depth fog (Vanilla / --no-fog) */\n"
    "    if (vFog.y < 0.5 && vFog.x > 0.0) {\n"
    "      float dist = uRetroFog.y - (vFog.x - uRetroFog.x);\n"
    "      float lvl = clamp(floor(dist * uRetroFog.z * 0.25), 0.0, 15.0) / 15.0;\n"
    "      col.rgb *= lvl;\n"
    "    }\n"
    "  } else if (uFogColor.a > 0.5 && vFog.x > 0.0) {\n"
    "    float fStart = mix(uFogParams.x, uFogParams.z, vFog.y);\n"
    "    float fEnd   = mix(uFogParams.y, uFogParams.w, vFog.y);\n"
    "    float t = clamp((vFog.x - fStart) / max(fEnd - fStart, 0.001), 0.0, 1.0);\n"
    "    float fog = t * t * (3.0 - 2.0 * t);\n"
    "    if (col.a < 0.999) {\n"
    "      col.a *= (1.0 - fog);\n"
    "    } else {\n"
    "      col.rgb = mix(col.rgb, uFogColor.rgb, fog);\n"
    "    }\n"
    "  }\n"
    "  FragColor = col;\n"
    "}\n";

/* =========================================================================
 * 2. Native Float32 3D Screen-Expanded AA Neon Line Shader
 * ========================================================================= */
static const char *VS_LINE3D =
    GLSL_VS_HDR
    "layout(location = 0) in vec3 aPosA;\n"
    "layout(location = 1) in vec3 aPosB;\n"
    "layout(location = 2) in vec4 aCol;\n"
    "layout(location = 3) in vec4 aParams;\n" /* x=endSel(0/1), y=side(-1/+1), z=widthVirt, w=zBias */
    "layout(location = 4) in float aFogKind;\n"
    "uniform mat4 uViewProj;\n"
    "uniform vec3 uWorldOffsets[49];\n"
    "uniform vec4 uDepthParams;\n"            /* A, B, zNear, 0 */
    "uniform vec4 uViewport;\n"               /* vp_w_px, vp_h_px, virt_w, virt_h */
    "uniform float uHdShaders;\n"
    "out vec4 vCol;\n"
    "out vec2 vFog;\n"
    "out float vCross;\n"
    "void main() {\n"
    "  vec3 instOff = uWorldOffsets[gl_InstanceID];\n"
    "  vec4 cA = uViewProj * vec4(aPosA + instOff, 1.0);\n"
    "  vec4 cB = uViewProj * vec4(aPosB + instOff, 1.0);\n"
    "  float zNear = uDepthParams.z;\n"
    "  if (cA.w < zNear && cB.w < zNear) {\n"
    "    gl_Position = vec4(0.0, 0.0, 2.0, 1.0);\n"
    "    vCol = vec4(0.0); vFog = vec2(0.0); vCross = 0.0;\n"
    "    return;\n"
    "  }\n"
    "  if (cA.w < zNear) {\n"
    "    float t = (zNear - cA.w) / max(cB.w - cA.w, 1e-5);\n"
    "    cA = mix(cA, cB, clamp(t, 0.0, 1.0));\n"
    "  } else if (cB.w < zNear) {\n"
    "    float t = (zNear - cB.w) / max(cA.w - cB.w, 1e-5);\n"
    "    cB = mix(cB, cA, clamp(t, 0.0, 1.0));\n"
    "  }\n"
    "  vec2 ndcA = cA.xy / cA.w;\n"
    "  vec2 ndcB = cB.xy / cB.w;\n"
    "  vec2 pxScale = uViewport.xy * 0.5;\n"
    "  vec2 dPx = (ndcB - ndcA) * pxScale;\n"
    "  float lenPx = length(dPx);\n"
    "  vec2 perpPx = (lenPx > 1e-3) ? vec2(-dPx.y / lenPx, dPx.x / lenPx) : vec2(1.0, 0.0);\n"
    "  float avgW = 0.5 * (cA.w + cB.w);\n"
    "  float effVirt = aParams.z;\n"
    "  if (uHdShaders > 0.5) {\n"
    "    float dscale = clamp(1.28 / (0.68 + 0.14 * avgW), 0.52, 1.38);\n"
    "    effVirt *= dscale * 1.32;\n"
    "  }\n"
    "  float pxPerVirt = uViewport.y / max(uViewport.w, 1.0);\n"
    "  float halfPx = max(effVirt * pxPerVirt * 0.5, (uHdShaders > 0.5) ? 0.85 : 0.55);\n"
    "  vec4 cCur = (aParams.x < 0.5) ? cA : cB;\n"
    "  vec2 offNdc = (perpPx * (aParams.y * halfPx)) / pxScale;\n"
    "  float A = uDepthParams.x;\n"
    "  float B = uDepthParams.y;\n"
    "  float cw = cCur.w;\n"
    "  float glz = A * cw + B;\n"
    "  if (aParams.w != 0.0) {\n"
    "    glz += (B * aParams.w) / max(cw, zNear);\n"
    "  }\n"
    "  gl_Position = vec4(cCur.xy + offNdc * cw, glz, cw);\n"
    "  vCol = aCol;\n"
    "  vFog = vec2(max(cw, 0.0), aFogKind);\n"
    "  vCross = aParams.y;\n"
    "}\n";

static const char *FS_LINE3D =
    GLSL_FS_HDR
    "in vec4 vCol;\n"
    "in vec2 vFog;\n"
    "in float vCross;\n"
    "uniform vec4 uFogColor;\n"
    "uniform vec4 uFogParams;\n"
    "uniform vec4 uRetroFog;\n"
    "uniform float uHdShaders;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec4 col = vCol;\n"
    "  bool alphaFog = (col.a < 0.999);\n"
    "  if (uHdShaders > 0.5) {\n"
    "    float d = abs(vCross);\n"
    "    float aa = smoothstep(1.0, 0.28, d);\n"
    "    float core = exp(-d * d * 4.2);\n"
    "    col.rgb = col.rgb * (0.94 + 0.34 * core) + vec3(0.07) * core;\n"
    "    col.a *= aa;\n"
    "    alphaFog = true;\n"
    "  }\n"
    "  if (uFogColor.a > 1.5) {\n"
    "    if (vFog.y < 0.5 && vFog.x > 0.0) {\n"
    "      float dist = uRetroFog.y - (vFog.x - uRetroFog.x);\n"
    "      float lvl = clamp(floor(dist * uRetroFog.z * 0.25), 0.0, 15.0) / 15.0;\n"
    "      col.rgb *= lvl;\n"
    "    }\n"
    "  } else if (uFogColor.a > 0.5 && vFog.x > 0.0) {\n"
    "    float fStart = mix(uFogParams.x, uFogParams.z, vFog.y);\n"
    "    float fEnd   = mix(uFogParams.y, uFogParams.w, vFog.y);\n"
    "    float t = clamp((vFog.x - fStart) / max(fEnd - fStart, 0.001), 0.0, 1.0);\n"
    "    float fog = t * t * (3.0 - 2.0 * t);\n"
    "    if (alphaFog) col.a *= (1.0 - fog);\n"
    "    else          col.rgb = mix(col.rgb, uFogColor.rgb, fog);\n"
    "  }\n"
    "  if (col.a < 0.004) discard;\n"
    "  FragColor = col;\n"
    "}\n";

/* =========================================================================
 * 3. Native Float32 3D Glowing Plasma Orb Particle Shader
 * ========================================================================= */
static const char *VS_POINT3D =
    GLSL_VS_HDR
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec4 aCol;\n"
    "layout(location = 2) in vec4 aParams;\n" /* x=u(-1..1), y=v(-1..1), z=radVirt, w=zBias */
    "uniform mat4 uViewProj;\n"
    "uniform vec3 uWorldOffset;\n"
    "uniform vec4 uDepthParams;\n"
    "uniform vec2 uVirtSize;\n"               /* (proj_r - proj_l, proj_b - proj_t) */
    "out vec4 vCol;\n"
    "out vec2 vUV;\n"
    "out float vFogW;\n"
    "void main() {\n"
    "  vec4 clip = uViewProj * vec4(aPos + uWorldOffset, 1.0);\n"
    "  float cw = clip.w;\n"
    "  float A = uDepthParams.x;\n"
    "  float B = uDepthParams.y;\n"
    "  float zNear = uDepthParams.z;\n"
    "  float glz = A * cw + B;\n"
    "  if (aParams.w != 0.0) glz += (B * aParams.w) / max(cw, zNear);\n"
    "  vec2 offNdc = vec2(aParams.x * aParams.z * (2.0 / max(uVirtSize.x, 1.0)),\n"
    "                     -aParams.y * aParams.z * (2.0 / max(uVirtSize.y, 1.0)));\n"
    "  gl_Position = vec4(clip.xy + offNdc * cw, glz, cw);\n"
    "  vCol = aCol;\n"
    "  vUV  = aParams.xy;\n"
    "  vFogW = max(cw, 0.0);\n"
    "}\n";

static const char *FS_POINT3D =
    GLSL_FS_HDR
    "in vec4 vCol;\n"
    "in vec2 vUV;\n"
    "in float vFogW;\n"
    "uniform vec4 uFogColor;\n"
    "uniform vec4 uFogParams;\n"
    "uniform vec4 uRetroFog;\n"
    "uniform float uHdShaders;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec4 col = vCol;\n"
    "  if (uHdShaders > 0.5) {\n"
    "    float r2 = dot(vUV, vUV);\n"
    "    if (r2 > 1.0) discard;\n"
    "    float halo = exp(-r2 * 3.4) * (1.0 - r2);\n"
    "    float core = exp(-r2 * 13.5);\n"
    "    col.rgb = mix(col.rgb * 1.25, vec3(1.0), core * 0.72);\n"
    "    col.a *= halo;\n"
    "  }\n"
    "  if (uFogColor.a > 0.5 && uFogColor.a < 1.5 && vFogW > 0.0) {\n"
    "    float t = clamp((vFogW - uFogParams.x) / max(uFogParams.y - uFogParams.x, 0.001), 0.0, 1.0);\n"
    "    float fog = t * t * (3.0 - 2.0 * t);\n"
    "    col.a *= (1.0 - fog);\n"
    "  }\n"
    "  if (col.a < 0.004) discard;\n"
    "  FragColor = col;\n"
    "}\n";

/* =========================================================================
 * 4. 2D UI / HUD / Menu Cyber-Glass / Touch Controls Shader
 * ========================================================================= */
static const char *VS_UI2D =
    GLSL_VS_HDR
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec4 aCol;\n"
    "layout(location = 2) in vec3 aFx;\n"
    "uniform vec4 uProj;\n"
    "out vec4 vCol;\n"
    "out vec3 vFx;\n"
    "void main() {\n"
    "  float nx = (aPos.x - uProj.x) / (uProj.y - uProj.x) * 2.0 - 1.0;\n"
    "  float ny = 1.0 - (aPos.y - uProj.z) / (uProj.w - uProj.z) * 2.0;\n"
    "  gl_Position = vec4(nx, ny, 0.0, 1.0);\n"
    "  vCol = aCol;\n"
    "  vFx  = aFx;\n"
    "}\n";

static const char *FS_UI2D =
    GLSL_FS_HDR
    "in vec4 vCol;\n"
    "in vec3 vFx;\n"
    "uniform float uHdShaders;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec4 col = vCol;\n"
    "  float fw = max(length(vec2(dFdx(vFx.x), dFdy(vFx.x))), 0.001);\n"
    "  if (vFx.z > 4.5 && vFx.z < 5.5) {\n"
    "    /* 5 = Crisp rotation-invariant screen-space AA 2D vector stroke (CVectorFont / 2D outlines) */\n"
    "    float d = abs(vFx.x);\n"
    "    float aa = clamp((1.0 - d) / fw, 0.0, 1.0);\n"
    "    col.a *= aa;\n"
    "    if (col.a < 0.004) discard;\n"
    "  } else if (uHdShaders > 0.5 && vFx.z > 0.5) {\n"
    "    if (vFx.z < 4.5) {\n"
    "      /* 4 = Anti-aliased 2D neon line */\n"
    "      float d = abs(vFx.x);\n"
    "      float aa = smoothstep(1.0, 0.28, d);\n"
    "      float core = exp(-d * d * 4.2);\n"
    "      col.rgb = col.rgb * (0.94 + 0.34 * core) + vec3(0.07) * core;\n"
    "      col.a *= aa;\n"
    "    } else {\n"
    "      /* 6 = 2D menu hex button cyber-glass sheen */\n"
    "      float y = clamp(vFx.y, 0.0, 1.0);\n"
    "      float grad = mix(1.16, 0.80, y);\n"
    "      float topBar = smoothstep(0.24, 0.0, y) * 0.14;\n"
    "      float rim = smoothstep(0.84, 0.99, abs(vFx.x)) * 0.16;\n"
    "      col.rgb = col.rgb * grad + mix(col.rgb, vec3(0.75, 0.92, 1.0), 0.55) * (topBar + rim);\n"
    "    }\n"
    "  }\n"
    "  FragColor = col;\n"
    "}\n";

/* =========================================================================
 * 5. Batched 2D Textured Quad Shader (Sprites & FreeType Atlas)
 * ========================================================================= */
static const char *VS_TEX2D =
    GLSL_VS_HDR
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aUV;\n"
    "layout(location = 2) in vec4 aCol;\n"
    "uniform vec4 uProj;\n"
    "out vec2 vUV;\n"
    "out vec4 vCol;\n"
    "void main() {\n"
    "  float nx = (aPos.x - uProj.x) / (uProj.y - uProj.x) * 2.0 - 1.0;\n"
    "  float ny = 1.0 - (aPos.y - uProj.z) / (uProj.w - uProj.z) * 2.0;\n"
    "  gl_Position = vec4(nx, ny, 0.0, 1.0);\n"
    "  vUV  = aUV;\n"
    "  vCol = aCol;\n"
    "}\n";

static const char *FS_TEX2D =
    GLSL_FS_HDR
    "in vec2 vUV;\n"
    "in vec4 vCol;\n"
    "uniform sampler2D uTex;\n"
    "uniform int uMode;\n"
    "uniform int uFilter;\n"
    "out vec4 FragColor;\n"
    "vec4 sample_bicubic(vec2 uv) {\n"
    "  vec2 texSize = vec2(textureSize(uTex, 0));\n"
    "  vec2 invSize = 1.0 / texSize;\n"
    "  vec2 pos = uv * texSize;\n"
    "  vec2 tc1 = floor(pos - 0.5) + 0.5;\n"
    "  vec2 f = pos - tc1;\n"
    "  vec2 f2 = f * f;\n"
    "  vec2 f3 = f2 * f;\n"
    "  vec2 w0 = f2 - 0.5 * (f3 + f);\n"
    "  vec2 w1 = 1.5 * f3 - 2.5 * f2 + 1.0;\n"
    "  vec2 w3 = 0.5 * (f3 - f2);\n"
    "  vec2 w2 = 1.0 - w0 - w1 - w3;\n"
    "  vec2 w12 = w1 + w2;\n"
    "  vec2 tc0  = (tc1 - 1.0) * invSize;\n"
    "  vec2 tc12 = (tc1 + w2 / max(w12, vec2(1e-5))) * invSize;\n"
    "  vec2 tc3  = (tc1 + 2.0) * invSize;\n"
    "  vec4 c =\n"
    "      texture(uTex, vec2(tc0.x,  tc0.y))  * (w0.x  * w0.y)  +\n"
    "      texture(uTex, vec2(tc12.x, tc0.y))  * (w12.x * w0.y)  +\n"
    "      texture(uTex, vec2(tc3.x,  tc0.y))  * (w3.x  * w0.y)  +\n"
    "      texture(uTex, vec2(tc0.x,  tc12.y)) * (w0.x  * w12.y) +\n"
    "      texture(uTex, vec2(tc12.x, tc12.y)) * (w12.x * w12.y) +\n"
    "      texture(uTex, vec2(tc3.x,  tc12.y)) * (w3.x  * w12.y) +\n"
    "      texture(uTex, vec2(tc0.x,  tc3.y))  * (w0.x  * w3.y)  +\n"
    "      texture(uTex, vec2(tc12.x, tc3.y))  * (w12.x * w3.y)  +\n"
    "      texture(uTex, vec2(tc3.x,  tc3.y))  * (w3.x  * w3.y);\n"
    "  return clamp(c, vec4(0.0), vec4(1.0));\n"
    "}\n"
    "float jinc2_weight(float u) {\n"
    "  if (u >= 4.0) return 0.0;\n"
    "  float p = ((((-0.0011177 * u + 0.0174171) * u - 0.1203684) * u + 0.4719097) * u - 1.0425307) * u + 1.0;\n"
    "  return (1.0 - u) * (1.0 - 0.25 * u) * p;\n"
    "}\n"
    "vec4 sample_jinc2(vec2 uv) {\n"
    "  ivec2 ts = textureSize(uTex, 0);\n"
    "  vec2 pos = uv * vec2(ts) - 0.5;\n"
    "  ivec2 base = ivec2(floor(pos));\n"
    "  vec2 f = pos - vec2(base);\n"
    "  ivec2 mx = ts - ivec2(1);\n"
    "  vec4 sum = vec4(0.0);\n"
    "  float wsum = 0.0;\n"
    "  vec4 min4 = vec4(1.0);\n"
    "  vec4 max4 = vec4(0.0);\n"
    "  for (int j = -1; j <= 2; j++) {\n"
    "    float dy = float(j) - f.y;\n"
    "    float dy2 = dy * dy;\n"
    "    int sy = clamp(base.y + j, 0, mx.y);\n"
    "    for (int i = -1; i <= 2; i++) {\n"
    "      float dx = float(i) - f.x;\n"
    "      float u = dx * dx + dy2;\n"
    "      int sx = clamp(base.x + i, 0, mx.x);\n"
    "      vec4 c = texelFetch(uTex, ivec2(sx, sy), 0);\n"
    "      if (i >= 0 && i <= 1 && j >= 0 && j <= 1) {\n"
    "        min4 = min(min4, c);\n"
    "        max4 = max(max4, c);\n"
    "      }\n"
    "      float w = jinc2_weight(u);\n"
    "      sum += c * w;\n"
    "      wsum += w;\n"
    "    }\n"
    "  }\n"
    "  vec4 res = sum / max(wsum, 1e-5);\n"
    "  vec4 ar = clamp(res, min4, max4);\n"
    "  return clamp(mix(res, ar, 0.85), vec4(0.0), vec4(1.0));\n"
    "}\n"
    "void main() {\n"
    "  vec4 t;\n"
    "  if (uFilter == 1 && uMode != 3) {\n"
    "    /* Exact screen-space Sharp Bilinear (Pixel-AA): crisp pixel interiors with 1px AA boundaries */\n"
    "    vec2 texSize = vec2(textureSize(uTex, 0));\n"
    "    vec2 texel = vUV * texSize;\n"
    "    vec2 boxSize = clamp(fwidth(texel), vec2(1e-5), vec2(1.0));\n"
    "    vec2 tx = texel - 0.5;\n"
    "    vec2 txOffset = clamp((fract(tx) - 0.5) / boxSize + 0.5, 0.0, 1.0);\n"
    "    vec2 uv = (floor(tx) + 0.5 + txOffset) / texSize;\n"
    "    t = texture(uTex, uv);\n"
    "  } else if (uFilter == 4 && uMode != 3) {\n"
    "    t = sample_bicubic(vUV);\n"
    "  } else if (uFilter == 5 && uMode != 3) {\n"
    "    t = sample_jinc2(vUV);\n"
    "  } else {\n"
    "    t = texture(uTex, vUV);\n"
    "  }\n"
    "  if (uMode == 0) {\n"
    "    if (t.a < 0.004) discard;\n"
    "    vec3 rgb = min(t.rgb / t.a, vec3(1.0));\n"
    "    FragColor = vec4(rgb, t.a * vCol.a);\n"
    "  } else if (uMode == 1) {\n"
    "    float a = t.a * vCol.a;\n"
    "    if (a < 0.004) discard;\n"
    "    FragColor = vec4(vCol.rgb, a);\n"
    "  } else if (uMode == 2) {\n"
    "    float lum = t.r + t.g + t.b;\n"
    "    if (lum < 0.01) discard;\n"
    "    float a = smoothstep(0.01, 0.14, lum) * vCol.a;\n"
    "    FragColor = vec4(vCol.rgb, a);\n"
    "  } else if (uMode == 3) {\n"
    "    float a = t.r * vCol.a;\n"
    "    if (a < 0.01) discard;\n"
    "    FragColor = vec4(vCol.rgb, a);\n"
    "  } else {\n"
    "    FragColor = vec4(t.rgb, 1.0);\n"
    "  }\n"
    "}\n";

/* =========================================================================
 * 6. Fullscreen Post-Process Shaders (Bloom Extract, Blur, Fused Present)
 * ========================================================================= */
static const char *VS_FULLSCREEN =
    GLSL_VS_HDR
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aUV;\n"
    "out vec2 vUV;\n"
    "void main() {\n"
    "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
    "  vUV = aUV;\n"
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

static const char *FS_PRESENT =
    GLSL_FS_HDR
    "in vec2 vUV;\n"
    "uniform sampler2D uScene;\n"
    "uniform sampler2D uBloom1;\n"
    "uniform sampler2D uBloom2;\n"
    "uniform vec2 uBloomWeights;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "  vec3 c = texture(uScene, vUV).rgb;\n"
    "  if (uBloomWeights.x > 0.001) {\n"
    "    vec3 b1 = texture(uBloom1, vUV).rgb * uBloomWeights.x;\n"
    "    c = c + b1 - c * b1;\n"
    "  }\n"
    "  if (uBloomWeights.y > 0.001) {\n"
    "    vec3 b2 = texture(uBloom2, vUV).rgb * uBloomWeights.y;\n"
    "    c = c + b2 - c * b2;\n"
    "  }\n"
    "  FragColor = vec4(c, 1.0);\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char *src, const char *tag) {
    GLuint s = p_glCreateShader(type);
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    GLint ok = 0;
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetShaderInfoLog(s, sizeof(log), NULL, log);
        GL_LOG("[GL SHADER ERROR %s] %s\n", tag, log);
        p_glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link_program(const char *vs, const char *fs, const char *tag) {
    GLuint v = compile_shader(GL_VERTEX_SHADER, vs, tag);
    GLuint f = compile_shader(GL_FRAGMENT_SHADER, fs, tag);
    if (!v || !f) {
        if (v) p_glDeleteShader(v);
        if (f) p_glDeleteShader(f);
        return 0;
    }
    GLuint p = p_glCreateProgram();
    p_glAttachShader(p, v);
    p_glAttachShader(p, f);
    p_glLinkProgram(p);
    GLint ok = 0;
    p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        p_glGetProgramInfoLog(p, sizeof(log), NULL, log);
        GL_LOG("[GL LINK ERROR %s] %s\n", tag, log);
        p_glDeleteProgram(p);
        p = 0;
    }
    p_glDeleteShader(v);
    p_glDeleteShader(f);
    return p;
}

bool gl_shaders_init(GlShaders *sh) {
    memset(sh, 0, sizeof(*sh));

    sh->prog_mesh3d        = link_program(VS_MESH3D,     FS_MESH3D,        "mesh3d");
    sh->prog_line3d        = link_program(VS_LINE3D,     FS_LINE3D,        "line3d");
    sh->prog_point3d       = link_program(VS_POINT3D,    FS_POINT3D,       "point3d");
    sh->prog_ui2d          = link_program(VS_UI2D,       FS_UI2D,          "ui2d");
    sh->prog_tex2d         = link_program(VS_TEX2D,      FS_TEX2D,         "tex2d");
    sh->prog_present       = link_program(VS_FULLSCREEN, FS_PRESENT,       "present");
    sh->prog_bloom_extract = link_program(VS_FULLSCREEN, FS_BLOOM_EXTRACT, "bloom_extract");
    sh->prog_bloom_blur    = link_program(VS_FULLSCREEN, FS_BLOOM_BLUR,    "bloom_blur");

    if (!sh->prog_mesh3d || !sh->prog_line3d || !sh->prog_point3d ||
        !sh->prog_ui2d   || !sh->prog_tex2d  || !sh->prog_present) {
        gl_shaders_destroy(sh, true);
        return false;
    }

    sh->m3d_view_proj     = p_glGetUniformLocation(sh->prog_mesh3d, "uViewProj");
    sh->m3d_world_offsets = p_glGetUniformLocation(sh->prog_mesh3d, "uWorldOffsets");
    if (sh->m3d_world_offsets < 0) sh->m3d_world_offsets = p_glGetUniformLocation(sh->prog_mesh3d, "uWorldOffsets[0]");
    sh->m3d_depth_params  = p_glGetUniformLocation(sh->prog_mesh3d, "uDepthParams");
    sh->m3d_light_dir     = p_glGetUniformLocation(sh->prog_mesh3d, "uLightDir");
    sh->m3d_fog_color     = p_glGetUniformLocation(sh->prog_mesh3d, "uFogColor");
    sh->m3d_fog_params    = p_glGetUniformLocation(sh->prog_mesh3d, "uFogParams");
    sh->m3d_retro_fog     = p_glGetUniformLocation(sh->prog_mesh3d, "uRetroFog");
    sh->m3d_hd_shaders    = p_glGetUniformLocation(sh->prog_mesh3d, "uHdShaders");

    sh->l3d_view_proj     = p_glGetUniformLocation(sh->prog_line3d, "uViewProj");
    sh->l3d_world_offsets = p_glGetUniformLocation(sh->prog_line3d, "uWorldOffsets");
    if (sh->l3d_world_offsets < 0) sh->l3d_world_offsets = p_glGetUniformLocation(sh->prog_line3d, "uWorldOffsets[0]");
    sh->l3d_depth_params  = p_glGetUniformLocation(sh->prog_line3d, "uDepthParams");
    sh->l3d_viewport     = p_glGetUniformLocation(sh->prog_line3d, "uViewport");
    sh->l3d_fog_color    = p_glGetUniformLocation(sh->prog_line3d, "uFogColor");
    sh->l3d_fog_params   = p_glGetUniformLocation(sh->prog_line3d, "uFogParams");
    sh->l3d_retro_fog    = p_glGetUniformLocation(sh->prog_line3d, "uRetroFog");
    sh->l3d_hd_shaders   = p_glGetUniformLocation(sh->prog_line3d, "uHdShaders");

    sh->p3d_view_proj    = p_glGetUniformLocation(sh->prog_point3d, "uViewProj");
    sh->p3d_world_offset = p_glGetUniformLocation(sh->prog_point3d, "uWorldOffset");
    sh->p3d_depth_params = p_glGetUniformLocation(sh->prog_point3d, "uDepthParams");
    sh->p3d_virt_size    = p_glGetUniformLocation(sh->prog_point3d, "uVirtSize");
    sh->p3d_fog_color    = p_glGetUniformLocation(sh->prog_point3d, "uFogColor");
    sh->p3d_fog_params   = p_glGetUniformLocation(sh->prog_point3d, "uFogParams");
    sh->p3d_retro_fog    = p_glGetUniformLocation(sh->prog_point3d, "uRetroFog");
    sh->p3d_hd_shaders   = p_glGetUniformLocation(sh->prog_point3d, "uHdShaders");

    sh->u2d_proj         = p_glGetUniformLocation(sh->prog_ui2d, "uProj");
    sh->u2d_hd_shaders   = p_glGetUniformLocation(sh->prog_ui2d, "uHdShaders");

    sh->t2d_proj         = p_glGetUniformLocation(sh->prog_tex2d, "uProj");
    sh->t2d_sam          = p_glGetUniformLocation(sh->prog_tex2d, "uTex");
    sh->t2d_mode         = p_glGetUniformLocation(sh->prog_tex2d, "uMode");
    sh->t2d_filter       = p_glGetUniformLocation(sh->prog_tex2d, "uFilter");

    if (sh->prog_bloom_extract) {
        sh->bext_sam     = p_glGetUniformLocation(sh->prog_bloom_extract, "uTex");
    }
    if (sh->prog_bloom_blur) {
        sh->bblur_sam    = p_glGetUniformLocation(sh->prog_bloom_blur, "uTex");
        sh->bblur_step   = p_glGetUniformLocation(sh->prog_bloom_blur, "uStep");
    }

    sh->pres_scene_sam     = p_glGetUniformLocation(sh->prog_present, "uScene");
    sh->pres_bloom1_sam    = p_glGetUniformLocation(sh->prog_present, "uBloom1");
    sh->pres_bloom2_sam    = p_glGetUniformLocation(sh->prog_present, "uBloom2");
    sh->pres_bloom_weights = p_glGetUniformLocation(sh->prog_present, "uBloomWeights");

    /* Bind static sampler texture-unit uniforms once (never change across frames) */
    p_glUseProgram(sh->prog_tex2d);
    p_glUniform1i(sh->t2d_sam, 0);
    if (sh->prog_bloom_extract) {
        p_glUseProgram(sh->prog_bloom_extract);
        p_glUniform1i(sh->bext_sam, 0);
    }
    if (sh->prog_bloom_blur) {
        p_glUseProgram(sh->prog_bloom_blur);
        p_glUniform1i(sh->bblur_sam, 0);
    }
    p_glUseProgram(sh->prog_present);
    p_glUniform1i(sh->pres_scene_sam, 0);
    p_glUniform1i(sh->pres_bloom1_sam, 1);
    p_glUniform1i(sh->pres_bloom2_sam, 2);
    p_glUseProgram(0);
    return true;
}

void gl_shaders_destroy(GlShaders *sh, bool delete_gl_objects) {
    if (delete_gl_objects) {
        if (sh->prog_mesh3d)        p_glDeleteProgram(sh->prog_mesh3d);
        if (sh->prog_line3d)        p_glDeleteProgram(sh->prog_line3d);
        if (sh->prog_point3d)       p_glDeleteProgram(sh->prog_point3d);
        if (sh->prog_ui2d)          p_glDeleteProgram(sh->prog_ui2d);
        if (sh->prog_tex2d)         p_glDeleteProgram(sh->prog_tex2d);
        if (sh->prog_present)       p_glDeleteProgram(sh->prog_present);
        if (sh->prog_bloom_extract) p_glDeleteProgram(sh->prog_bloom_extract);
        if (sh->prog_bloom_blur)    p_glDeleteProgram(sh->prog_bloom_blur);
    }
    memset(sh, 0, sizeof(*sh));
}

bool gl_shaders_valid(const GlShaders *sh) {
    return sh->prog_mesh3d  && p_glIsProgram(sh->prog_mesh3d) &&
           sh->prog_line3d  && p_glIsProgram(sh->prog_line3d) &&
           sh->prog_point3d && p_glIsProgram(sh->prog_point3d) &&
           sh->prog_ui2d    && p_glIsProgram(sh->prog_ui2d) &&
           sh->prog_tex2d   && p_glIsProgram(sh->prog_tex2d) &&
           sh->prog_present && p_glIsProgram(sh->prog_present);
}
