/*
 * Clean-room C decompilation of Snakes (6r45_1.app) Level Loader:
 *   - CArena::LoadLevelL (0x10045B70, 2,520 ARM instructions)
 *
 * Parses binary level bitstream (.lvl/.bin in PAK), loads optional top/bottom
 * floor color sprites (.spt / _u.spt), computes wall face-culling bitmasks,
 * parses 2-pass level script (.txt) for localized names, tutorial text,
 * scriptable bindings, and trigger definitions, and spawns initial pickups
 * and dynamic arena objects.
 */
#include "arena.h"
#include "scene3d.h"
#include "sprite_loc.h"
#include "entities.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/i18n.h"

#include <ctype.h>
#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* ================= Guest Call & Helper Utilities ================= */

static uint32_t call_guest_fn(Cpu *cpu, uint32_t target,
                              uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved[5] = { cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3], cpu->r[14] };
    cpu->r[0] = r0;
    cpu->r[1] = r1;
    cpu->r[2] = r2;
    cpu->r[3] = r3;
    recomp_call(cpu, target);
    uint32_t ret = cpu->r[0];
    cpu->r[0] = saved[0];
    cpu->r[1] = saved[1];
    cpu->r[2] = saved[2];
    cpu->r[3] = saved[3];
    cpu->r[14] = saved[4];
    return ret;
}

static uint32_t call_vfunc(Cpu *cpu, uint32_t obj_va, uint32_t vtbl_off, uint32_t slot_off,
                           uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t vtbl = mem_r32(obj_va + vtbl_off);
    return call_guest_fn(cpu, mem_r32(vtbl + slot_off), obj_va, a1, a2, a3);
}

static void utf16_guest_to_ascii(uint32_t str16_va, char *out, int cap) {
    int n = 0;
    while (n + 1 < cap) {
        uint16_t ch = mem_r16(str16_va + (uint32_t)n * 2u);
        if (ch == 0) break;
        out[n++] = (char)(ch & 0xFFu);
    }
    out[n] = '\0';
}

static void replace_ext_ascii(const char *src, const char *new_ext, char *out, int cap) {
    int len = (int)strlen(src);
    int dot = len;
    for (int i = len - 1; i >= 0; i--) {
        if (src[i] == '.') { dot = i; break; }
    }
    int ext_len = (int)strlen(new_ext);
    if (dot >= cap) dot = cap - 1;
    memcpy(out, src, (size_t)dot);
    int rem = cap - 1 - dot;
    if (ext_len > rem) ext_len = rem;
    memcpy(out + dot, new_ext, (size_t)ext_len);
    out[dot + ext_len] = '\0';
}

/* Load a CSprite from a PAK entry via CSprite::CreateL(const TDesC8&) @ 0x1008BA5C */
static uint32_t load_sprite_from_pak_entry(Cpu *cpu, uint32_t data_va, uint32_t size) {
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 16u;
    uint32_t des_va = cpu->r[13];
    mem_w32(des_va + 0u, (2u << 28) | (size & 0x0FFFFFFFu)); /* EPtr */
    mem_w32(des_va + 4u, size);
    mem_w32(des_va + 8u, data_va);
    /* sub_1008BA5C takes TPtr8 by value in r0, r1, r2! */
    uint32_t spr_va = call_guest_fn(cpu, 0x1008BA5Cu,
                                    mem_r32(des_va + 0u),
                                    mem_r32(des_va + 4u),
                                    mem_r32(des_va + 8u), 0u);
    cpu->r[13] = saved_sp;
    return spr_va;
}

static inline int32_t parse_decimal_int(const uint8_t *p) {
    while (*p == ' ' || *p == '\t') p++;
    uint8_t sign = *p++;
    uint8_t ch = sign;
    if (sign == '+' || sign == '-') {
        ch = *p++;
    }
    int32_t val = 0;
    while ((uint32_t)(ch - '0') <= 9u) {
        val = val * 10 + (int32_t)(ch - '0');
        ch = *p++;
    }
    return (sign == '-') ? -val : val;
}

static inline const uint8_t *skip_ws_ctrl(const uint8_t *p) {
    while ((uint8_t)(*p - 1u) <= 0x1Fu) p++;
    return p;
}

static inline const uint8_t *skip_past_char(const uint8_t *p, uint8_t ch) {
    while (*p != 0) {
        if (*p++ == ch) break;
    }
    return p;
}

static void write_arena_u16_slot(uint32_t dst_va, const char *utf8, bool wrap_quotes) {
    memset(mem_ptr(dst_va), 0, 0x100u);
    if (!utf8) return;
    uint16_t tmp[122];
    size_t n = i18n_utf8_to_u16(utf8, tmp, 120u);
    uint32_t out_va = dst_va;
    if (wrap_quotes) {
        mem_w16(out_va, '"');
        out_va += 2u;
    }
    for (size_t i = 0; i < n; i++) {
        uint16_t ch = tmp[i];
        if (ch <= 0x1Fu) ch = 0x20u;
        mem_w16(out_va, ch);
        out_va += 2u;
    }
    if (wrap_quotes) {
        mem_w16(out_va, '"');
        out_va += 2u;
    }
    mem_w16(out_va, 0u);
}

static void extract_level_stem_lower(const char *filename, char *out, size_t cap) {
    if (!filename || cap == 0) { if (out && cap) out[0] = '\0'; return; }
    const char *base = filename;
    for (const char *p = filename; *p; p++) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    size_t n = 0;
    while (base[n] && base[n] != '.' && n + 1 < cap) {
        out[n] = (char)tolower((unsigned char)base[n]);
        n++;
    }
    out[n] = '\0';
}

/* ================= CArena::LoadLevelL (0x10045B70) ================= */

static void arena_load_level_l(Cpu *cpu, CArena *a, uint32_t arena_va,
                               uint32_t filename16_va, int32_t spawn_initial) {
    char filename[260];
    utf16_guest_to_ascii(filename16_va, filename, (int)sizeof(filename));

    uint32_t lvl_data_va = 0, lvl_size = 0;
    bool found_lvl = pak_find_entry(a->iEngine, filename, &lvl_data_va, &lvl_size);

    a->iFieldF3E7 = 0;
    call_guest_fn(cpu, 0x1003DD7Cu, arena_va, 0, 0, 0); /* arena_reset */

    if (found_lvl && lvl_data_va != 0) {
        a->iWallStyle = 3;
        a->iPulseBase = FX_ONE;

        CBitStream bs;
        bitstream_init(&bs, 0);
        bs.iBufPtr    = lvl_data_va;
        bs.iCurPtr    = lvl_data_va;
        bs.iSize      = (int32_t)lvl_size;
        bs.iBitPos    = 0;
        bs.iByteCount = 1;
        bs.iOwnsBuf   = 0;

        /* Grid dimensions (width, unused depth, height) */
        uint32_t w = bitstream_read_bits(&bs, 8);
        (void)bitstream_read_bits(&bs, 8);
        uint32_t h = bitstream_read_bits(&bs, 8);
        call_guest_fn(cpu, 0x1003DB90u, arena_va, w, h, 0); /* arena_alloc_grid */

        a->iNumTriggers = 0;

        /* Named tile reference table (used by P:, S:, and trigger scripts) */
        int32_t num_tags = (int32_t)bitstream_read_bits(&bs, 16);
        a->iFieldF3D0 = num_tags;
        if (num_tags != 0) {
            uint32_t tags_va = guest_alloc_zero((uint32_t)num_tags * 4u);
            a->iFieldF3D4 = tags_va;
            int32_t *tags = GUEST_PTR(int32_t, tags_va);
            for (int32_t i = 0; i < num_tags; i++) {
                int32_t tx = (int32_t)bitstream_read_bits(&bs, 8);
                int32_t ty = (int32_t)bitstream_read_bits(&bs, 8);
                int32_t tz = (int32_t)bitstream_read_bits(&bs, 8);
                int32_t tidx = 0;
                if (tx >= 0 && tz >= 0 && tx < a->iWidth && tz < a->iHeight) {
                    int32_t y_clamped = (ty < 0) ? 0 : ty;
                    tidx = (a->iHeight * y_clamped + tz) * a->iWidth + tx;
                }
                tags[i] = tidx;
            }
        }

        /* Grid topology (1 bit: 1=hex, 0=square) */
        a->iGridType  = bitstream_read_bits(&bs, 1) ? 3 : 2;
        a->iFieldF314 = 0;

        /* Load floor color maps (<stem>.spt for bottom plane, <stem>_u.spt for top plane) */
        char spt_name[264];
        replace_ext_ascii(filename, ".spt", spt_name, (int)sizeof(spt_name));
        uint32_t spt_va = 0, spt_sz = 0;
        uint32_t *base_cols = GUEST_PTR(uint32_t, a->iTileBaseColors);
        uint32_t *cur_cols  = GUEST_PTR(uint32_t, a->iTileColors);

        if (pak_find_entry(a->iEngine, spt_name, &spt_va, &spt_sz) && spt_va != 0) {
            uint32_t spr_va = load_sprite_from_pak_entry(cpu, spt_va, spt_sz);
            uint32_t pix_va = mem_r32(mem_r32(spr_va + 0x0Cu));
            for (int32_t z = 0; z < a->iHeight; z++) {
                int32_t src_row = a->iHeight - 1 - z;
                for (int32_t x = 0; x < a->iWidth; x++) {
                    int32_t dst_idx = (z + a->iHeight) * a->iWidth + x;
                    int32_t src_idx = src_row * a->iWidth + x;
                    uint32_t c = mem_r16(pix_va + (uint32_t)src_idx * 2u);
                    base_cols[dst_idx] = c;
                    cur_cols[dst_idx]  = c;
                }
            }
            if (spr_va) call_vfunc(cpu, spr_va, 0u, 8u, 3u, 0, 0);

            replace_ext_ascii(filename, "_u.spt", spt_name, (int)sizeof(spt_name));
            uint32_t uspt_va = 0, uspt_sz = 0;
            if (pak_find_entry(a->iEngine, spt_name, &uspt_va, &uspt_sz) && uspt_va != 0) {
                uint32_t uspr_va = load_sprite_from_pak_entry(cpu, uspt_va, uspt_sz);
                uint32_t upix_va = mem_r32(mem_r32(uspr_va + 0x0Cu));
                for (int32_t z = 0; z < a->iHeight; z++) {
                    int32_t src_row = a->iHeight - 1 - z;
                    for (int32_t x = 0; x < a->iWidth; x++) {
                        int32_t dst_idx = z * a->iWidth + x;
                        int32_t src_idx = src_row * a->iWidth + x;
                        uint32_t c = mem_r16(upix_va + (uint32_t)src_idx * 2u);
                        base_cols[dst_idx] = c;
                        cur_cols[dst_idx]  = c;
                    }
                }
                if (uspr_va) call_vfunc(cpu, uspr_va, 0u, 8u, 3u, 0, 0);
            } else {
                for (int32_t z = 0; z < a->iHeight; z++) {
                    for (int32_t x = 0; x < a->iWidth; x++) {
                        int32_t top_idx = z * a->iWidth + x;
                        int32_t bot_idx = (z + a->iHeight) * a->iWidth + x;
                        uint32_t c = base_cols[bot_idx];
                        base_cols[top_idx] = c;
                        cur_cols[top_idx]  = c;
                    }
                }
            }
        } else {
            /* Procedural fallback RGB444 gradient pattern */
            for (int32_t y = 0; y < a->iDepth; y++) {
                for (int32_t z = 0; z < a->iHeight; z++) {
                    int32_t zs = (z < 0) ? (z + 7) : z;
                    uint32_t cz = (zs & 8) ? (uint32_t)((z << 1) & 0xF)
                                           : (uint32_t)(15 - ((z << 1) & 0xF));
                    for (int32_t x = 0; x < a->iWidth; x++) {
                        int32_t xs = (x < 0) ? (x + 7) : x;
                        uint32_t cx = (xs & 8) ? (uint32_t)((x << 1) & 0xF)
                                               : (uint32_t)(15 - ((x << 1) & 0xF));
                        int32_t idx = (y * a->iHeight + z) * a->iWidth + x;
                        uint32_t c = (7u << 4) | (cx << 8) | cz;
                        base_cols[idx] = c;
                        cur_cols[idx]  = c;
                    }
                }
            }
        }

        /* Level gameplay parameters */
        int32_t init_shape = (int32_t)bitstream_read_bits(&bs, 8);
        a->iField2DC     = (int32_t)bitstream_read_bits(&bs, 16);
        a->iField2C4[0]  = bitstream_read_bits(&bs, 8);
        a->iField2C4[1]  = bitstream_read_bits(&bs, 8);
        a->iField2C4[2]  = bitstream_read_bits(&bs, 8);
        a->iField2C4[3]  = bitstream_read_bits(&bs, 8);
        a->iField2D4     = (int32_t)bitstream_read_bits(&bs, 16);
        a->iField2D8     = (int32_t)bitstream_read_bits(&bs, 16);

        for (int32_t i = 0; i < 8; i++) {
            a->iPickupConfigs[i].iMinCount    = (int32_t)bitstream_read_bits(&bs, 8);
            a->iPickupConfigs[i].iMaxCount    = (int32_t)bitstream_read_bits(&bs, 8);
            a->iPickupConfigs[i].iSpawnChance = (int32_t)bitstream_read_bits(&bs, 8);
            int32_t life = (int32_t)bitstream_read_bits(&bs, 8);
            a->iPickupConfigs[i].iLifetime    = (life == 0) ? -1 : (life * 20);
        }

        for (int32_t i = 0; i < 4; i++) {
            a->iSpawnDirs[i] = bitstream_read_bits(&bs, 8);
        }

        a->iFieldF3E8 = (int32_t)bitstream_read_bits(&bs, 8);
        a->iFieldF3EC = (TFixed)(bitstream_read_bits(&bs, 8) << 12);
        {
            int32_t k1 = 0x40000000 / 0xA000;
            a->iFieldF3F0 = (TFixed)(((int64_t)a->iFieldF3EC * (int64_t)k1) >> 18);
            int32_t k2 = 0x40000000 / 0x5000;
            a->iFieldF3F4 = (TFixed)(((int64_t)a->iFieldF3F0 * (int64_t)k2) >> 18);
        }

        /* 37 per-layer element counts */
        int32_t layer_cnt[37];
        for (int32_t i = 0; i < 37; i++) {
            layer_cnt[i] = (int32_t)bitstream_read_bits(&bs, 16);
        }

        /* Pre-allocate fixed pickup spot tables (layers 16..23 -> pickup configs 0..7) */
        for (int32_t i = 16; i <= 23; i++) {
            if (layer_cnt[i] != 0) {
                TPickupConfig *cfg = &a->iPickupConfigs[i - 16];
                call_guest_fn(cpu, 0x1009519Cu,
                              arena_va + (uint32_t)offsetof(CArena, iPickupConfigs) + (uint32_t)(i - 16) * sizeof(TPickupConfig),
                              0, 0, 0);
                cfg->iUseFixedSpots = 1;
                cfg->iNumSpots      = layer_cnt[i];
                cfg->iSpotTiles     = guest_alloc_zero((uint32_t)layer_cnt[i] * 4u);
                uint32_t raw_va = guest_alloc_zero((uint32_t)layer_cnt[i] * 16u + 4u);
                if (raw_va) {
                    mem_w32(raw_va, (uint32_t)layer_cnt[i]);
                    cfg->iSpotPositions = raw_va + 4u;
                } else {
                    cfg->iSpotPositions = 0;
                }
                cfg->iField20 = 0;
            }
        }

        /* Pre-allocate scriptable tile effects array */
        int32_t total_script = layer_cnt[5] + layer_cnt[15]
                             + layer_cnt[8] + layer_cnt[9] + layer_cnt[10]
                             + layer_cnt[35] + layer_cnt[36];
        for (int32_t i = 24; i <= 34; i++) total_script += layer_cnt[i];
        a->iNumScriptables = total_script;
        a->iScriptables = (total_script != 0) ? guest_alloc_zero((uint32_t)total_script * 4u) : 0;

        /* Pre-allocate dynamic arena objects array (layers 8, 9, 10) */
        int32_t dyn_cap = layer_cnt[8] + layer_cnt[9] + layer_cnt[10];
        a->iNumDynamicObjs = dyn_cap;
        if (dyn_cap > 0) {
            a->iDynamicObjs = guest_alloc_zero((uint32_t)dyn_cap * 4u);
            a->iNumDynamicObjs = 0;
        }

        uint32_t dyn_flag = (a->iGridType == 3) ? 0x81u : 4u;
        uint32_t *tflags = GUEST_PTR(uint32_t, a->iTileFlags);
        int32_t script_idx = 0;
        bool has_spawn[4] = { false, false, false, false };

        /* Reserve 16-byte guest TVector4 scratch slot on stack for vfunc calls */
        uint32_t saved_sp = cpu->r[13];
        cpu->r[13] -= 16u;
        uint32_t tmp_vec_va = cpu->r[13];

        /* Decode all 37 layers */
        for (int32_t layer = 0; layer < 37; layer++) {
            if (bitstream_read_bits(&bs, 1) == 0) continue;
            uint32_t enc = bitstream_read_bits(&bs, 2);

            if (enc == 0) {
                /* Single coordinate encoding */
                int32_t px = (int32_t)bitstream_read_bits(&bs, 8);
                int32_t py = (int32_t)bitstream_read_bits(&bs, 8);
                int32_t pz = (int32_t)bitstream_read_bits(&bs, 8);
                TVector4 pos = { px << 12, py << 12, pz << 12, FX_ONE };
                int32_t sp_type = -1;

                if (layer >= 11 && layer <= 14) {
                    a->iSpawnPoints[layer - 11] = pos;
                    has_spawn[layer - 11] = true;
                } else if (layer >= 24 && layer <= 29) {
                    sp_type = 0x20011000 + (layer - 24) * 0x1000;
                } else if (layer >= 30 && layer <= 34) {
                    sp_type = 0x40011000 + (layer - 30) * 0x1000;
                }

                if (sp_type != -1 && script_idx < a->iNumScriptables) {
                    uint32_t sp_va = guest_alloc_zero(0x34u);
                    if (sp_va) sp_va = call_guest_fn(cpu, 0x100493DCu, sp_va, 0, 0, 0);
                    mem_w32(sp_va + 0x10u, (uint32_t)sp_type);
                    *GUEST_PTR(TVector4, tmp_vec_va) = pos;
                    call_vfunc(cpu, sp_va, 0x0Cu, 0x14u, tmp_vec_va, 0, 0);
                    GUEST_PTR(uint32_t, a->iScriptables)[script_idx++] = sp_va;
                }
            } else if (enc == 1) {
                /* Per-plane bounding box bitmap encoding */
                for (int32_t py = 0; py < a->iDepth; py++) {
                    if (bitstream_read_bits(&bs, 1) == 0) continue;
                    int32_t x0 = (int32_t)bitstream_read_bits(&bs, 8);
                    int32_t dx = (int32_t)bitstream_read_bits(&bs, 8);
                    int32_t x1 = x0 + dx;
                    int32_t z0 = (int32_t)bitstream_read_bits(&bs, 8);
                    int32_t dz = (int32_t)bitstream_read_bits(&bs, 8);
                    int32_t z1 = z0 + dz;
                    bool single_tile = ((dx + dz) <= 1);

                    for (int32_t pz = z0; pz <= z1; pz++) {
                        for (int32_t px = x0; px <= x1; px++) {
                            if (!single_tile && bitstream_read_bits(&bs, 1) == 0) continue;
                            int32_t tidx = (a->iHeight * py + pz) * a->iWidth + px;
                            TVector4 pos = { px << 12, py << 12, pz << 12, FX_ONE };

                            switch (layer) {
                                case 0:  tflags[tidx] |= 0x00020100u; break; /* Pyramid wall */
                                case 1:  tflags[tidx] |= 0x00020200u; break; /* Block wall */
                                case 2:  tflags[tidx] |= 0x00040000u; break; /* Green pulse */
                                case 3:  tflags[tidx] |= 0x00080000u; break; /* Red pulse */
                                case 4:  tflags[tidx] |= 0x00200000u; break; /* Special floor */
                                case 5: { /* CPowerPath start */
                                    if (script_idx < a->iNumScriptables) {
                                        uint32_t pp_va = guest_alloc_zero(0xA54u);
                                        if (pp_va) pp_va = call_guest_fn(cpu, 0x100486A8u, pp_va, 0, 0, 0);
                                        *GUEST_PTR(TVector4, tmp_vec_va) = pos;
                                        call_vfunc(cpu, pp_va, 0x0Cu, 0x14u, tmp_vec_va, 0, 0);
                                        GUEST_PTR(uint32_t, a->iScriptables)[script_idx++] = pp_va;
                                        tflags[tidx] |= 0x00100000u;
                                    }
                                    break;
                                }
                                case 6:  tflags[tidx] |= 0x00100000u; break; /* Power path track */
                                case 7: { /* Hole (applied to both planes!) */
                                    tflags[tidx] |= 0x00400000u;
                                    int32_t plane_sz = a->iWidth * a->iHeight;
                                    if (tidx >= plane_sz) {
                                        int32_t other = tidx - plane_sz;
                                        if (other >= 0) tflags[other] |= 0x00400000u;
                                    } else {
                                        int32_t other = tidx + plane_sz;
                                        if (other < plane_sz * a->iDepth) tflags[other] |= 0x00400000u;
                                    }
                                    break;
                                }
                                case 8: { /* Dynamic object type A (0x320 bytes, ctor 0x10007C50) */
                                    int32_t di = a->iNumDynamicObjs;
                                    uint32_t obj_va = guest_alloc_zero(0x320u);
                                    if (obj_va) {
                                        uint32_t mesh_mgr = mem_r32(a->iEngine + 0x1734u);
                                        obj_va = call_guest_fn(cpu, 0x10007C50u, obj_va, mesh_mgr, 0, 0);
                                    }
                                    GUEST_PTR(uint32_t, a->iDynamicObjs)[di] = obj_va;
                                    *GUEST_PTR(TVector4, tmp_vec_va) = pos;
                                    call_vfunc(cpu, obj_va, 0x2DCu, 0x0Cu, tmp_vec_va, dyn_flag, 0);
                                    a->iNumDynamicObjs++;
                                    break;
                                }
                                case 9: { /* Dynamic object type B (0x300 bytes, ctor 0x100092F4) */
                                    int32_t di = a->iNumDynamicObjs;
                                    uint32_t obj_va = guest_alloc_zero(0x300u);
                                    if (obj_va) {
                                        uint32_t mesh_mgr = mem_r32(a->iEngine + 0x1734u);
                                        obj_va = call_guest_fn(cpu, 0x100092F4u, obj_va, mesh_mgr, 0, 0);
                                    }
                                    GUEST_PTR(uint32_t, a->iDynamicObjs)[di] = obj_va;
                                    *GUEST_PTR(TVector4, tmp_vec_va) = pos;
                                    call_vfunc(cpu, obj_va, 0x2DCu, 0x0Cu, tmp_vec_va, dyn_flag, 0);
                                    a->iNumDynamicObjs++;
                                    break;
                                }
                                case 15: { /* Generic CPickupSpawner */
                                    if (script_idx < a->iNumScriptables) {
                                        uint32_t sp_va = guest_alloc_zero(0x34u);
                                        if (sp_va) sp_va = call_guest_fn(cpu, 0x100493DCu, sp_va, 0, 0, 0);
                                        *GUEST_PTR(TVector4, tmp_vec_va) = pos;
                                        call_vfunc(cpu, sp_va, 0x0Cu, 0x14u, tmp_vec_va, 0, 0);
                                        GUEST_PTR(uint32_t, a->iScriptables)[script_idx++] = sp_va;
                                    }
                                    break;
                                }
                                case 16: case 17: case 18: case 19:
                                case 20: case 21: case 22: case 23: { /* Fixed pickup spots */
                                    TPickupConfig *cfg = &a->iPickupConfigs[layer - 16];
                                    if (cfg->iField20 < cfg->iNumSpots) {
                                        GUEST_PTR(TVector4, cfg->iSpotPositions)[cfg->iField20] = pos;
                                        GUEST_PTR(int32_t, cfg->iSpotTiles)[cfg->iField20] = tidx;
                                        cfg->iField20++;
                                    }
                                    break;
                                }
                                case 35: { /* Special 0x1B000 CPickupSpawner */
                                    if (script_idx < a->iNumScriptables) {
                                        uint32_t sp_va = guest_alloc_zero(0x34u);
                                        if (sp_va) sp_va = call_guest_fn(cpu, 0x100493DCu, sp_va, 0, 0, 0);
                                        mem_w32(sp_va + 0x10u, 0x1B000u);
                                        *GUEST_PTR(TVector4, tmp_vec_va) = pos;
                                        call_vfunc(cpu, sp_va, 0x0Cu, 0x14u, tmp_vec_va, 0, 0);
                                        GUEST_PTR(uint32_t, a->iScriptables)[script_idx++] = sp_va;
                                    }
                                    break;
                                }
                                default:
                                    break;
                            }
                        }
                    }
                }
            }
        }
        cpu->r[13] = saved_sp;

        /* Compute wall face-culling bitmasks (hide faces shared with adjacent non-pyramid walls) */
        for (int32_t y = 0; y < a->iDepth; y++) {
            int32_t y_base = y * a->iHeight * a->iWidth;
            for (int32_t z = 0; z < a->iHeight; z++) {
                int32_t zp = (z + 1 >= a->iHeight) ? (z + 1 - a->iHeight) : (z + 1);
                int32_t zm = (z - 1 < 0) ? (z - 1 + a->iHeight) : (z - 1);
                int32_t row_cur = y_base + z * a->iWidth;
                int32_t row_zp  = y_base + zp * a->iWidth;
                int32_t row_zm  = y_base + zm * a->iWidth;

                for (int32_t x = 0; x < a->iWidth; x++) {
                    int32_t cur = row_cur + x;
                    if (!(tflags[cur] & 0x20000u)) continue;

                    uint32_t mask = 0x3Fu;
                    int32_t xp = (x + 1 >= a->iWidth) ? (x + 1 - a->iWidth) : (x + 1);
                    int32_t xm = (x - 1 < 0) ? (x - 1 + a->iWidth) : (x - 1);

                    if ((tflags[row_cur + xp] & 0x20100u) == 0x20000u) mask &= ~0x01u;
                    if ((tflags[row_cur + xm] & 0x20100u) == 0x20000u) mask &= ~0x02u;

                    if (a->iGridType == 3) {
                        if (z & 1) {
                            if ((tflags[row_zp + xp] & 0x20100u) == 0x20000u) mask &= ~0x04u;
                            if ((tflags[row_zp + x]  & 0x20100u) == 0x20000u) mask &= ~0x10u;
                            if ((tflags[row_zm + xp] & 0x20100u) == 0x20000u) mask &= ~0x08u;
                            if ((tflags[row_zm + x]  & 0x20100u) == 0x20000u) mask &= ~0x20u;
                        } else {
                            if ((tflags[row_zp + x]  & 0x20100u) == 0x20000u) mask &= ~0x04u;
                            if ((tflags[row_zp + xm] & 0x20100u) == 0x20000u) mask &= ~0x10u;
                            if ((tflags[row_zm + x]  & 0x20100u) == 0x20000u) mask &= ~0x08u;
                            if ((tflags[row_zm + xm] & 0x20100u) == 0x20000u) mask &= ~0x20u;
                        }
                    } else {
                        if ((tflags[row_zp + x] & 0x20100u) == 0x20000u) mask &= ~0x04u;
                        if ((tflags[row_zm + x] & 0x20100u) == 0x20000u) mask &= ~0x08u;
                    }
                    tflags[cur] |= mask;
                }
            }
        }

        /* Initialize all scriptable tile effects */
        for (int32_t i = 0; i < a->iNumScriptables; i++) {
            uint32_t sc = GUEST_PTR(uint32_t, a->iScriptables)[i];
            if (sc) call_vfunc(cpu, sc, 0x0Cu, 0x10u, arena_va, 0, 0);
        }

        /* Parse optional level script (<stem>.txt or S60v3 <stem>.lsc) */
        memset(a->iTailBuf, 0, sizeof(a->iTailBuf));
        char txt_name[264];
        replace_ext_ascii(filename, ".txt", txt_name, (int)sizeof(txt_name));
        uint32_t txt_va = 0, txt_sz = 0;
        bool auto_activate = true;
        bool found_script = pak_find_entry(a->iEngine, txt_name, &txt_va, &txt_sz) && txt_va != 0;
        if (!found_script) {
            replace_ext_ascii(filename, ".lsc", txt_name, (int)sizeof(txt_name));
            found_script = pak_find_entry(a->iEngine, txt_name, &txt_va, &txt_sz) && txt_va != 0;
        }

        if (found_script) {
            auto_activate = false;
            const uint8_t *txt_bytes = mem_ptr(txt_va);
            uint8_t line[516];

            for (int pass = 0; pass <= 1; pass++) {
                uint32_t pos = 0;
                int32_t trig_idx = 0;
                bool counting = (pass == 0);

                while (pos < txt_sz) {
                    memset(line, 0, sizeof(line));
                    uint32_t n = 0;
                    while (n < 512u && pos < txt_sz) {
                        uint8_t ch = txt_bytes[pos++];
                        line[n++] = ch;
                        if (ch == '\r') break;
                    }

                    const uint8_t *p = skip_ws_ctrl(line);
                    uint8_t c0 = *p;
                    if (c0 == ';' || c0 == 0 || c0 == 'e') continue;

                    if (c0 == 'n' || c0 == 'N') {
                        if (counting) continue;
                        p = skip_past_char(p, ':');
                        p = skip_ws_ctrl(p);
                        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
                            uint32_t res_id = 0;
                            p += 2;
                            while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) {
                                uint32_t nib = (*p <= '9') ? (uint32_t)(*p - '0')
                                             : (*p <= 'F') ? (uint32_t)(*p - 'A' + 10)
                                             : (uint32_t)(*p - 'a' + 10);
                                res_id = (res_id << 4) | nib;
                                p++;
                            }
                            uint16_t tmp_u16[124];
                            uint32_t nlen = 0;
                            if (hle_rsc_read_u16_str(res_id, tmp_u16, 120, &nlen) && nlen > 0) {
                                for (int lang = 1; lang <= 5; lang++) {
                                    uint32_t dst_va = arena_va + 0xF3F8u + (uint32_t)lang * 0x100u;
                                    memset(mem_ptr(dst_va), 0, 0x100u);
                                    uint32_t out_va = dst_va;
                                    mem_w16(out_va, '"'); out_va += 2u;
                                    for (uint32_t j = 0; j < nlen; j++) {
                                        uint16_t ch = tmp_u16[j];
                                        if (ch <= 0x1Fu) ch = 0x20u;
                                        mem_w16(out_va, ch); out_va += 2u;
                                    }
                                    mem_w16(out_va, '"'); out_va += 2u;
                                    mem_w16(out_va, 0u);
                                }
                            }
                        } else {
                            for (int lang = 1; lang <= 5; lang++) {
                                uint32_t dst_va = arena_va + 0xF3F8u + (uint32_t)lang * 0x100u;
                                memset(mem_ptr(dst_va), 0, 0x100u);
                                while (*p != 0 && *p != '"') p++;
                                uint32_t out_va = dst_va;
                                mem_w16(out_va, *p);
                                out_va += 2u;
                                if (*p != 0) p++;
                                while (*p != 0) {
                                    uint8_t ch = *p++;
                                    mem_w16(out_va, ch);
                                    if (ch == '"') break;
                                    if (mem_r16(out_va) <= 0x1Fu) mem_w16(out_va, 0x20u);
                                    out_va += 2u;
                                }
                                mem_w16(out_va + 2u, 0u);
                            }
                        }
                    } else if (c0 == 't' || c0 == 'T') {
                        if (counting) continue;
                        p++;
                        int32_t tidx = parse_decimal_int(p) - 1;
                        if (tidx < 0 || tidx > 8) continue;
                        p = skip_past_char(p, ':');
                        p = skip_ws_ctrl(p);
                        uint32_t base_off = 0xF9F8u + (uint32_t)tidx * 0x600u;
                        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
                            uint32_t res_id = 0;
                            p += 2;
                            while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) {
                                uint32_t nib = (*p <= '9') ? (uint32_t)(*p - '0')
                                             : (*p <= 'F') ? (uint32_t)(*p - 'A' + 10)
                                             : (uint32_t)(*p - 'a' + 10);
                                res_id = (res_id << 4) | nib;
                                p++;
                            }
                            uint16_t tmp_u16[124];
                            uint32_t nlen = 0;
                            if (hle_rsc_read_u16_str(res_id, tmp_u16, 120, &nlen) && nlen > 0) {
                                for (int lang = 1; lang <= 5; lang++) {
                                    uint32_t out_va = arena_va + base_off + (uint32_t)lang * 0x100u;
                                    memset(mem_ptr(out_va), 0, 0x100u);
                                    for (uint32_t j = 0; j < nlen; j++) {
                                        uint16_t ch = tmp_u16[j];
                                        if (ch <= 0x1Fu) ch = 0x20u;
                                        mem_w16(out_va, ch); out_va += 2u;
                                    }
                                    mem_w16(out_va, 0u);
                                }
                            }
                        } else if (*p == '"') {
                            for (int lang = 1; lang <= 5; lang++) {
                                p = skip_past_char(p, '"');
                                p = skip_ws_ctrl(p);
                                const uint8_t *end = p;
                                while (*end != '"' && *end != '\n' && *end != '\r' && *end != 0) {
                                    end++;
                                }
                                while (end > line && (*end == '"' || *end <= 0x20u)) end--;
                                while (end > line && *end == '"') end--;
                                if ((intptr_t)(end - (p - 2)) > 0x80) {
                                    end = p + 0x7E;
                                }
                                uint32_t out_va = arena_va + base_off + (uint32_t)lang * 0x100u;
                                while (p <= end) {
                                    uint8_t ch = *p++;
                                    mem_w16(out_va, ch);
                                    if (ch == 0) break;
                                    if (mem_r16(out_va) <= 0x1Fu) mem_w16(out_va, 0x20u);
                                    out_va += 2u;
                                }
                                p = skip_past_char(p, '"');
                            }
                        }
                    } else if (c0 == 'p' || c0 == 'P') {
                        if (counting || a->iFieldF3D4 == 0) continue;
                        p = skip_past_char(p, ':');
                        p = skip_ws_ctrl(p);
                        int32_t tag_i = parse_decimal_int(p);
                        int32_t tile  = GUEST_PTR(int32_t, a->iFieldF3D4)[tag_i];
                        p = skip_past_char(p, ',');
                        p = skip_ws_ctrl(p);
                        int32_t val = parse_decimal_int(p);
                        int32_t ptype = (val < 0) ? -1 : ((((val + 1) & 0x7FF) << 12) | 0x10000);
                        uint32_t sc = call_guest_fn(cpu, 0x10041F14u, arena_va, (uint32_t)tile, 0, 0);
                        if (sc) call_vfunc(cpu, sc, 0x0Cu, 0x20u, (uint32_t)ptype, 0, 0);
                    } else if (c0 == 's' || c0 == 'S') {
                        if (counting) continue;
                        p = skip_past_char(p, ':');
                        p = skip_ws_ctrl(p);
                        int32_t tag_i = parse_decimal_int(p);
                        int32_t tile  = GUEST_PTR(int32_t, a->iFieldF3D4)[tag_i];
                        p = skip_past_char(p, ',');
                        p = skip_ws_ctrl(p);
                        int32_t sval = parse_decimal_int(p);
                        uint32_t sc = call_guest_fn(cpu, 0x10041F14u, arena_va, (uint32_t)tile, 0, 0);
                        if (sc) call_vfunc(cpu, sc, 0x0Cu, 0x24u, (uint32_t)sval, 0, 0);
                    } else if (c0 == '@') {
                        auto_activate = true;
                    } else {
                        /* Trigger definition line */
                        if (counting) {
                            trig_idx++;
                            continue;
                        }
                        if (trig_idx >= a->iNumTriggers) break;
                        uint32_t trig_va = a->iTriggers + (uint32_t)trig_idx * 0x40u;

                        /* Field 0: trigger ID (+0x08) */
                        mem_w32(trig_va + 0x08u, (uint32_t)parse_decimal_int(p));

                        /* Field 1: bound scriptable tag or 'X' (+0x00) */
                        p = skip_past_char(p, ',');
                        p = skip_ws_ctrl(p);
                        if (*p == 'X' || *p == 'x') {
                            mem_w32(trig_va + 0x00u, 0u);
                        } else if (a->iFieldF3D4 != 0 && a->iTriggers != 0) {
                            int32_t tag_i = parse_decimal_int(p);
                            int32_t tile  = GUEST_PTR(int32_t, a->iFieldF3D4)[tag_i];
                            uint32_t sc   = call_guest_fn(cpu, 0x10041F14u, arena_va, (uint32_t)tile, 0, 0);
                            mem_w32(trig_va + 0x00u, sc);
                        }

                        /* Field 2: trigger mode/initial-fire (+0x24) */
                        p = skip_past_char(p, ',');
                        mem_w32(trig_va + 0x24u, (uint32_t)parse_decimal_int(p));

                        /* Field 3: dependency operator & trigger ID list (+0x0C, +0x10, +0x14) */
                        p = skip_past_char(p, ',');
                        p = skip_ws_ctrl(p);
                        mem_w32(trig_va + 0x14u, 0u);
                        if (*p == 'X' || *p == 'x') {
                            mem_w32(trig_va + 0x0Cu, 0u);
                        } else {
                            uint32_t op = 0;
                            if (*p == '|')      { op = 1; p++; }
                            else if (*p == '!') { op = 3; p++; }
                            else if (*p == '~') { op = 4; p++; }
                            else if (*p == '&') { op = 2; p++; }
                            else                { op = 2; }
                            mem_w32(trig_va + 0x14u, op);

                            int32_t dep_cnt = 1;
                            for (const uint8_t *q = p; *q != 0 && *q != ','; q++) {
                                if (*q == ':') dep_cnt++;
                            }
                            uint32_t deps_va = guest_alloc_zero((uint32_t)dep_cnt * 4u);
                            mem_w32(trig_va + 0x0Cu, deps_va);
                            mem_w32(trig_va + 0x10u, (uint32_t)dep_cnt);
                            int32_t *deps = GUEST_PTR(int32_t, deps_va);
                            for (int32_t d = 0; d < dep_cnt - 1; d++) {
                                deps[d] = parse_decimal_int(p);
                                while (*p != 0 && *p != ',' && *p != ':') p++;
                                p++;
                            }
                            deps[dep_cnt - 1] = parse_decimal_int(p);
                        }

                        /* Field 4: trigger action type ('S', 'T', 'A') (+0x04, +0x18, +0x1C, +0x2C) */
                        p = skip_past_char(p, ',');
                        p = skip_ws_ctrl(p);
                        uint8_t act = *p;
                        if (act == 'S' || act == 's') {
                            mem_w32(trig_va + 0x04u, 1u);
                        } else if (act == 'T' || act == 't') {
                            mem_w32(trig_va + 0x04u, 2u);
                            p = skip_past_char(p, ',');
                            int32_t v0 = parse_decimal_int(p);
                            mem_w32(trig_va + 0x18u, (uint32_t)v0);
                            while (*p != 0 && *p != ',' && *p != ':') p++;
                            if (*p == ':') {
                                p++;
                                mem_w32(trig_va + 0x1Cu, (uint32_t)parse_decimal_int(p));
                            } else {
                                mem_w32(trig_va + 0x1Cu, (uint32_t)v0);
                            }
                        } else if (act == 'A' || act == 'a') {
                            mem_w32(trig_va + 0x04u, 3u);
                            p = skip_past_char(p, ',');
                            mem_w32(trig_va + 0x2Cu, (uint32_t)parse_decimal_int(p));
                        }
                        trig_idx++;
                    }
                }

                if (counting) {
                    a->iNumTriggers = trig_idx;
                    uint32_t raw_va = guest_alloc_zero((uint32_t)trig_idx * 0x40u + 4u);
                    uint32_t arr_va = 0;
                    if (raw_va) {
                        mem_w32(raw_va, (uint32_t)trig_idx);
                        arr_va = raw_va + 4u;
                        for (int32_t i = 0; i < trig_idx; i++) {
                            uint32_t tv = arr_va + (uint32_t)i * 0x40u;
                            mem_w32(tv + 0x08u, 0xFFFFFFFFu);
                            mem_w8 (tv + 0x28u, 1u);
                        }
                    }
                    a->iTriggers = arr_va;
                }
            }

            /* Fire initial triggers (mode == 1) */
            if (spawn_initial != 0) {
                for (int32_t i = 0; i < a->iNumTriggers; i++) {
                    uint32_t tv = a->iTriggers + (uint32_t)i * 0x40u;
                    if (mem_r32(tv + 0x24u) == 1u) {
                        mem_w32(tv + 0x24u, 0u);
                        call_guest_fn(cpu, 0x1007DE0Cu, tv, 1u, arena_va, 0u);
                    }
                }
            }
        }

        if (spawn_initial != 0 && auto_activate) {
            for (int32_t i = 0; i < a->iNumScriptables; i++) {
                uint32_t sc = GUEST_PTR(uint32_t, a->iScriptables)[i];
                if (sc) call_vfunc(cpu, sc, 0x0Cu, 0x08u, 1u, 0, 0);
            }
        }

        call_guest_fn(cpu, 0x100438ACu, arena_va, (uint32_t)init_shape, 0, 0); /* set_shape_immediate */

        /* Single-player levels only author spawn 0 (layer 11). When played in
         * multiplayer (e.g. S60v3 packs without m_*.dat arenas), deterministically
         * place missing spawns 1..3 on safe, well-spaced floor tiles facing open paths. */
        if ((!has_spawn[1] || !has_spawn[2] || !has_spawn[3]) &&
            a->iWidth > 0 && a->iHeight > 0 && a->iDepth > 0) {
            static const uint32_t kSqDirs[4]  = { 1u, 2u, 4u, 8u };
            static const uint32_t kHexDirs[6] = { 0x81u, 0x82u, 0x83u, 0x84u, 0x85u, 0x86u };
            const uint32_t *dirs = (a->iGridType == 3) ? kHexDirs : kSqDirs;
            int32_t ndirs = (a->iGridType == 3) ? 6 : 4;
            int32_t py = has_spawn[0] ? (a->iSpawnPoints[0].y >> 12) : (a->iDepth - 1);
            if (py < 0) py = 0;
            if (py >= a->iDepth) py = a->iDepth - 1;

            for (int32_t slot = 0; slot < 4; slot++) {
                if (has_spawn[slot]) continue;
                int32_t best_score = -1;
                int32_t best_x = 0, best_z = 0;
                uint32_t best_dir = dirs[0];

                for (int32_t z = 0; z < a->iHeight; z++) {
                    for (int32_t x = 0; x < a->iWidth; x++) {
                        int32_t tidx = (a->iHeight * py + z) * a->iWidth + x;
                        if (tflags[tidx] & 0x00420000u) continue; /* wall or hole */

                        int32_t min_d = a->iWidth + a->iHeight;
                        bool occupied = false;
                        for (int32_t k = 0; k < 4; k++) {
                            if (!has_spawn[k]) continue;
                            int32_t sx = a->iSpawnPoints[k].x >> 12;
                            int32_t sz = a->iSpawnPoints[k].z >> 12;
                            int32_t d = (x > sx ? x - sx : sx - x) + (z > sz ? z - sz : sz - z);
                            if (d == 0) { occupied = true; break; }
                            if (d < min_d) min_d = d;
                        }
                        if (occupied) continue;

                        for (int32_t di = 0; di < ndirs; di++) {
                            TVector4 cur = { x << 12, py << 12, z << 12, FX_ONE };
                            int32_t run = 0;
                            for (int32_t step = 0; step < 6; step++) {
                                TVector4 sg, sw;
                                arena_dir_to_step(a, &sg, &sw, &cur, (int32_t)dirs[di]);
                                cur.x += sg.x;
                                cur.z += sg.z;
                                int32_t cx = cur.x >> 12;
                                int32_t cz = cur.z >> 12;
                                if (cx < 0 || cx >= a->iWidth || cz < 0 || cz >= a->iHeight) break;
                                int32_t cidx = (a->iHeight * py + cz) * a->iWidth + cx;
                                if (tflags[cidx] & 0x00420000u) break;
                                bool hits_spawn = false;
                                if (step < 3) {
                                    for (int32_t k = 0; k < 4; k++) {
                                        if (!has_spawn[k]) continue;
                                        int32_t sx = a->iSpawnPoints[k].x >> 12;
                                        int32_t sz = a->iSpawnPoints[k].z >> 12;
                                        if (cx == sx && cz == sz) { hits_spawn = true; break; }
                                    }
                                }
                                if (hits_spawn) break;
                                run++;
                            }
                            int32_t score = (run >= 4 ? 10000 : run * 2000) + min_d * 64 + run * 8;
                            if (score > best_score) {
                                best_score = score;
                                best_x = x;
                                best_z = z;
                                best_dir = dirs[di];
                            }
                        }
                    }
                }

                if (best_score >= 0) {
                    a->iSpawnPoints[slot] = (TVector4){ best_x << 12, py << 12, best_z << 12, FX_ONE };
                    a->iSpawnDirs[slot] = best_dir;
                } else {
                    a->iSpawnPoints[slot] = a->iSpawnPoints[0];
                    a->iSpawnDirs[slot] = a->iSpawnDirs[0] ? a->iSpawnDirs[0] : dirs[0];
                }
                has_spawn[slot] = true;
            }
        }

        a->iFieldF3E7 = 1;
        bitstream_destroy(&bs);
    }

    /* Overlay repo/embedded localized level names & tutorial briefings for all 6 languages.
     * Slots 1..5 hold EN..IT; slot 0 (unused by 1..5) safely holds Russian (lang 6)
     * without overflowing CArena::iTailBuf (exact sizeof == 0x12FFC). */
    {
        char stem[64];
        extract_level_stem_lower(filename, stem, sizeof(stem));
        static const struct { int lang; uint32_t slot; } kLangSlots[I18N_LANG_COUNT] = {
            { I18N_LANG_EN, 1u },
            { I18N_LANG_FR, 2u },
            { I18N_LANG_DE, 3u },
            { I18N_LANG_ES, 4u },
            { I18N_LANG_IT, 5u },
            { I18N_LANG_RU, 0u }
        };
        bool has_ru_name = false;
        bool has_ru_intro = false;
        for (int k = 0; k < I18N_LANG_COUNT; k++) {
            int lang = kLangSlots[k].lang;
            uint32_t slot = kLangSlots[k].slot;
            const char *lname = i18n_level_name(lang, stem);
            if (lname && lname[0]) {
                write_arena_u16_slot(arena_va + 0xF3F8u + slot * 0x100u, lname, true);
                if (lang == I18N_LANG_RU) has_ru_name = true;
            }
            if (i18n_intro_line(lang, stem, 0) != NULL) {
                for (int tidx = 0; tidx < 9; tidx++) {
                    const char *line_s = i18n_intro_line(lang, stem, tidx);
                    uint32_t dst_va = arena_va + 0xF9F8u + (uint32_t)tidx * 0x600u + slot * 0x100u;
                    write_arena_u16_slot(dst_va, line_s ? line_s : "", false);
                }
                if (lang == I18N_LANG_RU) has_ru_intro = true;
            }
        }
        /* For custom/S60v3-only levels not listed in locale JSONs, mirror EN slot 1 into slot 0.
         * Never mirror per-line when a Russian intro exists, or shorter Russian briefings and
         * blank spacer lines would inherit leftover English lines from slot 1. */
        if (!has_ru_name && mem_r16(arena_va + 0xF3F8u) == 0 && mem_r16(arena_va + 0xF4F8u) != 0) {
            memcpy(mem_ptr(arena_va + 0xF3F8u), mem_ptr(arena_va + 0xF4F8u), 0x100u);
        }
        if (!has_ru_intro) {
            for (int tidx = 0; tidx < 9; tidx++) {
                uint32_t base_off = 0xF9F8u + (uint32_t)tidx * 0x600u;
                if (mem_r16(arena_va + base_off) == 0 && mem_r16(arena_va + base_off + 0x100u) != 0) {
                    memcpy(mem_ptr(arena_va + base_off), mem_ptr(arena_va + base_off + 0x100u), 0x100u);
                }
            }
        }
    }

    /* Fallback level name: copy filename16 into all language name buffers if empty */
    if (mem_r16(arena_va + 0xF4F8u) == 0 && filename16_va != 0) {
        for (int slot = 0; slot <= 5; slot++) {
            uint32_t dst_va = arena_va + 0xF3F8u + (uint32_t)slot * 0x100u;
            uint32_t src = filename16_va;
            uint32_t dst = dst_va;
            for (;;) {
                uint16_t ch = mem_r16(src);
                src += 2u;
                mem_w16(dst, ch);
                dst += 2u;
                if (ch == 0) break;
            }
        }
    }

    /* Spawn initial minimum pickup quota for pickup types 0..7 */
    if (spawn_initial != 0) {
        for (int32_t i = 0; i < 8; i++) {
            for (int32_t k = 0; k < a->iPickupConfigs[i].iMinCount; k++) {
                if (a->iPickupCounts[i] < a->iPickupConfigs[i].iMinCount) {
                    int32_t ptype = (((i + 1) & 0x7FF) << 12) | 0x10000;
                    call_guest_fn(cpu, 0x10042FE0u, arena_va, (uint32_t)ptype,
                                  (uint32_t)a->iPickupConfigs[i].iLifetime, 1u);
                }
            }
        }
    }

    /* Finalize dynamic objects with arena reference */
    if (a->iNumDynamicObjs > 0) {
        const uint32_t *objs = GUEST_PTR(const uint32_t, a->iDynamicObjs);
        for (int32_t i = 0; i < a->iNumDynamicObjs; i++) {
            call_vfunc(cpu, objs[i], 0x2DCu, 0x14u, arena_va, 0, 0);
        }
    }
}

/* 0x10045B70 */
bool decomp_arena_load_level_l(Cpu *cpu) {
    arena_load_level_l(cpu, GUEST_PTR(CArena, cpu->r[0]), cpu->r[0],
                       cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}
