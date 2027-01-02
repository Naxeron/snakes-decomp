/*
 * Native Snakes CMenuPage Port Options & Direct Touch/Mouse Menu Input
 *
 * Integrates all port settings (Visuals with Vanilla/Upgraded presets, HD Effects,
 * Controls with Original/Crisp/Arcade presets + Tuning + classic Key Bindings,
 * enhanced Sound with HD Audio & Reverb, and Android Touch/Deck Style/Game Files)
 * directly into Snakes' authentic Symbian UI classes (CLabelWidget, CMenuButton,
 * CMenuSelector, CSliderWidget, CMenuPage) — 1:1 identical geometry, animations,
 * SFX, and rendering in both Upgraded HD OpenGL and Vanilla 176x208 software modes.
 *
 * Also provides direct touch/mouse hit-testing and live slider dragging across
 * every native Snakes menu page.
 */
#ifndef SNAKES_MENU_PORT_OPTIONS_H
#define SNAKES_MENU_PORT_OPTIONS_H

#include <stdbool.h>
#include <stdint.h>
#include "../runtime/cpu.h"

/* Native port CMenuPage IDs (above stock 0x03E8..0x0461 range) */
#define MENU_PAGE_PORT_VISUALS        0x0501u
#define MENU_PAGE_PORT_HD_EFFECTS     0x0502u
#define MENU_PAGE_PORT_CONTROLS       0x0503u
#define MENU_PAGE_PORT_CTRL_TUNING    0x0504u
#define MENU_PAGE_PORT_TOUCH          0x0505u
#define MENU_PAGE_PORT_DECK_STYLE     0x0506u
#define MENU_PAGE_PORT_GAME_FILES     0x0507u
#define MENU_PAGE_PORT_REMOVE_CONFIRM 0x0508u
#define MENU_PAGE_PORT_MULTIPLAYER    0x0509u
#define MENU_PAGE_PORT_SEND_GAME      0x050Au

/* Port widget IDs added to stock 0x03EB / 0x040A / 0x03F0 / 0x0408 pages */
#define MENU_ITEM_PORT_VISUALS        0x0201u
#define MENU_ITEM_PORT_TOUCH          0x0202u
#define MENU_ITEM_PORT_GAME_FILES     0x0203u
#define MENU_ITEM_PORT_MP_SETUP       0x0204u
#define MENU_ITEM_PORT_HD_AUDIO       0x0220u
#define MENU_ITEM_PORT_REVERB         0x0221u
#define MENU_ITEM_LANG_RU             0x0225u

/* Initialize / reset port menu runtime state (call after hle_init) */
void menu_port_init(void);

/* Enable port menus in headless testing (disabled by default when use_virtual_time is true) */
void menu_port_set_force_enable(bool enable);
bool menu_port_is_enabled(void);

/* Track active CgameEngine* guest VA (called from CgameEngine::TickFrame) */
void menu_port_set_engine_va(uint32_t eng_va);

/* Build enhanced 0x03EB / 0x040A / 0x03F0 and new 0x0501..0x0508 CMenuPages
 * inside CMenuSystem::createMenusL(). */
void menu_port_create_pages(Cpu *cpu, uint32_t menu_sys);

/* Refresh dynamic descriptor strings & slider values for port pages and 0x03F0 */
void menu_port_refresh_page(Cpu *cpu, uint32_t eng, uint32_t page, uint32_t page_id);

/* Handle OnButtonPressed for port pages (0x0501..0x0508) and new items on 0x03EB/0x040A/0x03F0.
 * Returns true if the event was handled. */
bool menu_port_handle_action(Cpu *cpu, uint32_t eng, uint32_t page, uint32_t item,
                             uint32_t page_id, uint32_t item_id);

/* Open/toggle native Settings (0x03EB) or Pause Options (0x040A) from Android Gear / Desktop F2 */
void menu_port_open_settings(Cpu *cpu);

/* Poll async platform bridge updates (e.g. live Game Files status and save hot-reload) */
void menu_port_poll_bridge(Cpu *cpu);

/* Direct touch / mouse input across all native Snakes menus.
 * ev_type: 0 = down, 1 = move/drag, 2 = up
 * norm_x, norm_y: [0, 1] inside the presentation viewport (vp_w x vp_h).
 * Returns true if the pointer event was consumed by a menu or splash screen. */
bool menu_port_handle_pointer(Cpu *cpu, int ev_type, float norm_x, float norm_y,
                              int vp_w, int vp_h);

/* Returns true once whenever a port option changed (e.g. to refresh desktop window title) */
bool menu_port_consume_config_changed(void);

/* Returns true if a Snakes menu page is currently active on screen */
bool menu_port_is_menu_active(Cpu *cpu);

#endif /* SNAKES_MENU_PORT_OPTIONS_H */
