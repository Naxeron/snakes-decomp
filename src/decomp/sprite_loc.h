#ifndef SNAKES_DECOMP_SPRITE_LOC_H
#define SNAKES_DECOMP_SPRITE_LOC_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* ================= Exact Guest VTable Addresses ================= */
#define VTABLE_CSPRITE       0x1009C3FCu
#define VTABLE_CLOCALIZATION 0x1009B83Cu
#define VTABLE_CRETICLE      0x1009C408u
#define VTABLE_CVECTORFONT   0x1009C234u

#define LOC_STATIC_UID       0x10001234u

/* ================= Exact Guest Struct Layouts ================= */

/* CBitStream (0x18 bytes) */
typedef struct CBitStream {
    int32_t  iSize;             /* +0x00 (total bytes) */
    int32_t  iBitPos;           /* +0x04 (0..8) */
    int32_t  iByteCount;        /* +0x08 (1-based bytes read/written) */
    uint32_t iCurPtr;           /* +0x0C (guest uint8_t*) */
    uint32_t iBufPtr;           /* +0x10 (guest uint8_t*) */
    uint8_t  iOwnsBuf;          /* +0x14 */
    uint8_t  iPad15[3];         /* +0x15..+0x17 */
} CBitStream;

_Static_assert(sizeof(CBitStream) == 0x18, "CBitStream must be 0x18 bytes");

/* CSprite (0x3C bytes, inherits CBase) */
typedef struct CSprite {
    uint32_t vtable;            /* +0x00 (0x1009C3FC) */
    int32_t  iOriginX;          /* +0x04 */
    int32_t  iOriginY;          /* +0x08 */
    uint32_t iFrames;           /* +0x0C (guest uint16_t**) */
    uint32_t iPalette;          /* +0x10 (guest uint16_t*) */
    int16_t  iNumColors;        /* +0x14 */
    uint16_t iPad16;            /* +0x16 */
    int32_t  iNumFrames;        /* +0x18 */
    int32_t  iWidth;            /* +0x1C */
    int32_t  iHeight;           /* +0x20 */
    uint8_t  iHasAlpha;         /* +0x24 */
    uint8_t  iAnimating;        /* +0x25 */
    uint8_t  iPad26[2];         /* +0x26 */
    int32_t  iCurFrame;         /* +0x28 */
    uint8_t  iVisible;          /* +0x2C */
    uint8_t  iFading;           /* +0x2D */
    uint8_t  iFadeIn;           /* +0x2E */
    uint8_t  iPad2F;            /* +0x2F */
    int32_t  iFadeStep;         /* +0x30 (pixel stride = iFadeStep + 1) */
    int32_t  iFadeDelay;        /* +0x34 */
    uint8_t  iCompressed;       /* +0x38 */
    uint8_t  iIs4bpp;           /* +0x39 */
    uint8_t  iIs2bpp;           /* +0x3A */
    uint8_t  iPad3B;            /* +0x3B */
} CSprite;

_Static_assert(sizeof(CSprite) == 0x3C, "CSprite must be 0x3C bytes");

/* TSpriteDrawCmd (0x1C bytes, embedded inside display list packet) */
typedef struct TSpriteDrawCmd {
    int32_t  x;                 /* +0x00 */
    int32_t  y;                 /* +0x04 */
    TFixed   crop_fp;           /* +0x08 */
    uint16_t tint16;            /* +0x0C */
    uint16_t pad0E;             /* +0x0E */
    int32_t  alpha;             /* +0x10 */
    int32_t  frame;             /* +0x14 */
    uint8_t  flags;             /* +0x18 (1=tint, 2=frame, 0x10=alpha, 0x20=crop) */
    uint8_t  pad19[3];          /* +0x19..+0x1B */
} TSpriteDrawCmd;

/* CReticle (0x1C4 bytes, inherits CBase) */
typedef struct CReticle {
    uint32_t vtable;            /* +0x000 (0x1009C408) */
    TVector4 iPos;              /* +0x004 */
    TVector4 iRot;              /* +0x014 */
    TVector4 iVerts[20];        /* +0x024..+0x163 */
    uint32_t iIndices[24];      /* +0x164..+0x1C3 */
} CReticle;

_Static_assert(sizeof(CReticle) == 0x1C4, "CReticle must be 0x1C4 bytes");

/* CVectorFont (0x10 bytes, inherits CBase) */
typedef struct CVectorFont {
    uint32_t vtable;            /* +0x00 (0x1009C234) */
    uint32_t iGlyphStrokes;     /* +0x04 (TVector4*** [256]) */
    uint32_t iStrokeLens;       /* +0x08 (int32_t** [256]) */
    uint32_t iNumStrokes;       /* +0x0C (int32_t* [256]) */
} CVectorFont;

_Static_assert(sizeof(CVectorFont) == 0x10, "CVectorFont must be 0x10 bytes");

/* ================= Standalone Decompiled API ================= */
void     bitstream_init(CBitStream *bs, int32_t size);
void     bitstream_reset(CBitStream *bs, int32_t size);
void     bitstream_destroy(CBitStream *bs);
void     bitstream_write_bits(CBitStream *bs, int32_t val, int32_t nbits);
uint32_t bitstream_read_bits(CBitStream *bs, int32_t nbits);
void     bitstream_attach_des8(CBitStream *bs, uint32_t des8_addr);

int32_t  loc_map_language(int32_t symbian_lang);

/* ================= ARM ABI Bridge Wrappers ================= */
/* CBitStream (0x100053C8..0x10005684) */
bool decomp_bitstream_ctor(Cpu *cpu);            /* 0x100053C8 */
bool decomp_bitstream_reset(Cpu *cpu);           /* 0x10005400 */
bool decomp_bitstream_dtor(Cpu *cpu);            /* 0x10005478 */
bool decomp_bitstream_write_bits(Cpu *cpu);      /* 0x100054B0 */
bool decomp_bitstream_read_bits(Cpu *cpu);       /* 0x1000554C */
bool decomp_bitstream_read_file(Cpu *cpu);       /* 0x100055E0 */
bool decomp_bitstream_attach_des8(Cpu *cpu);     /* 0x10005634 */

/* CSprite (0x1008B844..0x1008D3B0) */
bool decomp_sprite_ctor(Cpu *cpu);               /* 0x1008B844 */
bool decomp_sprite_dtor(Cpu *cpu);               /* 0x1008B8A4 */
bool decomp_sprite_create_file_l(Cpu *cpu);      /* 0x1008B93C */
bool decomp_sprite_create_des_l(Cpu *cpu);       /* 0x1008BA5C */
bool decomp_sprite_create_bs_l(Cpu *cpu);        /* 0x1008BAB0 */
bool decomp_sprite_create_blank_l(Cpu *cpu);     /* 0x1008BAF8 */
bool decomp_sprite_copy_screen(Cpu *cpu);        /* 0x1008BB8C */
bool decomp_sprite_blit_pt(Cpu *cpu);            /* 0x1008BBC0 */
bool decomp_sprite_blit(Cpu *cpu);               /* 0x1008BBCC */
bool decomp_sprite_read_header(Cpu *cpu);        /* 0x1008BD4C */
bool decomp_sprite_read_frames_l(Cpu *cpu);      /* 0x1008BE84 */
bool decomp_sprite_decompress_frame(Cpu *cpu);   /* 0x1008C148 */
bool decomp_sprite_fill(Cpu *cpu);               /* 0x1008CC80 */
bool decomp_sprite_dump_all(Cpu *cpu);           /* 0x1008CCF0 */
bool decomp_sprite_dump_frame(Cpu *cpu);         /* 0x1008CD28 */
bool decomp_sprite_draw_to_rend(Cpu *cpu);       /* 0x1008CDD0 */
bool decomp_sprite_update(Cpu *cpu);             /* 0x1008D280 */
bool decomp_sprite_apply_fade_lut(Cpu *cpu);     /* 0x1008D33C */

/* CLocalization (0x1008D3B4..0x1008E1C4, 0x10094918) */
bool decomp_loc_compare_entry(Cpu *cpu);         /* 0x1008D3B4 */
bool decomp_loc_new_l(Cpu *cpu);                 /* 0x1008D3E0 */
bool decomp_loc_new_lc(Cpu *cpu);                /* 0x1008D440 */
bool decomp_loc_static(Cpu *cpu);                /* 0x1008D4C8 */
bool decomp_loc_init_default_l(Cpu *cpu);        /* 0x1008D4DC */
bool decomp_loc_init_lang_l(Cpu *cpu);           /* 0x1008D544 */
bool decomp_loc_construct_l(Cpu *cpu);           /* 0x1008D5AC */
bool decomp_loc_ctor(Cpu *cpu);                  /* 0x1008D5B0 */
bool decomp_loc_dtor(Cpu *cpu);                  /* 0x1008D634 */
bool decomp_loc_reset(Cpu *cpu);                 /* 0x1008D670 */
bool decomp_loc_load_string_l(Cpu *cpu);         /* 0x1008D72C */
bool decomp_loc_get_string_l(Cpu *cpu);          /* 0x1008D7F4 */
bool decomp_loc_format1_l(Cpu *cpu);             /* 0x1008D81C */
bool decomp_loc_format2_l(Cpu *cpu);             /* 0x1008D848 */
bool decomp_loc_format_impl_l(Cpu *cpu);         /* 0x1008D878 */
bool decomp_loc_set_language_l(Cpu *cpu);        /* 0x1008DD44 */
bool decomp_loc_list_languages_l(Cpu *cpu);      /* 0x1008DE84 */
bool decomp_loc_map_language(Cpu *cpu);          /* 0x1008E048 */
bool decomp_ptrarray_reset_destroy(Cpu *cpu);    /* 0x10094918 */

/* CReticle, CVectorFont & Duplicate ADPCM (0x1008E1C8..0x1008ED7F) */
bool decomp_reticle_ctor(Cpu *cpu);              /* 0x1008E1C8 */
bool decomp_reticle_dtor(Cpu *cpu);              /* 0x1008E65C */
bool decomp_reticle_draw(Cpu *cpu);              /* 0x1008E68C */
bool decomp_reticle_update(Cpu *cpu);            /* 0x1008E920 */
bool decomp_reticle_noop(Cpu *cpu);              /* 0x1008E938 */
bool decomp_vecfont_construct_l(Cpu *cpu);       /* 0x1008E93C */
bool decomp_vecfont_dtor(Cpu *cpu);              /* 0x1008EB54 */
bool decomp_adpcm_decode_dup(Cpu *cpu);          /* 0x1008EC50 */

#endif /* SNAKES_DECOMP_SPRITE_LOC_H */
