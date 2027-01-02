#include "gl_text.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <stdlib.h>
#include <string.h>

#define ATLAS_SZ        1024
#define GLYPH_TABLE_CAP 2048u /* power of 2 */
#define GLYPH_TABLE_MSK (GLYPH_TABLE_CAP - 1u)

static FT_Library   s_ft_lib = NULL;
static FT_Face      s_ft_faces[3] = { NULL, NULL, NULL };
static bool         s_ft_ready = false;
static GLuint       s_atlas_tex = 0;
static int          s_atlas_x = 1, s_atlas_y = 1, s_atlas_row_h = 0;

static GlAtlasGlyph s_glyph_table[GLYPH_TABLE_CAP];
static uint8_t      s_glyph_used[GLYPH_TABLE_CAP];
static int          s_glyph_count = 0;
static const float  FT_OVERSAMPLE = 4.0f;

static inline uint32_t hash_glyph_key(uint32_t key) {
    key ^= key >> 16;
    key *= 0x45D9F3Bu;
    key ^= key >> 16;
    return key & GLYPH_TABLE_MSK;
}

static void reset_atlas_pack(void) {
    s_atlas_x = 1;
    s_atlas_y = 1;
    s_atlas_row_h = 0;
    memset(s_glyph_used, 0, sizeof(s_glyph_used));
    s_glyph_count = 0;
}

void gl_text_init(void) {
    gl_text_shutdown(false);
    if (FT_Init_FreeType(&s_ft_lib) != 0) return;

    const char *reg_paths[] = {
#ifdef __EMSCRIPTEN__
        "/fonts/regular.ttf",
#elif defined(__ANDROID__)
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
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        NULL
    };
    const char *bold_paths[] = {
#ifdef __EMSCRIPTEN__
        "/fonts/bold.ttf",
#elif defined(__ANDROID__)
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
        "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        NULL
    };

    const char *reg = NULL, *bold = NULL;
    /* Prefer fonts that include Cyrillic coverage (U+0410 'А'), falling back to any loadable face */
    for (int pass = 0; pass < 2 && !s_ft_faces[0]; pass++) {
        for (int i = 0; reg_paths[i]; i++) {
            FT_Face f = NULL;
            if (FT_New_Face(s_ft_lib, reg_paths[i], 0, &f) == 0) {
                if (pass == 0 && FT_Get_Char_Index(f, 0x0410) == 0) {
                    FT_Done_Face(f);
                    continue;
                }
                s_ft_faces[0] = f;
                reg = reg_paths[i];
                break;
            }
        }
    }
    for (int pass = 0; pass < 2 && !s_ft_faces[1]; pass++) {
        for (int i = 0; bold_paths[i]; i++) {
            FT_Face f = NULL;
            if (FT_New_Face(s_ft_lib, bold_paths[i], 0, &f) == 0) {
                if (pass == 0 && FT_Get_Char_Index(f, 0x0410) == 0) {
                    FT_Done_Face(f);
                    continue;
                }
                s_ft_faces[1] = f;
                bold = bold_paths[i];
                break;
            }
        }
    }
    if (bold)     FT_New_Face(s_ft_lib, bold, 0, &s_ft_faces[2]);
    else if (reg) FT_New_Face(s_ft_lib, reg,  0, &s_ft_faces[2]);

    if (!s_ft_faces[0] && s_ft_faces[1]) FT_New_Face(s_ft_lib, bold, 0, &s_ft_faces[0]);
    if (!s_ft_faces[1] && s_ft_faces[0]) FT_New_Face(s_ft_lib, reg,  0, &s_ft_faces[1]);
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

    reset_atlas_pack();
    s_ft_ready = true;
    GL_LOG("[GL] FreeType HD font ready (%s / %s)\n", reg ? reg : "?", bold ? bold : "?");
}

void gl_text_shutdown(bool delete_gl_objects) {
    if (delete_gl_objects && s_atlas_tex) {
        glDeleteTextures(1, &s_atlas_tex);
    }
    s_atlas_tex = 0;
    for (int i = 0; i < 3; i++) {
        if (s_ft_faces[i]) { FT_Done_Face(s_ft_faces[i]); s_ft_faces[i] = NULL; }
    }
    if (s_ft_lib) { FT_Done_FreeType(s_ft_lib); s_ft_lib = NULL; }
    s_ft_ready = false;
    reset_atlas_pack();
}

bool gl_text_is_ft_ready(void) {
    return s_ft_ready;
}

GLuint gl_text_atlas_tex(void) {
    return s_atlas_tex;
}

const GlAtlasGlyph *gl_text_get_glyph(int style, uint16_t cp) {
    if (style < 0 || style > 2) style = 0;
    uint32_t key = ((uint32_t)style << 24) | cp;
    uint32_t slot = hash_glyph_key(key);

    for (uint32_t probe = 0; probe < GLYPH_TABLE_CAP; probe++) {
        uint32_t idx = (slot + probe) & GLYPH_TABLE_MSK;
        if (!s_glyph_used[idx]) {
            if (s_glyph_count >= 1500) {
                reset_atlas_pack();
                idx = slot;
            }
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
                reset_atlas_pack();
                idx = slot;
            }

            if (gw > 0 && gh > 0) {
                glBindTexture(GL_TEXTURE_2D, s_atlas_tex);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexSubImage2D(GL_TEXTURE_2D, 0, s_atlas_x, s_atlas_y, gw, gh, GL_RED, GL_UNSIGNED_BYTE, g->bitmap.buffer);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            }

            GlAtlasGlyph *ag = &s_glyph_table[idx];
            ag->key = key;
            ag->u0  = (float)s_atlas_x / (float)ATLAS_SZ;
            ag->v0  = (float)s_atlas_y / (float)ATLAS_SZ;
            ag->u1  = (float)(s_atlas_x + gw) / (float)ATLAS_SZ;
            ag->v1  = (float)(s_atlas_y + gh) / (float)ATLAS_SZ;
            ag->bw  = (float)gw / FT_OVERSAMPLE;
            ag->bh  = (float)gh / FT_OVERSAMPLE;
            ag->bl  = (float)g->bitmap_left / FT_OVERSAMPLE;
            ag->bt  = (float)g->bitmap_top / FT_OVERSAMPLE;
            ag->adv = (float)(g->advance.x >> 6) / FT_OVERSAMPLE;

            s_glyph_used[idx] = 1;
            s_glyph_count++;
            s_atlas_x += gw + 2;
            if (gh > s_atlas_row_h) s_atlas_row_h = gh;
            return ag;
        }
        if (s_glyph_table[idx].key == key) {
            return &s_glyph_table[idx];
        }
    }
    return &s_glyph_table[0];
}
