#ifndef SNAKES_DECOMP_CAMERA3D_H
#define SNAKES_DECOMP_CAMERA3D_H

#include "snakes_types.h"
#include "../runtime/cpu.h"

/* Display-list & sort-list capacities (sized for HD widescreen + 3x3 toroidal fog) */
#define REND_DL_CAP_BYTES      0x400000u  /* 4 MB display list (reserves 4 bytes for END_OF_LIST) */
#define REND_SORT_CAP_PACKETS  65536u     /* 65,536 packets + 1 trailing NULL sentinel */
#define REND_SORT_ALLOC_BYTES  ((REND_SORT_CAP_PACKETS + 1u) * 4u)

/* ================= Exact CRenderer3D Struct Layout (0x2C0 bytes) ================= */
typedef struct CRenderer3D {
    uint32_t   vtable;             /* +0x000 */
    TMatrix4x4 iModelMatrix;       /* +0x004 */
    TMatrix4x4 iViewProjMatrix;    /* +0x044 */
    TMatrix4x4 iViewportMatrix;    /* +0x084 */
    TMatrix4x4 iProjMatrix;        /* +0x0C4 */
    TMatrix4x4 iViewMatrix;        /* +0x104 */
    int32_t    iWidth;             /* +0x144 */
    int32_t    iHeight;            /* +0x148 */
    TFixed     iClipMaxX;          /* +0x14C */
    TFixed     iClipMaxY;          /* +0x150 */
    TFixed     iClipMinX;          /* +0x154 */
    TFixed     iClipMinY;          /* +0x158 */
    TFixed     iNearZ;             /* +0x15C */
    TFixed     iFarZ;              /* +0x160 */
    TFixed     iCamPosX;           /* +0x164 */
    TFixed     iCamPosY;           /* +0x168 */
    TFixed     iCamPosZ;           /* +0x16C */
    TFixed     iCamPosW;           /* +0x170 */
    TFixed     iCamFollowDistZ;    /* +0x174 */
    TFixed     iCamRotX;           /* +0x178 */
    TFixed     iCamRotY;           /* +0x17C */
    TFixed     iCamRotZ;           /* +0x180 */
    TFixed     iPad184;            /* +0x184 */
    TFixed     iFocalDist;         /* +0x188 */
    TFixed     iCamTiltX;          /* +0x18C */
    TFixed     iCamTiltY;          /* +0x190 */
    TFixed     iCamTiltZ;          /* +0x194 */
    TFixed     iCamTiltW;          /* +0x198 */
    TFixed     iCamOffsetX;        /* +0x19C */
    TFixed     iCamOffsetY;        /* +0x1A0 */
    TFixed     iCamOffsetZ;        /* +0x1A4 */
    TFixed     iCamOffsetW;        /* +0x1A8 */
    TFixed     iCamShakeRotX;      /* +0x1AC */
    TFixed     iCamShakeRotY;      /* +0x1B0 */
    TFixed     iCamShakeRotZ;      /* +0x1B4 */
    TFixed     iCamShakeRotW;      /* +0x1B8 */
    TFixed     iCamShakeX;         /* +0x1BC */
    uint8_t    iPad1C0[0x0C];      /* +0x1C0..0x1CB */
    int32_t    iNumDrawCmds;       /* +0x1CC */
    int32_t    iDisplayListWords;  /* +0x1D0 */
    uint32_t   iField1D4;          /* +0x1D4 */
    uint32_t   iOverrideColor;     /* +0x1D8 (12-bit 0xRGB override) */
    uint32_t   iField1DC;          /* +0x1DC */
    uint32_t   iUseOverrideColor;  /* +0x1E0 (non-zero enables override) */
    uint8_t    iPad1E4[0x14];      /* +0x1E4..0x1F7 */
    int32_t    iWindingMode;       /* +0x1F8 (1 or 2) */
    int32_t    iClipMode;          /* +0x1FC (0=strict, 1=frustum) */
    uint8_t    iSaveWorldVerts;    /* +0x200 */
    uint8_t    iPad201[3];
    TVector4   iLightDir;          /* +0x204 */
    TFixed     iLightIntensity;    /* +0x214 */
    uint8_t    iFogEnabled;        /* +0x218 */
    uint8_t    iPad219[3];
    TFixed     iFogRange;          /* +0x21C */
    TFixed     iFogScale;          /* +0x220 */
    uint8_t    iField224;          /* +0x224 */
    uint8_t    iPad225[3];
    uint32_t   iDlCursor;          /* +0x228 (guest ptr) */
    uint32_t   iScreenVerts;       /* +0x22C (guest ptr -> TVector4[4096]) */
    uint32_t   iWorldVerts;        /* +0x230 (guest ptr -> TVector4[4096]) */
    uint32_t   iClipCodes;         /* +0x234 (guest ptr -> uint32_t[4096]) */
    uint32_t   iDrawVerts;         /* +0x238 (guest ptr -> DrawVert[416]) */
    uint32_t   iDlBase;            /* +0x23C (guest ptr) */
    uint32_t   iSortListBase;      /* +0x240 (guest ptr -> uint32_t*[REND_SORT_CAP_PACKETS + 1]) */
    uint32_t   iSortListCursor;    /* +0x244 (guest ptr) */
    uint32_t   iZBuffer;           /* +0x248 (guest ptr) */
    uint8_t    iField24C;          /* +0x24C */
    uint8_t    iPad24D[3];
    int32_t    iZBias;             /* +0x250 */
    int32_t    iCurrentZOrder;     /* +0x254 */
    uint8_t    iVertsTransformed;  /* +0x258 */
    uint8_t    iPad259[11];
    int32_t    iNumVerts;          /* +0x264 */
    uint32_t   iFadeBlackLut;      /* +0x268 (guest ptr -> uint16_t[65536]) */
    uint32_t   iFadeWhiteLut;      /* +0x26C (guest ptr -> uint16_t[65536]) */
    uint8_t    iPad270[16];
    uint32_t   iOwnedObj280;       /* +0x280 */
    uint32_t   iOwnedObj284;       /* +0x284 */
    uint8_t    iIs3DMode;          /* +0x288 */
    uint8_t    iPad289[3];
    uint32_t   iField28C;          /* +0x28C */
    uint8_t    iPad290[8];
    uint8_t    iField298;          /* +0x298 */
    uint8_t    iClearWhite;        /* +0x299 */
    uint8_t    iField29A;          /* +0x29A */
    uint8_t    iPad29B;
    uint32_t   iFadeMode;          /* +0x29C */
    uint32_t   iFadeStep;          /* +0x2A0 */
    uint32_t   iClearMode;         /* +0x2A4 */
    uint32_t   iBgCallback;        /* +0x2A8 */
    uint8_t    iField2AC;          /* +0x2AC */
    uint8_t    iPad2AD[3];
    TFixed     iLightCoef[4];      /* +0x2B0..+0x2BF */
} CRenderer3D;

_Static_assert(offsetof(CRenderer3D, iViewProjMatrix) == 0x044, "iViewProjMatrix offset");
_Static_assert(offsetof(CRenderer3D, iProjMatrix)     == 0x0C4, "iProjMatrix offset");
_Static_assert(offsetof(CRenderer3D, iViewMatrix)     == 0x104, "iViewMatrix offset");
_Static_assert(offsetof(CRenderer3D, iWidth)          == 0x144, "iWidth offset");
_Static_assert(offsetof(CRenderer3D, iCamPosX)        == 0x164, "iCamPosX offset");
_Static_assert(offsetof(CRenderer3D, iCamShakeX)      == 0x1BC, "iCamShakeX offset");
_Static_assert(offsetof(CRenderer3D, iWindingMode)    == 0x1F8, "iWindingMode offset");
_Static_assert(offsetof(CRenderer3D, iDlCursor)       == 0x228, "iDlCursor offset");
_Static_assert(offsetof(CRenderer3D, iNumVerts)       == 0x264, "iNumVerts offset");
_Static_assert(offsetof(CRenderer3D, iIs3DMode)       == 0x288, "iIs3DMode offset");
_Static_assert(offsetof(CRenderer3D, iClearMode)      == 0x2A4, "iClearMode offset");
_Static_assert(offsetof(CRenderer3D, iLightCoef)      == 0x2B0, "iLightCoef offset");

static inline bool rend_dl_has_space(const CRenderer3D *r, uint32_t dl_bytes) {
    if (!r->iDlBase || !r->iSortListBase) return false;
    if (r->iDlCursor < r->iDlBase || r->iSortListCursor < r->iSortListBase) return false;
    uint32_t dl_used   = r->iDlCursor - r->iDlBase;
    uint32_t sort_used = r->iSortListCursor - r->iSortListBase;
    if (sort_used >= REND_SORT_CAP_PACKETS * 4u) return false;
    if (dl_bytes > REND_DL_CAP_BYTES - 4u) return false;
    if (dl_used > (REND_DL_CAP_BYTES - 4u) - dl_bytes) return false;
    return true;
}

/* ================= Standalone Decompiled CRenderer3D API ================= */
void     rend_construct_l(CRenderer3D *r);
void     rend_set_light_profile_a(CRenderer3D *r);
void     rend_set_light_profile_b(CRenderer3D *r);
void     rend_build_fade_luts_l(CRenderer3D *r);
void     rend_free_fade_luts(CRenderer3D *r);
void     rend_set_viewport(CRenderer3D *r, int32_t width, int32_t height);
void     rend_begin_frame(CRenderer3D *r);
void     rend_end_frame_and_sort(CRenderer3D *r);
void     rend_quicksort_packets(uint32_t *list, int32_t left, int32_t right);
uint32_t rend_compute_outcode_3d(const CRenderer3D *r, const TVector4 *pt);
uint32_t rend_compute_outcode_2d(const CRenderer3D *r, TFixed x, TFixed y);
uint32_t rend_test_point_frustum(const CRenderer3D *r, const TVector4 *world_pt);
int32_t  rend_is_poly_clipped_seq(const CRenderer3D *r, const uint32_t *codes, int32_t count);
int32_t  rend_is_poly_clipped_idx(const CRenderer3D *r, const uint32_t *codes, const uint32_t *indices, int32_t count);
void     rend_set_z_bias(CRenderer3D *r, int32_t z_bias);
void     rend_set_z_order(CRenderer3D *r, int32_t z_order);
void     rend_transform_vertices(CRenderer3D *r, const TVector4 *src, int32_t count);
void     rend_end_vertices(CRenderer3D *r);
uint32_t rend_apply_depth_fog(const CRenderer3D *r, uint32_t color4k, TFixed z);
void     rend_compute_face_normals(const CRenderer3D *r, TVector4 *out_normals, int32_t max_faces,
                                   int32_t poly_type, const TVector4 *verts, const uint32_t *indices, int32_t num_indices);
void     rend_apply_camera_primary_rot(const CRenderer3D *r, TMatrix4x4 *m);
void     rend_update_camera(CRenderer3D *r);
void     rend_submit_text(CRenderer3D *r, int32_t x, int32_t y, const uint16_t *chars, int32_t len,
                          int32_t color, int32_t box_w, int32_t box_h, int32_t font_id, int32_t align, int32_t scroll);
void     rend_submit_sprite(CRenderer3D *r, int32_t x, int32_t y, uint32_t spr_addr,
                            bool has_crop, TFixed crop_fp, int32_t tint, int32_t frame, int32_t alpha);

/* ================= ARM ABI Bridge Wrappers ================= */
bool decomp_rend_construct_l(Cpu *cpu);            /* 0x1002C398 */
bool decomp_rend_set_light_profile_a(Cpu *cpu);    /* 0x1002C704 */
bool decomp_rend_set_light_profile_b(Cpu *cpu);    /* 0x1002C738 */
bool decomp_rend_build_fade_luts_l(Cpu *cpu);      /* 0x1002C76C */
bool decomp_rend_free_fade_luts(Cpu *cpu);         /* 0x1002C918 */
bool decomp_rend_set_viewport(Cpu *cpu);           /* 0x1002CAE0 */
bool decomp_rend_begin_frame(Cpu *cpu);            /* 0x1002CB90 */
bool decomp_rend_end_frame_and_sort(Cpu *cpu);     /* 0x1002CBBC */
bool decomp_rend_quicksort_packets(Cpu *cpu);      /* 0x1002CC28 */
bool decomp_rend_sort_packets(Cpu *cpu);           /* 0x1002CD08 */
bool decomp_rend_compute_outcode_3d(Cpu *cpu);     /* 0x1002CD34 */
bool decomp_rend_compute_outcode_2d(Cpu *cpu);     /* 0x1002CDB8 */
bool decomp_rend_test_point_frustum(Cpu *cpu);     /* 0x1002CE20 */
bool decomp_rend_draw_mesh_list(Cpu *cpu);         /* 0x1002CF38 */
bool decomp_rend_is_poly_clipped_seq(Cpu *cpu);    /* 0x1002CF94 */
bool decomp_rend_is_poly_clipped_idx(Cpu *cpu);    /* 0x1002D01C */
bool decomp_rend_set_z_bias(Cpu *cpu);             /* 0x1002D0B8 */
bool decomp_rend_set_z_bias_wrap(Cpu *cpu);        /* 0x1002D0CC */
bool decomp_rend_set_z_order(Cpu *cpu);            /* 0x1002D0E8 */
bool decomp_rend_transform_vertices(Cpu *cpu);     /* 0x1002D12C */
bool decomp_rend_end_vertices(Cpu *cpu);           /* 0x1002D504 */
bool decomp_rend_apply_depth_fog(Cpu *cpu);        /* 0x100377C4 */
bool decomp_rend_compute_face_normals(Cpu *cpu);   /* 0x1003788C */
bool decomp_rend_apply_camera_rot(Cpu *cpu);       /* 0x10037CC8 */
bool decomp_rend_update_camera(Cpu *cpu);          /* 0x10037F6C */
bool decomp_rend_noop(Cpu *cpu);                   /* 0x10038504 */
bool decomp_rend_draw_vector_string(Cpu *cpu);     /* 0x10038508 */
bool decomp_rend_draw_vector_number(Cpu *cpu);     /* 0x10038700 */
bool decomp_rend_submit_text_cstr(Cpu *cpu);       /* 0x100388D8 */
bool decomp_rend_submit_text_des(Cpu *cpu);        /* 0x10038934 */
bool decomp_rend_submit_sprite_cropped(Cpu *cpu);  /* 0x10038A70 */
bool decomp_rend_submit_sprite(Cpu *cpu);          /* 0x10038B98 */
bool decomp_rend_submit_sprite_number(Cpu *cpu);   /* 0x10038C98 */
bool decomp_rend_flush_frame(Cpu *cpu);            /* 0x1006F980 */

#endif /* SNAKES_DECOMP_CAMERA3D_H */
