#ifndef SNAKES_GL_SPRITES_H
#define SNAKES_GL_SPRITES_H

#include "gl_procs.h"

void   gl_sprites_init(void);
void   gl_sprites_shutdown(bool delete_gl_objects);
GLuint gl_sprites_get_texture(uint32_t pix_addr, int w, int h, uint8_t has_mask);

#endif /* SNAKES_GL_SPRITES_H */
