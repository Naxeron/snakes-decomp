#ifndef SNAKES_HOOKS_H
#define SNAKES_HOOKS_H

#include <stdbool.h>
#include <stdint.h>
#include "cpu.h"

/* Runtime feature toggles for Hybrid Phase 2 (live-toggleable via F5-F9) */
typedef struct PortConfig {
    bool hd_renderer;     /* F5: OpenGL 3.3 HD MSAA renderer vs original 176x208 software */
    bool widescreen;      /* F6: expand 3D frustum horizontally to fill window aspect */
    bool hq_audio;        /* F7: 44.1 kHz Catmull-Rom stereo audio vs raw 8 kHz mono */
    bool hd_font;         /* F8: FreeType native-HD TTF text vs crisp pixel font */
    bool interp_60fps;    /* F9: smooth 60/120/144+ Hz 3D engine-level high-FPS mode */
    bool hd_fog;          /* F10: smooth per-pixel GPU horizon fog & seamless toroidal wrap */
    bool smooth_sprites;  /* Bilinear vs nearest filtering on 2D sprites */
    bool skip_intro;      /* Skip ~22s boot splash logos while still running staged asset loaders */
    bool dump_dl_stats;   /* Diagnostic: log display-list opcode statistics */
} PortConfig;

extern PortConfig g_cfg;

void hooks_init_defaults(void);
void hooks_print_stats(void);

/* Registered native overrides */
bool hook_frustum_outcode3d(Cpu *cpu);
bool hook_frustum_outcode2d(Cpu *cpu);
bool hook_render_display_list(Cpu *cpu);

#endif /* SNAKES_HOOKS_H */
