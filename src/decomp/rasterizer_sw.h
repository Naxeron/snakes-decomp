#ifndef SNAKES_DECOMP_RASTERIZER_SW_H
#define SNAKES_DECOMP_RASTERIZER_SW_H

#include <stdbool.h>
#include "../runtime/cpu.h"

/* Display-list software rasterizer entry point (0x1006F980) */
bool decomp_rast_flush_display_list(Cpu *cpu);       /* 0x1006F980 */

/* Tiny skip/no-op handlers */
bool decomp_rast_noop(Cpu *cpu);                     /* 0x10073CF4, 3CF8, 3D00, 3D04 */
bool decomp_rast_skip_quad(Cpu *cpu);                /* 0x10078BBC */
bool decomp_rast_skip_hex(Cpu *cpu);                 /* 0x10078BCC */

/* Flat + AA Software Rasterizer Family (0x10078BDC..0x1007D61B) */
bool decomp_rast_clip_line_flat(Cpu *cpu);           /* 0x10078BDC */
bool decomp_rast_clip_poly_flat(Cpu *cpu);           /* 0x100792E8 */
bool decomp_rast_line_flat_z(Cpu *cpu);              /* 0x1007989C (+ 0x100798E0) */
bool decomp_rast_edge_r_flat_z(Cpu *cpu);            /* 0x10079BE8 */
bool decomp_rast_edge_l_flat_z(Cpu *cpu);            /* 0x1007A014 */
bool decomp_rast_tri_flat_z(Cpu *cpu);               /* 0x1007A420 (+ 0x1007AC04) */
bool decomp_rast_line_flat_noz(Cpu *cpu);            /* 0x1007B7E8 (+ 0x1007B828) */
bool decomp_rast_edge_r_flat_noz(Cpu *cpu);          /* 0x1007BA30 */
bool decomp_rast_edge_l_flat_noz(Cpu *cpu);          /* 0x1007BC24 */
bool decomp_rast_span_flat_noz(Cpu *cpu);            /* 0x1007BE08 (+ 0x1007BE0C) */
bool decomp_rast_tri_flat_noz(Cpu *cpu);             /* 0x1007BEB8 */
bool decomp_rast_quad_flat_noz(Cpu *cpu);            /* 0x1007C554 */
bool decomp_rast_hex_flat_noz(Cpu *cpu);             /* 0x1007CA1C */
bool decomp_rast_line_flat_zbias_aa(Cpu *cpu);       /* 0x1007CF24 (+ 0x1007CF88) */
bool decomp_rast_line_flat_noz_aa(Cpu *cpu);         /* 0x1007D35C (+ 0x1007D3A0) */

/* Gouraud + Alpha-Gouraud Software Rasterizer Family (0x10070EE0..0x10078BBC) */
bool decomp_rast_clip_poly_alpha_gour(Cpu *cpu);     /* 0x10070EE0 */
bool decomp_rast_edge_l_alpha_gour(Cpu *cpu);        /* 0x10071A1C */
bool decomp_rast_edge_r_alpha_gour(Cpu *cpu);        /* 0x10072514 */
bool decomp_rast_tri_alpha_gour(Cpu *cpu);           /* 0x10073110 */
bool decomp_rast_clip_line_gour(Cpu *cpu);           /* 0x10073D0C */
bool decomp_rast_clip_poly_gour(Cpu *cpu);           /* 0x10074920 */
bool decomp_rast_line_gour_z(Cpu *cpu);              /* 0x100752F4 (+ 0x10075338) */
bool decomp_rast_edge_r_gour_z(Cpu *cpu);            /* 0x1007585C */
bool decomp_rast_edge_l_gour_z(Cpu *cpu);            /* 0x100760A4 */
bool decomp_rast_tri_gour_z(Cpu *cpu);               /* 0x100768A0 (+ 0x10077064) */
bool decomp_rast_line_gour_noz(Cpu *cpu);            /* 0x100771D8 (+ 0x10077218) */
bool decomp_rast_edge_r_gour_noz(Cpu *cpu);          /* 0x10077650 */
bool decomp_rast_edge_l_gour_noz(Cpu *cpu);          /* 0x10077D40 */
bool decomp_rast_span_gour_noz(Cpu *cpu);            /* 0x100783EC (+ 0x100783F0) */
bool decomp_rast_tri_gour_noz(Cpu *cpu);             /* 0x10078510 */

#endif /* SNAKES_DECOMP_RASTERIZER_SW_H */
