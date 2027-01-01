#ifndef SNAKES_TOUCH_CONTROLS_H
#define SNAKES_TOUCH_CONTROLS_H

#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>
#include "../runtime/cpu.h"

/* Native in-game multi-touch controls rendered inside OpenGL (both Portrait & Landscape
 * fullscreen, HD and Vanilla software modes) and driven directly by SDL3 finger events. */

void  touch_controls_init(void);
void  touch_controls_set_force_enable(bool enable);
bool  touch_controls_is_enabled(void);

/* Update runtime mode (gameplay vs menu, hex arena, gamepad auto-hide) and pulse timers. */
void  touch_controls_update(Cpu *cpu, int win_w, int win_h, uint64_t now_us);

/* Release all currently held virtual keys (backgrounding, focus loss, layout switch). */
void  touch_controls_release_all(Cpu *cpu);

/* Dispatch an SDL3 finger event (ev_type: 0=DOWN, 1=MOTION, 2=UP, 3=CANCELED).
 * Returns true if the touch was handled by a virtual control or gesture;
 * returns false if the touch should fall through to direct menu/splash touch. */
bool  touch_controls_handle_finger(Cpu *cpu, int ev_type, SDL_FingerID fid,
                                   float norm_x, float norm_y, int win_w, int win_h);

/* Render native Snakes-styled touch controls directly onto the active GL framebuffer. */
void  touch_controls_render(int win_w, int win_h);

/* Layout reservation queries (in physical screen pixels) so tall Portrait gameplay HUD
 * automatically avoids overlapping the top utility chips or bottom thumb clusters. */
float touch_controls_get_reserved_top_px(int win_w, int win_h);
float touch_controls_get_reserved_bottom_px(int win_w, int win_h);
bool  touch_controls_is_gameplay_visible(int win_w, int win_h);

#endif /* SNAKES_TOUCH_CONTROLS_H */
