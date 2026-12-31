/*
 * Clean-room C decompilation of Snakes (6r45_1.app) BitStream, Sprites, Localization,
 * Reticle & Vector Font:
 *   - CBitStream (0x100053C8..0x10005684)
 *   - CSprite .spt loader, RLE/2bpp/4bpp/8bpp decoder & SW blitter (0x1008B844..0x1008D3B0)
 *   - CLocalization .R01..R05 resource manager & %U/%0U/%1U formatter (0x1008D3B4..0x1008E1C4)
 *   - CReticle (0x1008E1C8..0x1008E938) & CVectorFont (0x1008E93C..0x1008EC4C)
 *   - Duplicate IMA ADPCM decoder (0x1008EC50)
 */
#include "sprite_loc.h"
#include "vector_font_data.h"
#include "math3d.h"
#include "camera3d.h"
#include "audio_groove.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/symbian.h"

#include <string.h>

extern void recomp_call(Cpu *cpu, uint32_t addr);

/* =========================================================================
 * Helper: Guest Call Bridge
 * ========================================================================= */
static uint32_t call_guest(Cpu *cpu, uint32_t addr, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[0] = r0; cpu->r[1] = r1; cpu->r[2] = r2; cpu->r[3] = r3;
    cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, addr);
    uint32_t ret = cpu->r[0];
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
    return ret;
}

static inline uint32_t bswap32(uint32_t v) {
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) <<  8) |
           ((v & 0x00FF0000u) >>  8) |
           ((v & 0xFF000000u) >> 24);
}

static inline uint16_t bswap16(uint16_t v) {
    return (uint16_t)(((v & 0x00FFu) << 8) | ((v & 0xFF00u) >> 8));
}

/* =========================================================================
 * 1. CBitStream (0x100053C8..0x10005684)
 * ========================================================================= */
void bitstream_reset(CBitStream *bs, int32_t size) {
    if (bs->iOwnsBuf && bs->iBufPtr != 0) {
        guest_free(bs->iBufPtr);
    }
    bs->iBufPtr    = 0;
    bs->iSize      = size;
    bs->iCurPtr    = 0;
    bs->iBitPos    = 0;
    bs->iByteCount = 1;
    if (size != 0 && bs->iOwnsBuf) {
        uint32_t buf = guest_alloc_zero((uint32_t)size);
        bs->iBufPtr = buf;
        bs->iCurPtr = buf;
    }
}

void bitstream_init(CBitStream *bs, int32_t size) {
    bs->iBufPtr    = 0;
    bs->iSize      = 0;
    bs->iCurPtr    = 0;
    bs->iBitPos    = 0;
    bs->iByteCount = 1;
    bs->iOwnsBuf   = 1;
    bitstream_reset(bs, size);
}

void bitstream_destroy(CBitStream *bs) {
    if (bs->iOwnsBuf && bs->iBufPtr != 0) {
        guest_free(bs->iBufPtr);
    }
}

void bitstream_write_bits(CBitStream *bs, int32_t val, int32_t nbits) {
    for (int32_t i = 0; i < nbits; i++) {
        if (bs->iBitPos == 8) {
            bs->iByteCount++;
            if (bs->iSize != 0) {
                bs->iCurPtr++;
                mem_w8(bs->iCurPtr, 0);
            }
            bs->iBitPos = 0;
        }
        if (bs->iSize != 0) {
            uint8_t cur = mem_r8(bs->iCurPtr);
            cur |= (uint8_t)((val & 1) << bs->iBitPos);
            mem_w8(bs->iCurPtr, cur);
            val >>= 1;
        }
        bs->iBitPos++;
    }
}

uint32_t bitstream_read_bits(CBitStream *bs, int32_t nbits) {
    uint32_t out = 0;
    if (bs->iSize == 0) return 0;
    for (int32_t i = 0; i < nbits; i++) {
        if (bs->iBitPos == 8) {
            bs->iByteCount++;
            bs->iCurPtr++;
            bs->iBitPos = 0;
        }
        uint8_t b = mem_r8(bs->iCurPtr);
        if ((b >> bs->iBitPos) & 1u) {
            out |= (1u << i);
        }
        bs->iBitPos++;
    }
    return out;
}

void bitstream_attach_des8(CBitStream *bs, uint32_t des8_addr) {
    bs->iOwnsBuf = 0;
    bitstream_reset(bs, (int32_t)des_len(des8_addr));
    uint32_t ptr = des_data_addr(des8_addr);
    bs->iBufPtr = ptr;
    bs->iCurPtr = ptr;
}

bool decomp_bitstream_ctor(Cpu *cpu) {
    bitstream_init(GUEST_PTR(CBitStream, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

bool decomp_bitstream_reset(Cpu *cpu) {
    bitstream_reset(GUEST_PTR(CBitStream, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

bool decomp_bitstream_dtor(Cpu *cpu) {
    bitstream_destroy(GUEST_PTR(CBitStream, cpu->r[0]));
    if (cpu->r[1] & 1u) guest_free(cpu->r[0]);
    return true;
}

bool decomp_bitstream_write_bits(Cpu *cpu) {
    bitstream_write_bits(GUEST_PTR(CBitStream, cpu->r[0]), (int32_t)cpu->r[1], (int32_t)cpu->r[2]);
    return true;
}

bool decomp_bitstream_read_bits(Cpu *cpu) {
    cpu->r[0] = bitstream_read_bits(GUEST_PTR(CBitStream, cpu->r[0]), (int32_t)cpu->r[1]);
    return true;
}

bool decomp_bitstream_read_file(Cpu *cpu) {
    CBitStream *bs = GUEST_PTR(CBitStream, cpu->r[0]);
    uint32_t rfile_addr = cpu->r[1];
    int32_t  size       = (int32_t)cpu->r[2];
    bs->iOwnsBuf = 1;
    bitstream_reset(bs, size);

    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 16u;
    uint32_t ptr8_va = cpu->r[13];
    mem_w32(ptr8_va + 0u, ((uint32_t)DES_PTR << 28) | ((uint32_t)size & DES_LEN_MASK));
    mem_w32(ptr8_va + 4u, (uint32_t)size);
    mem_w32(ptr8_va + 8u, bs->iBufPtr);
    call_guest(cpu, 0x10093C0Cu, rfile_addr, ptr8_va, 0, 0); /* EFSRV::RFile::Read(TDes8&) */
    cpu->r[13] = saved_sp;
    return true;
}

bool decomp_bitstream_attach_des8(Cpu *cpu) {
    bitstream_attach_des8(GUEST_PTR(CBitStream, cpu->r[0]), cpu->r[1]);
    return true;
}

/* =========================================================================
 * 2. CSprite (0x1008B844..0x1008D3B0)
 * ========================================================================= */
static void sprite_init(CSprite *s) {
    s->vtable      = VTABLE_CSPRITE;
    s->iOriginX    = 0;
    s->iOriginY    = 0;
    s->iFrames     = 0;
    s->iPalette    = 0;
    s->iNumFrames  = 0;
    s->iWidth      = 0;
    s->iHeight     = 0;
    s->iCurFrame   = 0;
    s->iHasAlpha   = 0;
    s->iCompressed = 0;
    s->iFading     = 0;
    s->iVisible    = 1;
}

static void sprite_read_header(CSprite *s, CBitStream *bs) {
    uint8_t flags = (uint8_t)(bitstream_read_bits(bs, 8) & 0xFFu);
    s->iNumFrames = (int32_t)bswap32(bitstream_read_bits(bs, 32));
    s->iWidth     = (int32_t)bswap32(bitstream_read_bits(bs, 32));
    s->iHeight    = (int32_t)bswap32(bitstream_read_bits(bs, 32));
    if (flags & 4u) {
        s->iOriginX = (int32_t)bswap32(bitstream_read_bits(bs, 32));
        s->iOriginY = (int32_t)bswap32(bitstream_read_bits(bs, 32));
    } else {
        s->iOriginX = s->iWidth  >> 1;
        s->iOriginY = s->iHeight >> 1;
    }
    s->iCompressed = (flags & 2u) ? 1u : 0u;
}

static void sprite_decompress_frame(const CSprite *s, uint16_t *dst, const uint8_t *src, int32_t src_len) {
    const uint16_t *pal = GUEST_PTR(const uint16_t, s->iPalette);
    int32_t si = 0, di = 0;
    int32_t total_px = s->iWidth * s->iHeight;

    if (s->iCompressed) {
        if (s->iIs4bpp || s->iIs2bpp) {
            while (si < src_len) {
                uint8_t b = src[si++];
                uint16_t col = pal[b & 0x0Fu];
                int32_t run = 1;
                if (b & 0x80u) {
                    run = (b & 0x70u) >> 4;
                    if (run == 0) {
                        int shift = 0;
                        do {
                            b = src[si++];
                            run |= (int32_t)(b & 0x7Fu) << shift;
                            shift += 7;
                        } while (b & 0x80u);
                    }
                }
                while (run-- > 0) dst[di++] = col;
            }
        } else {
            while (si < src_len) {
                uint8_t b = src[si++];
                uint16_t col = pal[b & 0x7Fu];
                int32_t run = 1;
                if (b & 0x80u) {
                    run = 0;
                    int shift = 0;
                    do {
                        b = src[si++];
                        run |= (int32_t)(b & 0x7Fu) << shift;
                        shift += 7;
                    } while (b & 0x80u);
                }
                while (run-- > 0) dst[di++] = col;
            }
        }
        return;
    }

    if (s->iIs2bpp) {
        int32_t blocks = src_len >> 2;
        for (int32_t k = 0; k < blocks; k++) {
            for (int j = 0; j < 4; j++) {
                uint8_t b = src[si++];
                dst[di++] = pal[(b >> 0) & 3u];
                dst[di++] = pal[(b >> 2) & 3u];
                dst[di++] = pal[(b >> 4) & 3u];
                dst[di++] = pal[(b >> 6) & 3u];
            }
        }
        while (si < src_len) {
            uint8_t b = src[si++];
            for (int sh = 0; sh < 8; sh += 2) {
                dst[di++] = pal[(b >> sh) & 3u];
                if (di >= total_px) return;
            }
        }
    } else if (s->iIs4bpp) {
        int32_t blocks = src_len >> 3;
        for (int32_t k = 0; k < blocks; k++) {
            for (int j = 0; j < 8; j++) {
                uint8_t b = src[si++];
                dst[di++] = pal[b & 0x0Fu];
                dst[di++] = pal[(b >> 4) & 0x0Fu];
            }
        }
        while (si < src_len) {
            uint8_t b = src[si++];
            dst[di++] = pal[b & 0x0Fu];
            if (di >= total_px) return;
            dst[di++] = pal[(b >> 4) & 0x0Fu];
            if (di >= total_px) return;
        }
    } else {
        int32_t blocks = src_len >> 4;
        for (int32_t k = 0; k < blocks; k++) {
            for (int j = 0; j < 16; j++) {
                dst[di++] = pal[src[si++]];
            }
        }
        while (si < src_len) {
            dst[di++] = pal[src[si++]];
            if (di >= total_px) return;
        }
    }
}

static void sprite_read_frames_l(CSprite *s, CBitStream *bs) {
    s->iNumColors = (int16_t)(bitstream_read_bits(bs, 8) & 0xFFu);
    if (s->iNumColors > 0) {
        s->iPalette = guest_alloc((uint32_t)s->iNumColors * 2u);
        uint16_t *pal = GUEST_PTR(uint16_t, s->iPalette);
        for (int32_t i = 0; i < s->iNumColors; i++) {
            uint16_t col = bswap16((uint16_t)bitstream_read_bits(bs, 16));
            pal[i] = col;
            if ((col & 0xF000u) == 0) s->iHasAlpha = 1;
        }
    }

    s->iIs4bpp = 0;
    s->iIs2bpp = 0;
    int32_t raw_bytes;
    int32_t total_px = s->iWidth * s->iHeight;
    if (s->iNumColors <= 4) {
        s->iIs2bpp = 1;
        raw_bytes = (total_px >> 2) + ((total_px & 3) ? 1 : 0);
    } else if (s->iNumColors <= 16) {
        s->iIs4bpp = 1;
        raw_bytes = (total_px >> 1) + ((total_px & 1) ? 1 : 0);
    } else {
        raw_bytes = total_px;
    }

    s->iFrames = guest_alloc((uint32_t)s->iNumFrames * 8u);
    memset(mem_ptr(s->iFrames), 0, (size_t)s->iNumFrames * 4u);
    for (int32_t f = 0; f < s->iNumFrames; f++) {
        uint32_t fbuf = guest_alloc((uint32_t)total_px * 4u);
        mem_w32(s->iFrames + (uint32_t)f * 4u, fbuf);
    }

    if (s->iCompressed) {
        for (int32_t f = 0; f < s->iNumFrames; f++) {
            int32_t clen = (int32_t)bswap32(bitstream_read_bits(bs, 32));
            uint32_t tmp_va = guest_alloc((uint32_t)clen);
            uint8_t *tmp = mem_ptr(tmp_va);
            for (int32_t i = 0; i < clen; i++) {
                tmp[i] = (uint8_t)bitstream_read_bits(bs, 8);
            }
            uint32_t dst_va = mem_r32(s->iFrames + (uint32_t)f * 4u);
            sprite_decompress_frame(s, GUEST_PTR(uint16_t, dst_va), tmp, clen);
            if (tmp_va) guest_free(tmp_va);
        }
    } else {
        uint32_t tmp_va = guest_alloc((uint32_t)raw_bytes);
        uint8_t *tmp = mem_ptr(tmp_va);
        for (int32_t f = 0; f < s->iNumFrames; f++) {
            for (int32_t i = 0; i < raw_bytes; i++) {
                tmp[i] = (uint8_t)bitstream_read_bits(bs, 8);
            }
            uint32_t dst_va = mem_r32(s->iFrames + (uint32_t)f * 4u);
            sprite_decompress_frame(s, GUEST_PTR(uint16_t, dst_va), tmp, raw_bytes);
        }
        if (tmp_va) guest_free(tmp_va);
    }
}

static uint32_t sprite_create_from_bs_l(CBitStream *bs) {
    uint32_t spr_va = guest_alloc_zero(sizeof(CSprite));
    if (spr_va) {
        CSprite *s = GUEST_PTR(CSprite, spr_va);
        sprite_init(s);
        sprite_read_header(s, bs);
        sprite_read_frames_l(s, bs);
    }
    return spr_va;
}

bool decomp_sprite_ctor(Cpu *cpu) {
    sprite_init(GUEST_PTR(CSprite, cpu->r[0]));
    return true;
}

bool decomp_sprite_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t flags   = cpu->r[1];
    CSprite *s = GUEST_PTR(CSprite, self_va);
    s->vtable = VTABLE_CSPRITE;
    if (s->iFrames) {
        for (int32_t i = 0; i < s->iNumFrames; i++) {
            uint32_t fbuf = mem_r32(s->iFrames + (uint32_t)i * 4u);
            if (fbuf) guest_free(fbuf);
            mem_w32(s->iFrames + (uint32_t)i * 4u, 0u);
        }
        guest_free(s->iFrames);
        s->iFrames = 0;
    }
    if (s->iPalette) {
        guest_free(s->iPalette);
    }
    if (flags & 1u) guest_free(self_va);
    cpu->r[0] = self_va;
    return true;
}

bool decomp_sprite_create_file_l(Cpu *cpu) {
    uint32_t cstr16 = cpu->r[0];
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 0x260u;
    uint32_t size_va  = cpu->r[13] + 0x00u;
    uint32_t rfile_va = cpu->r[13] + 0x04u;
    uint32_t ptrc_va  = cpu->r[13] + 0x0Cu;
    uint32_t rfs_va   = cpu->r[13] + 0x14u;
    uint32_t bs_va    = cpu->r[13] + 0x18u;
    uint32_t path_va  = cpu->r[13] + 0x30u;

    mem_w32(rfs_va, 0u);
    call_guest(cpu, 0x10093BECu, rfs_va, 4u, 0, 0); /* RFs::Connect(4) */
    call_guest(cpu, 0x1009312Cu, ptrc_va, cstr16, 0, 0); /* TPtrC16(cstr16) */
    call_guest(cpu, 0x10092E0Cu, path_va, 0x100u, 0, 0); /* TBuf<256> */
    call_guest(cpu, 0x1002384Cu, path_va, ptrc_va, 0, 0); /* resolve path */

    mem_w32(rfile_va + 0u, 0u);
    mem_w32(rfile_va + 4u, 0u);
    uint32_t spr_va = 0;
    if (call_guest(cpu, 0x10093D0Cu, rfile_va, rfs_va, path_va, 0u) == 0) {
        CBitStream *bs = GUEST_PTR(CBitStream, bs_va);
        bitstream_init(bs, 0);
        call_guest(cpu, 0x10093D3Cu, rfile_va, size_va, 0, 0); /* RFile::Size */
        int32_t fsize = (int32_t)mem_r32(size_va);
        bs->iOwnsBuf = 1;
        bitstream_reset(bs, fsize);
        uint32_t ptr8_va = size_va; /* reuse stack slot after reading size */
        /* Allocate tiny temp TPtr8 below current sp */
        cpu->r[13] -= 16u;
        ptr8_va = cpu->r[13];
        mem_w32(ptr8_va + 0u, ((uint32_t)DES_PTR << 28) | ((uint32_t)fsize & DES_LEN_MASK));
        mem_w32(ptr8_va + 4u, (uint32_t)fsize);
        mem_w32(ptr8_va + 8u, bs->iBufPtr);
        call_guest(cpu, 0x10093C0Cu, rfile_va, ptr8_va, 0, 0);
        cpu->r[13] += 16u;
        call_guest(cpu, 0x10093D1Cu, rfile_va, 0, 0, 0); /* RFile::Close */
        spr_va = sprite_create_from_bs_l(bs);
        bitstream_destroy(bs);
    }
    call_guest(cpu, 0x10092E7Cu, rfs_va, 0, 0, 0); /* RFs::Close */
    cpu->r[13] = saved_sp;
    cpu->r[0]  = spr_va;
    return true;
}

bool decomp_sprite_create_des_l(Cpu *cpu) {
    /* TPtr8/TPtrC8 passed by value in r0, r1, r2 */
    uint32_t w0 = cpu->r[0], w1 = cpu->r[1], w2 = cpu->r[2];
    uint32_t type = w0 >> 28;
    int32_t  len  = (int32_t)(w0 & DES_LEN_MASK);
    uint32_t ptr  = (type == DES_PTRC) ? w1 : (type == DES_PTR) ? w2 : (type == DES_BUFC_PTR) ? (w2 + 4u) : w2;
    if (ptr == 0 || len <= 0) {
        cpu->r[0] = 0;
        return true;
    }

    CBitStream bs;
    bitstream_init(&bs, 0);
    bs.iOwnsBuf = 0;
    bitstream_reset(&bs, len);
    bs.iBufPtr = ptr;
    bs.iCurPtr = ptr;
    uint32_t spr_va = sprite_create_from_bs_l(&bs);
    bitstream_destroy(&bs);
    cpu->r[0] = spr_va;
    return true;
}

bool decomp_sprite_create_bs_l(Cpu *cpu) {
    cpu->r[0] = sprite_create_from_bs_l(GUEST_PTR(CBitStream, cpu->r[0]));
    return true;
}

bool decomp_sprite_create_blank_l(Cpu *cpu) {
    int32_t w = (int32_t)cpu->r[0];
    int32_t h = (int32_t)cpu->r[1];
    uint32_t spr_va = guest_alloc_zero(sizeof(CSprite));
    CSprite *s = GUEST_PTR(CSprite, spr_va);
    sprite_init(s);
    s->iWidth     = w;
    s->iHeight    = h;
    s->iNumFrames = 1;
    s->iFrames    = guest_alloc(8u);
    mem_w32(s->iFrames, guest_alloc((uint32_t)(w * h * 4)));
    cpu->r[0] = spr_va;
    return true;
}

bool decomp_sprite_copy_screen(Cpu *cpu) {
    CSprite *s = GUEST_PTR(CSprite, cpu->r[0]);
    const uint16_t *src = GUEST_PTR(const uint16_t, cpu->r[1]);
    uint16_t       *dst = GUEST_PTR(uint16_t, mem_r32(s->iFrames));
    int32_t n = s->iWidth * s->iHeight - 1;
    for (int32_t i = 0; i < n; i++) {
        dst[i] = src[i] | 0xF000u;
    }
    return true;
}

static void sprite_blit_impl(CSprite *dst_spr, int32_t x, int32_t y, const CSprite *src_spr) {
    if (!src_spr) return;
    int32_t x0 = x - src_spr->iOriginX;
    int32_t x1 = x0 + src_spr->iWidth;
    int32_t y0 = y - src_spr->iOriginY;
    int32_t y1 = y0 + src_spr->iHeight;
    int32_t sx = 0, sy = 0;

    if (x0 < 0) { sx = -x0; x0 = 0; }
    if (x0 > 176) return;
    if (y0 < 0) { sy = -y0; y0 = 0; }
    if (y0 > 206) return;
    if (x1 < 0) return;
    if (x1 >= 176) x1 = 176;
    if (y1 < 0) return;
    if (y1 >= 206) y1 = 206;

    const uint16_t *src = GUEST_PTR(const uint16_t, mem_r32(src_spr->iFrames)) + sy * src_spr->iWidth + sx;
    uint16_t       *dst = GUEST_PTR(uint16_t, mem_r32(dst_spr->iFrames)) + y0 * dst_spr->iWidth + x0;
    int32_t copy_w   = x1 - x0;
    int32_t src_skip = src_spr->iWidth - copy_w;
    int32_t dst_skip = dst_spr->iWidth - copy_w;

    if (src_spr->iHasAlpha) {
        for (int32_t ry = y0; ry < y1; ry++) {
            for (int32_t rx = x0; rx < x1; rx++) {
                uint16_t px = *src++;
                if (px & 0xF000u) *dst = px;
                dst++;
            }
            src += src_skip;
            dst += dst_skip;
        }
    } else {
        for (int32_t ry = y0; ry < y1; ry++) {
            for (int32_t rx = x0; rx < x1; rx++) {
                *dst++ = *src++;
            }
            src += src_skip;
            dst += dst_skip;
        }
    }
}

bool decomp_sprite_blit_pt(Cpu *cpu) {
    if (cpu->r[0] == 0 || cpu->r[3] == 0) return true;
    uint32_t pt_va = cpu->r[1];
    int32_t x = (int32_t)mem_r32(pt_va + 4u);
    int32_t y = (int32_t)mem_r32(pt_va + 8u);
    const CSprite *src = GUEST_PTR(const CSprite, cpu->r[3]);
    sprite_blit_impl(GUEST_PTR(CSprite, cpu->r[0]), x, y, src);
    return true;
}

bool decomp_sprite_blit(Cpu *cpu) {
    if (cpu->r[0] == 0 || cpu->r[3] == 0) return true;
    const CSprite *src = GUEST_PTR(const CSprite, cpu->r[3]);
    sprite_blit_impl(GUEST_PTR(CSprite, cpu->r[0]), (int32_t)cpu->r[1], (int32_t)cpu->r[2], src);
    return true;
}

bool decomp_sprite_read_header(Cpu *cpu) {
    sprite_read_header(GUEST_PTR(CSprite, cpu->r[0]), GUEST_PTR(CBitStream, cpu->r[1]));
    return true;
}

bool decomp_sprite_read_frames_l(Cpu *cpu) {
    sprite_read_frames_l(GUEST_PTR(CSprite, cpu->r[0]), GUEST_PTR(CBitStream, cpu->r[1]));
    return true;
}

bool decomp_sprite_decompress_frame(Cpu *cpu) {
    sprite_decompress_frame(GUEST_PTR(const CSprite, cpu->r[0]),
                            GUEST_PTR(uint16_t, cpu->r[1]),
                            mem_ptr(cpu->r[2]),
                            (int32_t)cpu->r[3]);
    return true;
}

bool decomp_sprite_fill(Cpu *cpu) {
    if (cpu->r[0] == 0) return true;
    CSprite *s = GUEST_PTR(CSprite, cpu->r[0]);
    uint16_t col = (uint16_t)(cpu->r[1] & 0xFFFFu);
    if ((col & 0xF000u) == 0) s->iHasAlpha = 1;
    uint16_t *dst = GUEST_PTR(uint16_t, mem_r32(s->iFrames));
    int32_t n = s->iWidth * s->iHeight;
    for (int32_t i = 0; i < n; i++) dst[i] = col;
    return true;
}

bool decomp_sprite_dump_all(Cpu *cpu)   { (void)cpu; return true; }
bool decomp_sprite_dump_frame(Cpu *cpu) { (void)cpu; return true; }

bool decomp_sprite_draw_to_rend(Cpu *cpu) {
    if (cpu->r[0] == 0) return true;
    const CSprite        *s    = GUEST_PTR(const CSprite, cpu->r[0]);
    uint32_t              rend = cpu->r[1];
    const TSpriteDrawCmd *cmd  = GUEST_PTR(const TSpriteDrawCmd, cpu->r[2]);

    if (!s->iVisible) return true;

    uint16_t *fb = GUEST_PTR(uint16_t, mem_r32(rend + 0x274u));
    int32_t frame = s->iCurFrame;
    if (cmd->flags & 2u) {
        frame = cmd->frame;
        while (frame < 0)             frame += s->iNumFrames;
        while (frame >= s->iNumFrames) frame -= s->iNumFrames;
    }

    const uint16_t *src = GUEST_PTR(const uint16_t, mem_r32(s->iFrames + (uint32_t)frame * 4u));
    int32_t w = s->iWidth;
    int32_t h = s->iHeight;
    if (cmd->flags & 0x20u) {
        w = fx_mul(w << 12, cmd->crop_fp) >> 12;
    }

    int32_t step = s->iFadeStep + 1;
    int32_t dx = cmd->x - s->iOriginX * step;
    while (dx < 0) {
        w--;
        src++;
        dx += step;
    }
    while (dx + w * step > 176) {
        w--;
        if (w == 0) break;
    }
    int32_t dst_row_skip = (176 - w) * step;

    int32_t dy = cmd->y - s->iOriginY * step;
    while (dy < 0) {
        h--;
        src += s->iWidth;
        dy += step;
    }
    while (dy + h * step > 206) {
        h--;
        if (h == 0) break;
    }

    uint16_t *dst = fb + dy * 176 + dx;
    int32_t src_row_skip = s->iWidth - w;

    if (cmd->flags & 1u) {
        uint16_t tint = cmd->tint16;
        if (s->iHasAlpha) {
            for (int32_t y = 0; y < h; y++) {
                for (int32_t x = 0; x < w; x++) {
                    if (*src++ & 0xF000u) *dst = tint;
                    dst += step;
                }
                src += src_row_skip;
                dst += dst_row_skip;
            }
        } else {
            for (int32_t y = 0; y < h; y++) {
                for (int32_t x = 0; x < w; x++) {
                    if (*src++ & 0x0FFFu) *dst = tint;
                    dst += step;
                }
                src += src_row_skip;
                dst += dst_row_skip;
            }
        }
    } else if (cmd->flags & 0x10u) {
        uint32_t a     = (uint32_t)(cmd->alpha & 0xF) << 12;
        uint32_t inv_a = (uint32_t)(15 - (cmd->alpha & 0xF)) << 12;
        const uint16_t *lut = GUEST_PTR(const uint16_t, mem_r32(rend + 0x268u));
        if (s->iHasAlpha) {
            for (int32_t y = 0; y < h; y++) {
                for (int32_t x = 0; x < w; x++) {
                    uint16_t px = *src++;
                    if (px & 0xF000u) {
                        *dst = (uint16_t)(lut[a | (px & 0x0FFFu)] + lut[inv_a | (*dst & 0x0FFFu)]);
                    }
                    dst += step;
                }
                src += src_row_skip;
                dst += dst_row_skip;
            }
        } else {
            for (int32_t y = 0; y < h; y++) {
                for (int32_t x = 0; x < w; x++) {
                    uint16_t px = *src++;
                    *dst = (uint16_t)(lut[a | (px & 0x0FFFu)] + lut[inv_a | (*dst & 0x0FFFu)]);
                    dst += step;
                }
                src += src_row_skip;
                dst += dst_row_skip;
            }
        }
    } else {
        if (s->iHasAlpha) {
            for (int32_t y = 0; y < h; y++) {
                for (int32_t x = 0; x < w; x++) {
                    uint16_t px = *src++;
                    if (px & 0xF000u) *dst = px;
                    dst += step;
                }
                src += src_row_skip;
                dst += dst_row_skip;
            }
        } else {
            for (int32_t y = 0; y < h; y++) {
                for (int32_t x = 0; x < w; x++) {
                    *dst = *src++;
                    dst += step;
                }
                src += src_row_skip;
                dst += dst_row_skip;
            }
        }
    }
    return true;
}

bool decomp_sprite_update(Cpu *cpu) {
    CSprite *s = GUEST_PTR(CSprite, cpu->r[0]);
    if (s->iAnimating) {
        s->iCurFrame++;
        if (s->iCurFrame >= s->iNumFrames) s->iCurFrame = 0;
    }
    if (s->iFading) {
        if (s->iFadeIn) {
            s->iFadeStep--;
            if (s->iFadeStep < 0) {
                s->iFadeStep = 0;
                s->iFading   = 0;
            }
        } else {
            s->iFadeStep++;
            if (s->iFadeStep > 16) {
                s->iVisible  = 0;
                s->iFadeStep = 0;
                s->iFading   = 0;
            }
        }
    }
    if (s->iFadeDelay > 0) {
        s->iFadeDelay--;
        if (s->iFadeDelay == 0) {
            s->iFadeStep = s->iFadeIn ? 16 : 0;
            s->iFading   = 1;
        }
    }
    return true;
}

bool decomp_sprite_apply_fade_lut(Cpu *cpu) {
    CSprite *s = GUEST_PTR(CSprite, cpu->r[0]);
    const uint16_t *lut = GUEST_PTR(const uint16_t, cpu->r[1]);
    uint32_t level = (cpu->r[2] & 0xFu) << 12;
    uint16_t *px = GUEST_PTR(uint16_t, mem_r32(s->iFrames));
    int32_t n = s->iWidth * s->iHeight;
    for (int32_t i = 0; i < n; i++) {
        if (px[i] & 0xF000u) {
            px[i] = lut[level | (px[i] & 0x0FFFu)] | 0xF000u;
        }
    }
    return true;
}

/* =========================================================================
 * 3. CLocalization (0x1008D3B4..0x1008E1C4, 0x10094918)
 * ========================================================================= */
int32_t loc_map_language(int32_t symbian_lang) {
    switch (symbian_lang) {
        case 2: case 11: case 21: case 24: case 51: return 2; /* French */
        case 3: case 12: case 22:                   return 3; /* German */
        case 4: case 44: case 82: case 83:          return 4; /* Spanish */
        case 5: case 61:                            return 5; /* Italian */
        default:                                    return 1; /* English */
    }
}

bool decomp_loc_map_language(Cpu *cpu) {
    cpu->r[0] = (uint32_t)loc_map_language((int32_t)cpu->r[0]);
    return true;
}

bool decomp_loc_compare_entry(Cpu *cpu) {
    int32_t a = (int32_t)mem_r32(cpu->r[0] + 8u);
    int32_t b = (int32_t)mem_r32(cpu->r[1] + 8u);
    cpu->r[0] = (a == b) ? 0u : (a > b ? 1u : 0xFFFFFFFFu);
    return true;
}

bool decomp_loc_static(Cpu *cpu) {
    cpu->r[0] = call_guest(cpu, 0x1009281Cu, LOC_STATIC_UID, 0, 0, 0); /* CCoeEnv::Static(TUid) */
    return true;
}

bool decomp_loc_construct_l(Cpu *cpu) { (void)cpu; return true; }

static void loc_ctor_impl(Cpu *cpu, uint32_t self_va, const uint8_t *tbuf256) {
    call_guest(cpu, 0x1009282Cu, self_va, LOC_STATIC_UID, 1u, 0); /* CCoeStatic(uid, EApp) */
    mem_w32(self_va + 0x000u, VTABLE_CLOCALIZATION);
    mem_w32(self_va + 0x018u, 1u);
    memcpy(mem_ptr(self_va + 0x01Cu), tbuf256, 0x208u);
    mem_w32(self_va + 0x224u, 0xFFFFFFFFu);
    call_guest(cpu, 0x100941DCu, self_va + 0x228u, 0, 0, 0); /* RResourceFile() */
    call_guest(cpu, 0x100937DCu, self_va + 0x24Cu, 0, 0, 0); /* RPointerArrayBase() */
    mem_w32(self_va + 0x25Cu, 0x1008D3B4u);
}

static uint32_t loc_new_l_impl(Cpu *cpu, const uint8_t *tbuf256) {
    uint32_t self_va = call_guest(cpu, 0x1009317Cu, 0x260u, 0, 0, 0); /* CBase::operator newL */
    if (self_va) loc_ctor_impl(cpu, self_va, tbuf256);
    return self_va;
}

static void loc_reset_impl(Cpu *cpu, uint32_t self_va) {
    uint32_t arr = self_va + 0x24Cu;
    int32_t cnt = (int32_t)call_guest(cpu, 0x100937FCu, arr, 0, 0, 0); /* Count() */
    for (int32_t i = 0; i < cnt; i++) {
        uint32_t slot  = call_guest(cpu, 0x1009380Cu, arr, (uint32_t)i, 0, 0); /* At(i) */
        uint32_t entry = mem_r32(slot);
        uint32_t h0 = mem_r32(entry + 0u);
        if (h0) guest_free(h0);
        mem_w32(entry + 0u, 0u);
        uint32_t h1 = mem_r32(entry + 4u);
        if (h1) guest_free(h1);
        mem_w32(entry + 4u, 0u);
    }
    /* ResetAndDestroy */
    uint32_t entries = mem_r32(arr + 4u);
    mem_w32(arr, 0u);
    for (int32_t i = 0; i < cnt; i++) {
        uint32_t p = mem_r32(entries + (uint32_t)i * 4u);
        if (p) guest_free(p);
    }
    call_guest(cpu, 0x1009384Cu, arr, 0, 0, 0); /* Reset() */
    call_guest(cpu, 0x1009387Cu, arr, 0, 0, 0); /* Compress() */
    if ((int32_t)mem_r32(self_va + 0x224u) != -1) {
        call_guest(cpu, 0x100941ECu, self_va + 0x228u, 0, 0, 0); /* RResourceFile::Close() */
        mem_w32(self_va + 0x224u, 0xFFFFFFFFu);
    }
}

static void loc_set_language_l_impl(Cpu *cpu, uint32_t self_va, int32_t lang) {
    loc_reset_impl(cpu, self_va);
    int32_t mapped = loc_map_language(lang);
    mem_w32(self_va + 0x18u, (uint32_t)mapped);

    /* Build "<basePath_without_ext>.R%02d" using TParse / RResourceFile HLE */
    uint32_t saved_sp = cpu->r[13];
    cpu->r[13] -= 0x480u;
    uint32_t path_va  = cpu->r[13] + 0x050u;
    uint32_t ext_va   = cpu->r[13] + 0x258u;
    uint32_t parse_va = cpu->r[13] + 0x26Cu;

    call_guest(cpu, 0x10093C4Cu, parse_va, 0, 0, 0); /* TParse() */
    /* ext = ".R%02d" */
    char ext_str[8];
    ext_str[0] = '.'; ext_str[1] = 'R';
    ext_str[2] = (char)('0' + (mapped / 10) % 10);
    ext_str[3] = (char)('0' + (mapped % 10));
    ext_str[4] = '\0';
    mem_w32(ext_va + 0u, ((uint32_t)DES_BUF << 28) | 4u);
    mem_w32(ext_va + 4u, 5u);
    for (int i = 0; i < 4; i++) mem_w16(ext_va + 8u + (uint32_t)i * 2u, (uint16_t)ext_str[i]);

    call_guest(cpu, 0x10093C5Cu, parse_va, ext_va, self_va + 0x1Cu, 0u); /* TParse::Set */
    uint32_t full_des = call_guest(cpu, 0x10093DBCu, parse_va, 0, 0, 0); /* TParseBase::FullName */
    call_guest(cpu, 0x100931ECu, path_va, full_des, 0x100u, 0);          /* TBuf<256>(full_des) */

    uint32_t coe_env = call_guest(cpu, 0x1009250Cu, 0, 0, 0, 0);         /* CCoeEnv::Static() */
    uint32_t rfs_va  = coe_env + 0x1Cu;
    uint32_t rres_va = self_va + 0x228u;

    /* Try opening exact .Rxx, falling back to NearestLanguageFile if needed */
    uint32_t trap_va = cpu->r[13] + 4u;
    uint32_t err_va  = cpu->r[13] + 0u;
    mem_w32(err_va, 0u);
    if (call_guest(cpu, 0x10092EACu, trap_va, err_va, 0, 0) == 0) {
        call_guest(cpu, 0x1009422Cu, rres_va, rfs_va, path_va, 0); /* RResourceFile::OpenL */
        call_guest(cpu, 0x10092EBCu, 0, 0, 0, 0);                  /* TTrap::UnTrap */
    }
    if (mem_r32(err_va) != 0) {
        call_guest(cpu, 0x1009423Cu, rfs_va, path_va, 0, 0);       /* NearestLanguageFile */
        call_guest(cpu, 0x1009422Cu, rres_va, rfs_va, path_va, 0); /* OpenL */
    }
    call_guest(cpu, 0x1009424Cu, rres_va, 0, 0, 0);                /* ConfirmSignatureL(0) */
    mem_w32(self_va + 0x224u, mem_r32(rres_va + 0x0Cu));
    cpu->r[13] = saved_sp;
}

static void read_byval_tbuf256(Cpu *cpu, uint8_t out[0x208], bool has_this) {
    if (has_this) {
        memcpy(out + 0, &cpu->r[1], 4);
        memcpy(out + 4, &cpu->r[2], 4);
        memcpy(out + 8, &cpu->r[3], 4);
        memcpy(out + 12, mem_ptr(cpu->r[13]), 0x1FCu);
    } else {
        memcpy(out + 0,  &cpu->r[0], 4);
        memcpy(out + 4,  &cpu->r[1], 4);
        memcpy(out + 8,  &cpu->r[2], 4);
        memcpy(out + 12, &cpu->r[3], 4);
        memcpy(out + 16, mem_ptr(cpu->r[13]), 0x1F8u);
    }
}

bool decomp_loc_new_l(Cpu *cpu) {
    uint8_t tbuf[0x208];
    read_byval_tbuf256(cpu, tbuf, false);
    cpu->r[0] = loc_new_l_impl(cpu, tbuf);
    return true;
}

bool decomp_loc_new_lc(Cpu *cpu) {
    uint8_t tbuf[0x208];
    read_byval_tbuf256(cpu, tbuf, false);
    uint32_t self_va = loc_new_l_impl(cpu, tbuf);
    call_guest(cpu, 0x1009318Cu, self_va, 0, 0, 0); /* CleanupStack::PushL(CBase*) */
    cpu->r[0] = self_va;
    return true;
}

bool decomp_loc_init_default_l(Cpu *cpu) {
    uint8_t tbuf[0x208];
    read_byval_tbuf256(cpu, tbuf, false);
    uint32_t self_va = loc_new_l_impl(cpu, tbuf);
    int32_t lang = (int32_t)call_guest(cpu, 0x1009327Cu, 0, 0, 0, 0); /* User::Language() */
    loc_set_language_l_impl(cpu, self_va, lang);
    cpu->r[0] = self_va;
    return true;
}

bool decomp_loc_init_lang_l(Cpu *cpu) {
    uint8_t tbuf[0x208];
    read_byval_tbuf256(cpu, tbuf, false);
    int32_t lang = (int32_t)mem_r32(cpu->r[13] + 0x1F8u);
    uint32_t self_va = loc_new_l_impl(cpu, tbuf);
    loc_set_language_l_impl(cpu, self_va, lang);
    cpu->r[0] = self_va;
    return true;
}

bool decomp_loc_ctor(Cpu *cpu) {
    uint8_t tbuf[0x208];
    read_byval_tbuf256(cpu, tbuf, true);
    loc_ctor_impl(cpu, cpu->r[0], tbuf);
    return true;
}

bool decomp_loc_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t flags   = cpu->r[1];
    mem_w32(self_va, VTABLE_CLOCALIZATION);
    loc_reset_impl(cpu, self_va);
    call_guest(cpu, 0x1009386Cu, self_va + 0x24Cu, 0, 0, 0); /* RPointerArrayBase::Close() */
    call_guest(cpu, 0x1009283Cu, self_va, flags, 0, 0);      /* CCoeStatic::~CCoeStatic() */
    return true;
}

bool decomp_loc_reset(Cpu *cpu) {
    loc_reset_impl(cpu, cpu->r[0]);
    return true;
}

bool decomp_ptrarray_reset_destroy(Cpu *cpu) {
    uint32_t arr = cpu->r[0];
    int32_t cnt = (int32_t)call_guest(cpu, 0x100937FCu, arr, 0, 0, 0);
    uint32_t entries = mem_r32(arr + 4u);
    mem_w32(arr, 0u);
    for (int32_t i = 0; i < cnt; i++) {
        uint32_t p = mem_r32(entries + (uint32_t)i * 4u);
        if (p) guest_free(p);
    }
    call_guest(cpu, 0x1009384Cu, arr, 0, 0, 0);
    return true;
}

static int32_t loc_load_string_l_impl(Cpu *cpu, uint32_t self_va, uint32_t res_id) {
    uint32_t entry = guest_alloc(12u);
    if (!entry) return 0;
    mem_w32(entry + 0u, 0u);
    mem_w32(entry + 4u, 0u);
    mem_w32(entry + 8u, res_id);

    uint32_t arr = self_va + 0x24Cu;
    uint32_t cmp = mem_r32(self_va + 0x25Cu);
    int32_t idx = (int32_t)call_guest(cpu, 0x1009388Cu, arr, entry, cmp, 0); /* FindIsq */
    if (idx != -1) {
        guest_free(entry);
        return idx;
    }

    uint32_t buf8 = call_guest(cpu, 0x100941FCu, self_va + 0x228u, res_id, 0, 0); /* AllocReadLC */
    call_guest(cpu, 0x1009420Cu, self_va + 0x240u, buf8, 0, 0);                  /* SetBuffer */
    uint32_t hbuf16 = call_guest(cpu, 0x1009421Cu, self_va + 0x240u, 0, 0, 0);   /* ReadHBufC16L */
    mem_w32(entry + 0u, hbuf16);
    call_guest(cpu, 0x1009329Cu, 0, 0, 0, 0);                                    /* PopAndDestroy (buf8) */
    call_guest(cpu, 0x1009389Cu, arr, entry, cmp, 0u);                           /* InsertIsq */
    return (int32_t)call_guest(cpu, 0x1009388Cu, arr, entry, cmp, 0);            /* FindIsq */
}

static uint32_t loc_format_impl(Cpu *cpu, uint32_t self_va, int32_t idx, uint32_t arg0_des, uint32_t arg1_des) {
    uint32_t slot  = call_guest(cpu, 0x1009380Cu, self_va + 0x24Cu, (uint32_t)idx, 0, 0);
    uint32_t entry = mem_r32(slot);
    uint32_t orig_hbuf = mem_r32(entry + 0u);
    uint32_t fmt_hbuf  = mem_r32(entry + 4u);

    if (arg0_des == 0 && arg1_des == 0) {
        if (!fmt_hbuf) {
            fmt_hbuf = call_guest(cpu, 0x100937CCu, orig_hbuf, 0, 0, 0); /* TDesC16::AllocL */
            mem_w32(entry + 4u, fmt_hbuf);
        }
        return fmt_hbuf;
    }

    int32_t orig_len = (int32_t)des_len(orig_hbuf);
    const uint16_t *orig_chars = GUEST_PTR(const uint16_t, des_data_addr(orig_hbuf));

    int32_t pos0 = -1, len0 = 0;
    int32_t pos1 = -1, len1 = 0;

    if (arg0_des != 0) {
        for (int32_t i = 0; i < orig_len; i++) {
            if (orig_chars[i] == '%') {
                if (i < orig_len - 1 && orig_chars[i + 1] == 'U') {
                    pos0 = i; len0 = 2; break;
                }
                if (i < orig_len - 2 && orig_chars[i + 1] == '0' && orig_chars[i + 2] == 'U') {
                    pos0 = i; len0 = 3; break;
                }
            }
        }
    }
    if (arg1_des != 0) {
        for (int32_t i = 0; i < orig_len; i++) {
            if (orig_chars[i] == '%' && i < orig_len - 2 &&
                orig_chars[i + 1] == '1' && orig_chars[i + 2] == 'U') {
                pos1 = i; len1 = 3; break;
            }
        }
    }

    if (pos0 == -1 && pos1 == -1) {
        if (!fmt_hbuf) {
            fmt_hbuf = call_guest(cpu, 0x100937CCu, orig_hbuf, 0, 0, 0);
            mem_w32(entry + 4u, fmt_hbuf);
        }
        return fmt_hbuf;
    }

    int32_t a0_len = arg0_des ? (int32_t)des_len(arg0_des) : 0;
    int32_t a1_len = arg1_des ? (int32_t)des_len(arg1_des) : 0;
    int32_t new_len = orig_len - len0 - len1 + a0_len + a1_len;

    if (!fmt_hbuf) {
        fmt_hbuf = call_guest(cpu, 0x1009342Cu, (uint32_t)new_len, 0, 0, 0); /* HBufC16::NewL */
        mem_w32(entry + 4u, fmt_hbuf);
    } else if (new_len > (int32_t)des_len(fmt_hbuf)) {
        fmt_hbuf = call_guest(cpu, 0x100938ACu, fmt_hbuf, (uint32_t)new_len, 0, 0); /* ReAllocL */
        mem_w32(entry + 4u, fmt_hbuf);
    }

    if (pos0 != -1) {
        uint16_t *dst = GUEST_PTR(uint16_t, fmt_hbuf + 4u);
        int32_t out = 0;
        if (pos0 > 0) {
            memcpy(dst + out, orig_chars, (size_t)pos0 * 2u);
            out += pos0;
        }
        if (a0_len > 0) {
            memcpy(dst + out, mem_ptr(des_data_addr(arg0_des)), (size_t)a0_len * 2u);
            out += a0_len;
        }
        if (pos1 != -1) {
            int32_t mid_start = pos0 + len0;
            int32_t mid_len   = pos1 - mid_start;
            if (mid_len > 0) {
                memcpy(dst + out, orig_chars + mid_start, (size_t)mid_len * 2u);
                out += mid_len;
            }
            if (a1_len > 0) {
                memcpy(dst + out, mem_ptr(des_data_addr(arg1_des)), (size_t)a1_len * 2u);
                out += a1_len;
            }
            int32_t tail_start = pos1 + len1;
            int32_t tail_len   = orig_len - tail_start;
            if (tail_len > 0) {
                memcpy(dst + out, orig_chars + tail_start, (size_t)tail_len * 2u);
                out += tail_len;
            }
        } else {
            int32_t tail_start = pos0 + len0;
            int32_t tail_len   = orig_len - tail_start;
            if (tail_len > 0) {
                memcpy(dst + out, orig_chars + tail_start, (size_t)tail_len * 2u);
                out += tail_len;
            }
        }
        mem_w32(fmt_hbuf, (mem_r32(fmt_hbuf) & 0xF0000000u) | ((uint32_t)out & DES_LEN_MASK));
    }
    return fmt_hbuf;
}

bool decomp_loc_load_string_l(Cpu *cpu) {
    cpu->r[0] = (uint32_t)loc_load_string_l_impl(cpu, cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_loc_get_string_l(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    int32_t idx = loc_load_string_l_impl(cpu, self_va, cpu->r[1]);
    uint32_t slot = call_guest(cpu, 0x1009380Cu, self_va + 0x24Cu, (uint32_t)idx, 0, 0);
    cpu->r[0] = mem_r32(mem_r32(slot));
    return true;
}

bool decomp_loc_format1_l(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t arg0    = cpu->r[2];
    int32_t idx = loc_load_string_l_impl(cpu, self_va, cpu->r[1]);
    cpu->r[0] = loc_format_impl(cpu, self_va, idx, arg0, 0u);
    return true;
}

bool decomp_loc_format2_l(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t arg0    = cpu->r[2];
    uint32_t arg1    = cpu->r[3];
    int32_t idx = loc_load_string_l_impl(cpu, self_va, cpu->r[1]);
    cpu->r[0] = loc_format_impl(cpu, self_va, idx, arg0, arg1);
    return true;
}

bool decomp_loc_format_impl_l(Cpu *cpu) {
    cpu->r[0] = loc_format_impl(cpu, cpu->r[0], (int32_t)cpu->r[1], cpu->r[2], cpu->r[3]);
    return true;
}

bool decomp_loc_set_language_l(Cpu *cpu) {
    loc_set_language_l_impl(cpu, cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

bool decomp_loc_list_languages_l(Cpu *cpu) {
    uint32_t self_va   = cpu->r[0];
    uint32_t rarray_va = cpu->r[1];
    uint32_t saved_sp  = cpu->r[13];
    cpu->r[13] -= 0xAC0u;
    uint32_t find_va   = cpu->r[13] + 0x870u;
    uint32_t parse_va  = cpu->r[13] + 0x650u;
    uint32_t pat_va    = cpu->r[13] + 0x448u;
    uint32_t p2_va     = cpu->r[13] + 0x228u;
    uint32_t tmp_va    = cpu->r[13] + 0x020u;
    uint32_t cdir_ptr  = cpu->r[13] + 0x00Cu;
    uint32_t val_va    = cpu->r[13] + 0x000u;

    uint32_t coe_env = call_guest(cpu, 0x1009250Cu, 0, 0, 0, 0);
    call_guest(cpu, 0x10093D7Cu, find_va, coe_env + 0x1Cu, 0, 0); /* TFindFile(RFs&) */
    mem_w32(cdir_ptr, 0u);
    call_guest(cpu, 0x10093C4Cu, parse_va, 0, 0, 0);              /* TParse() */
    call_guest(cpu, 0x10093C5Cu, parse_va, self_va + 0x1Cu, 0, 0);/* TParse::Set */

    /* Extract Name() + ".R??" and Path() */
    uint32_t saved_r[16];
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[0] = parse_va; cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, 0x10093E1Cu); /* TParseBase::Name -> TPtrC16 in r0,r1 */
    mem_w32(cpu->r[13] + 0x18u, cpu->r[0]);
    mem_w32(cpu->r[13] + 0x1Cu, cpu->r[1]);
    cpu->r[0] = parse_va; cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, 0x10093D8Cu); /* TParseBase::Path -> TPtrC16 in r0,r1 */
    mem_w32(cpu->r[13] + 0x10u, cpu->r[0]);
    mem_w32(cpu->r[13] + 0x14u, cpu->r[1]);
    memcpy(cpu->r, saved_r, sizeof(saved_r));

    call_guest(cpu, 0x100931ECu, pat_va, cpu->r[13] + 0x18u, 0x100u, 0);
    call_guest(cpu, 0x100931FCu, pat_va, 0x1009A1F0u, 0, 0); /* Append(L".R??") */
    call_guest(cpu, 0x10093D9Cu, find_va, pat_va, cpu->r[13] + 0x10u, cdir_ptr); /* FindWildByDir */

    uint32_t cdir = mem_r32(cdir_ptr);
    if (cdir) {
        int32_t cnt = (int32_t)call_guest(cpu, 0x10093DCCu, cdir, 0, 0, 0);
        for (int32_t i = 0; i < cnt; i++) {
            call_guest(cpu, 0x10093C4Cu, p2_va, 0, 0, 0);
            uint32_t ent = call_guest(cpu, 0x10093DACu, cdir, (uint32_t)i, 0, 0);
            uint32_t fn  = call_guest(cpu, 0x10093DBCu, find_va + 4u, 0, 0, 0);
            call_guest(cpu, 0x10093C5Cu, p2_va, ent + 0x1Cu, fn, 0);
            uint32_t full = call_guest(cpu, 0x10093DBCu, p2_va, 0, 0, 0);
            call_guest(cpu, 0x100931ECu, tmp_va, full, 0x100u, 0);
            uint32_t tlen = des_len(tmp_va);
            if (tlen >= 2) {
                const uint16_t *tc = GUEST_PTR(const uint16_t, des_data_addr(tmp_va));
                int32_t num = ((int32_t)tc[tlen - 2] - '0') * 10 + ((int32_t)tc[tlen - 1] - '0');
                mem_w32(val_va, (uint32_t)num);
                call_guest(cpu, 0x100938FCu, rarray_va, val_va, 0, 0); /* InsertIsqSigned */
            }
        }
        uint32_t vtbl = mem_r32(cdir);
        call_guest(cpu, mem_r32(vtbl + 8u), cdir, 3u, 0, 0);
    }
    cpu->r[13] = saved_sp;
    return true;
}

/* =========================================================================
 * 4. CReticle (0x1008E1C8..0x1008E938)
 * ========================================================================= */
static const TVector4 kReticleVerts[20] = {
    { -0x1000,  0x0800, 0, 0x1000 }, { -0x1000,  0x1000, 0, 0x1000 }, { -0x0800,  0x1000, 0, 0x1000 },
    {  0x1000,  0x0800, 0, 0x1000 }, {  0x1000,  0x1000, 0, 0x1000 }, {  0x0800,  0x1000, 0, 0x1000 },
    { -0x1000, -0x0800, 0, 0x1000 }, { -0x1000, -0x1000, 0, 0x1000 }, { -0x0800, -0x1000, 0, 0x1000 },
    {  0x1000, -0x0800, 0, 0x1000 }, {  0x1000, -0x1000, 0, 0x1000 }, {  0x0800, -0x1000, 0, 0x1000 },
    {  0x0000,  0x1000, 0, 0x1000 }, {  0x0000,  0x1800, 0, 0x1000 },
    {  0x0000, -0x1000, 0, 0x1000 }, {  0x0000, -0x1800, 0, 0x1000 },
    { -0x1000,  0x0000, 0, 0x1000 }, { -0x1800,  0x0000, 0, 0x1000 },
    {  0x1000,  0x0000, 0, 0x1000 }, {  0x1800,  0x0000, 0, 0x1000 },
};

static const uint32_t kReticleIndices[24] = {
    0, 1,  1, 2,  3, 4,  4, 5,  6, 7,  7, 8,
    9, 10, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19
};

bool decomp_reticle_ctor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    CReticle *r = GUEST_PTR(CReticle, self_va);
    r->vtable = VTABLE_CRETICLE;
    r->iPos.x = 0; r->iPos.y = 0; r->iPos.z = 0; r->iPos.w = FX_ONE;
    r->iRot.x = 0; r->iRot.y = 0; r->iRot.z = 0; r->iRot.w = FX_ONE;
    memcpy(r->iVerts,   kReticleVerts,   sizeof(kReticleVerts));
    memcpy(r->iIndices, kReticleIndices, sizeof(kReticleIndices));
    cpu->r[0] = self_va;
    return true;
}

bool decomp_reticle_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    GUEST_PTR(CReticle, self_va)->vtable = VTABLE_CRETICLE;
    if (cpu->r[1] & 1u) guest_free(self_va);
    cpu->r[0] = self_va;
    return true;
}

bool decomp_reticle_draw(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t rend_va = cpu->r[1];
    CReticle    *r    = GUEST_PTR(CReticle, self_va);
    CRenderer3D *rend = GUEST_PTR(CRenderer3D, rend_va);

    rend->iOverrideColor    = 0x0F00u;
    rend->iUseOverrideColor = 1;
    rend->iFogEnabled       = 0;

    TMatrix4x4 rx, ry, rz, t1, m;
    mat4_set_rotate_x(&rx, r->iRot.x);
    mat4_set_rotate_y(&ry, r->iRot.y);
    mat4_set_rotate_z(&rz, r->iRot.z);
    mat4_mul(&t1, &rz, &rx);
    mat4_mul(&m,  &t1, &ry);
    m.m[0][3] = r->iPos.x;
    m.m[1][3] = r->iPos.y;
    m.m[2][3] = r->iPos.z;
    rend->iModelMatrix = m;

    /* Call CRenderer3D::DrawMesh (0x10030620) in line mode (0x21) */
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[13] -= 12u;
    mem_w32(cpu->r[13] + 0u, self_va + 0x164u);
    mem_w32(cpu->r[13] + 4u, 24u);
    mem_w32(cpu->r[13] + 8u, 0u);
    cpu->r[0] = rend_va;
    cpu->r[1] = 0x21u;
    cpu->r[2] = self_va + 0x24u;
    cpu->r[3] = 20u;
    cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, 0x10030620u);
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;

    rend->iFogEnabled = 1;
    return true;
}

bool decomp_reticle_update(Cpu *cpu) {
    CReticle *r = GUEST_PTR(CReticle, cpu->r[0]);
    r->iRot.z = (r->iRot.z + 0x80) & 0xFFF;
    return true;
}

bool decomp_reticle_noop(Cpu *cpu) { (void)cpu; return true; }

/* =========================================================================
 * 5. CVectorFont (0x1008E93C..0x1008EC4C) & Duplicate ADPCM (0x1008EC50)
 * ========================================================================= */
bool decomp_vecfont_construct_l(Cpu *cpu) {
    CVectorFont *vf = GUEST_PTR(CVectorFont, cpu->r[0]);
    vf->iGlyphStrokes = guest_alloc_zero(256u * 4u);
    vf->iStrokeLens   = guest_alloc_zero(256u * 4u);
    vf->iNumStrokes   = guest_alloc_zero(256u * 4u);

    int32_t pt_idx = 0;
    for (int i = 0; i < 24; i++) {
        uint32_t ch = (uint32_t)kVectorGlyphMeta[i].ch;
        int32_t ns  = kVectorGlyphMeta[i].num_strokes;
        mem_w32(vf->iNumStrokes + ch * 4u, (uint32_t)ns);

        uint32_t strokes_arr = guest_alloc((uint32_t)ns * 4u);
        uint32_t lens_arr    = guest_alloc((uint32_t)ns * 4u);
        mem_w32(vf->iGlyphStrokes + ch * 4u, strokes_arr);
        mem_w32(vf->iStrokeLens   + ch * 4u, lens_arr);

        for (int32_t s = 0; s < ns; s++) {
            int32_t npts = kVectorGlyphMeta[i].stroke_len[s];
            mem_w32(lens_arr + (uint32_t)s * 4u, (uint32_t)npts);

            /* C++ array-new with 4-byte element count cookie */
            uint32_t raw = guest_alloc((uint32_t)npts * 16u + 4u);
            mem_w32(raw, (uint32_t)npts);
            uint32_t vec_va = raw + 4u;
            mem_w32(strokes_arr + (uint32_t)s * 4u, vec_va);

            TVector4 *pts = GUEST_PTR(TVector4, vec_va);
            for (int32_t p = 0; p < npts; p++) {
                pts[p].x = (int32_t)(kVectorGlyphPts[pt_idx][0] * 4096.0f);
                pts[p].y = (int32_t)(kVectorGlyphPts[pt_idx][1] * 4096.0f);
                pts[p].z = 0;
                pts[p].w = FX_ONE;
                pt_idx++;
            }
        }
    }
    return true;
}

bool decomp_vecfont_dtor(Cpu *cpu) {
    uint32_t self_va = cpu->r[0];
    uint32_t flags   = cpu->r[1];
    CVectorFont *vf  = GUEST_PTR(CVectorFont, self_va);
    vf->vtable = VTABLE_CVECTORFONT;

    for (uint32_t ch = 0; ch < 256u; ch++) {
        int32_t ns = (int32_t)mem_r32(vf->iNumStrokes + ch * 4u);
        uint32_t strokes_arr = mem_r32(vf->iGlyphStrokes + ch * 4u);
        uint32_t lens_arr    = mem_r32(vf->iStrokeLens   + ch * 4u);
        for (int32_t s = 0; s < ns; s++) {
            uint32_t vec_va = mem_r32(strokes_arr + (uint32_t)s * 4u);
            if (vec_va) guest_free(vec_va - 4u);
        }
        if (strokes_arr) guest_free(strokes_arr);
        if (lens_arr)    guest_free(lens_arr);
    }
    if (vf->iGlyphStrokes) guest_free(vf->iGlyphStrokes);
    if (vf->iStrokeLens)   guest_free(vf->iStrokeLens);
    if (vf->iNumStrokes)   guest_free(vf->iNumStrokes);
    vf->iGlyphStrokes = 0;
    vf->iStrokeLens   = 0;
    vf->iNumStrokes   = 0;
    if (flags & 1u) guest_free(self_va);
    cpu->r[0] = self_va;
    return true;
}

bool decomp_adpcm_decode_dup(Cpu *cpu) {
    adpcm_decode(mem_ptr(cpu->r[0]),
                 GUEST_PTR(int16_t, cpu->r[1]),
                 (int32_t)cpu->r[2],
                 GUEST_PTR(TAdpcmState, cpu->r[3]),
                 mem_r8(cpu->r[13]) != 0);
    return true;
}
