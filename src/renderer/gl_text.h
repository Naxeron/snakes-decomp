#ifndef SNAKES_GL_TEXT_H
#define SNAKES_GL_TEXT_H

#include "gl_procs.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct GlAtlasGlyph {
    uint32_t key;
    float    u0, v0, u1, v1;
    float    bw, bh;
    float    bl, bt;
    float    adv;
} GlAtlasGlyph;

void                gl_text_init(void);
void                gl_text_shutdown(bool delete_gl_objects);
bool                gl_text_is_ft_ready(void);
GLuint              gl_text_atlas_tex(void);
const GlAtlasGlyph *gl_text_get_glyph(int style, uint16_t cp);

#endif /* SNAKES_GL_TEXT_H */
