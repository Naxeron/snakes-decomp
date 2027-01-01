#ifndef SNAKES_INGAME_OPTIONS_H
#define SNAKES_INGAME_OPTIONS_H

#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>
#include "cpu.h"

/* Initialize / reset in-game Options menu state */
void ingame_options_init(void);

/* Track current live CgameEngine* VA so hotkeys / Android gear button can interact with game audio & submenus */
void ingame_options_set_engine_va(uint32_t eng_va);

/* Lifecycle */
bool ingame_options_is_open(void);
void ingame_options_open(uint32_t eng_va, bool from_pause);
void ingame_options_close(Cpu *cpu);
void ingame_options_toggle(Cpu *cpu, bool from_pause);

/* Dirty-preview flags (consumed by main loop to immediately re-render HD or Vanilla background behind menu) */
bool ingame_options_consume_visual_dirty(void);
bool ingame_options_consume_config_changed(void);

/* Pending classic Symbian submenu navigation (e.g. Rebind Keys 0x3EE or Language 0x3EF), run safely after close */
void ingame_options_run_pending_nav(Cpu *cpu);

/* Input handlers (return true when consumed by open Options menu) */
bool ingame_options_handle_symbian_key(Cpu *cpu, int scan_code, bool pressed);
bool ingame_options_handle_sdl_key(Cpu *cpu, SDL_Scancode sc, bool pressed);
/* Pointer events in normalized [0..1] coordinates relative to the active presentation viewport:
 * ev_type: 0 = down, 1 = move, 2 = up */
bool ingame_options_handle_pointer(Cpu *cpu, int ev_type, float norm_x, float norm_y);
bool ingame_options_handle_wheel(float dy);

/* Render the Snakes-styled Options overlay inside gl_renderer_present() */
void ingame_options_render(int vp_x, int vp_y_gl, int vp_w, int vp_h);

#endif /* SNAKES_INGAME_OPTIONS_H */
