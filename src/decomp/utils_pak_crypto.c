#include "utils_pak_crypto.h"
#include "math3d.h"
#include "camera3d.h"
#include "../runtime/mem.h"
#include "../runtime/hle.h"
#include "../runtime/symbian.h"
#include "../runtime/s60_assets.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

/* =========================================================================
 * 1. Standard RFC-1321 MD5 (0x1004A780, 0x1004B244..0x1004B4A0)
 * ========================================================================= */
static inline uint32_t rotl32(uint32_t x, int n) {
    return (x << n) | (x >> (32 - n));
}

void md5_init(TMd5Context *ctx) {
    ctx->state[0] = 0x67452301u;
    ctx->state[1] = 0xEFCDAB89u;
    ctx->state[2] = 0x98BADCFEu;
    ctx->state[3] = 0x10325476u;
    ctx->count[0] = 0;
    ctx->count[1] = 0;
}

void md5_transform(uint32_t state[4], const uint8_t block[64]) {
    uint32_t x[16];
    for (int i = 0; i < 16; i++) {
        x[i] = (uint32_t)block[i * 4 + 0]
             | ((uint32_t)block[i * 4 + 1] << 8)
             | ((uint32_t)block[i * 4 + 2] << 16)
             | ((uint32_t)block[i * 4 + 3] << 24);
    }

    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];

    #define F(u,v,w) (((u) & (v)) | ((~(u)) & (w)))
    #define G(u,v,w) (((u) & (w)) | ((v) & (~(w))))
    #define H(u,v,w) ((u) ^ (v) ^ (w))
    #define I(u,v,w) ((v) ^ ((u) | (~(w))))
    #define STEP(fn, a_, b_, c_, d_, xk, s, ac) \
        do { (a_) += fn((b_), (c_), (d_)) + (xk) + (uint32_t)(ac); \
             (a_) = rotl32((a_), (s)) + (b_); } while (0)

    /* Round 1 */
    STEP(F, a, b, c, d, x[ 0],  7, 0xd76aa478u);
    STEP(F, d, a, b, c, x[ 1], 12, 0xe8c7b756u);
    STEP(F, c, d, a, b, x[ 2], 17, 0x242070dbu);
    STEP(F, b, c, d, a, x[ 3], 22, 0xc1bdceeeu);
    STEP(F, a, b, c, d, x[ 4],  7, 0xf57c0fafu);
    STEP(F, d, a, b, c, x[ 5], 12, 0x4787c62au);
    STEP(F, c, d, a, b, x[ 6], 17, 0xa8304613u);
    STEP(F, b, c, d, a, x[ 7], 22, 0xfd469501u);
    STEP(F, a, b, c, d, x[ 8],  7, 0x698098d8u);
    STEP(F, d, a, b, c, x[ 9], 12, 0x8b44f7afu);
    STEP(F, c, d, a, b, x[10], 17, 0xffff5bb1u);
    STEP(F, b, c, d, a, x[11], 22, 0x895cd7beu);
    STEP(F, a, b, c, d, x[12],  7, 0x6b901122u);
    STEP(F, d, a, b, c, x[13], 12, 0xfd987193u);
    STEP(F, c, d, a, b, x[14], 17, 0xa679438eu);
    STEP(F, b, c, d, a, x[15], 22, 0x49b40821u);

    /* Round 2 */
    STEP(G, a, b, c, d, x[ 1],  5, 0xf61e2562u);
    STEP(G, d, a, b, c, x[ 6],  9, 0xc040b340u);
    STEP(G, c, d, a, b, x[11], 14, 0x265e5a51u);
    STEP(G, b, c, d, a, x[ 0], 20, 0xe9b6c7aau);
    STEP(G, a, b, c, d, x[ 5],  5, 0xd62f105du);
    STEP(G, d, a, b, c, x[10],  9, 0x02441453u);
    STEP(G, c, d, a, b, x[15], 14, 0xd8a1e681u);
    STEP(G, b, c, d, a, x[ 4], 20, 0xe7d3fbc8u);
    STEP(G, a, b, c, d, x[ 9],  5, 0x21e1cde6u);
    STEP(G, d, a, b, c, x[14],  9, 0xc33707d6u);
    STEP(G, c, d, a, b, x[ 3], 14, 0xf4d50d87u);
    STEP(G, b, c, d, a, x[ 8], 20, 0x455a14edu);
    STEP(G, a, b, c, d, x[13],  5, 0xa9e3e905u);
    STEP(G, d, a, b, c, x[ 2],  9, 0xfcefa3f8u);
    STEP(G, c, d, a, b, x[ 7], 14, 0x676f02d9u);
    STEP(G, b, c, d, a, x[12], 20, 0x8d2a4c8au);

    /* Round 3 */
    STEP(H, a, b, c, d, x[ 5],  4, 0xfffa3942u);
    STEP(H, d, a, b, c, x[ 8], 11, 0x8771f681u);
    STEP(H, c, d, a, b, x[11], 16, 0x6d9d6122u);
    STEP(H, b, c, d, a, x[14], 23, 0xfde5380cu);
    STEP(H, a, b, c, d, x[ 1],  4, 0xa4beea44u);
    STEP(H, d, a, b, c, x[ 4], 11, 0x4bdecfa9u);
    STEP(H, c, d, a, b, x[ 7], 16, 0xf6bb4b60u);
    STEP(H, b, c, d, a, x[10], 23, 0xbebfbc70u);
    STEP(H, a, b, c, d, x[13],  4, 0x289b7ec6u);
    STEP(H, d, a, b, c, x[ 0], 11, 0xeaa127fau);
    STEP(H, c, d, a, b, x[ 3], 16, 0xd4ef3085u);
    STEP(H, b, c, d, a, x[ 6], 23, 0x04881d05u);
    STEP(H, a, b, c, d, x[ 9],  4, 0xd9d4d039u);
    STEP(H, d, a, b, c, x[12], 11, 0xe6db99e5u);
    STEP(H, c, d, a, b, x[15], 16, 0x1fa27cf8u);
    STEP(H, b, c, d, a, x[ 2], 23, 0xc4ac5665u);

    /* Round 4 */
    STEP(I, a, b, c, d, x[ 0],  6, 0xf4292244u);
    STEP(I, d, a, b, c, x[ 7], 10, 0x432aff97u);
    STEP(I, c, d, a, b, x[14], 15, 0xab9423a7u);
    STEP(I, b, c, d, a, x[ 5], 21, 0xfc93a039u);
    STEP(I, a, b, c, d, x[12],  6, 0x655b59c3u);
    STEP(I, d, a, b, c, x[ 3], 10, 0x8f0ccc92u);
    STEP(I, c, d, a, b, x[10], 15, 0xffeff47du);
    STEP(I, b, c, d, a, x[ 1], 21, 0x85845dd1u);
    STEP(I, a, b, c, d, x[ 8],  6, 0x6fa87e4fu);
    STEP(I, d, a, b, c, x[15], 10, 0xfe2ce6e0u);
    STEP(I, c, d, a, b, x[ 6], 15, 0xa3014314u);
    STEP(I, b, c, d, a, x[13], 21, 0x4e0811a1u);
    STEP(I, a, b, c, d, x[ 4],  6, 0xf7537e82u);
    STEP(I, d, a, b, c, x[11], 10, 0xbd3af235u);
    STEP(I, c, d, a, b, x[ 2], 15, 0x2ad7d2bbu);
    STEP(I, b, c, d, a, x[ 9], 21, 0xeb86d391u);

    #undef STEP
    #undef F
    #undef G
    #undef H
    #undef I

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

void md5_update(TMd5Context *ctx, const uint8_t *input, uint32_t len) {
    uint32_t prev_lo = ctx->count[0];
    ctx->count[0] = prev_lo + (len << 3);
    if (ctx->count[0] < prev_lo) ctx->count[1]++;
    ctx->count[1] += (len >> 29);

    uint32_t idx = (prev_lo >> 3) & 0x3Fu;
    if (idx != 0) {
        uint32_t space = 64u - idx;
        if (len < space) {
            if (len && input) memcpy(ctx->buffer + idx, input, len);
            return;
        }
        if (input) memcpy(ctx->buffer + idx, input, space);
        md5_transform(ctx->state, ctx->buffer);
        input += space;
        len   -= space;
    }

    while (len >= 64u) {
        memcpy(ctx->buffer, input, 64u);
        md5_transform(ctx->state, ctx->buffer);
        input += 64u;
        len   -= 64u;
    }
    if (len && input) {
        memcpy(ctx->buffer, input, len);
    }
}

void md5_final(uint8_t digest[16], TMd5Context *ctx) {
    uint32_t idx = (ctx->count[0] >> 3) & 0x3Fu;
    ctx->buffer[idx] = 0x80u;
    uint32_t rem = 63u - idx;
    if (rem < 8u) {
        memset(ctx->buffer + idx + 1u, 0, rem);
        md5_transform(ctx->state, ctx->buffer);
        memset(ctx->buffer, 0, 56u);
    } else {
        memset(ctx->buffer + idx + 1u, 0, rem - 8u);
    }
    memcpy(ctx->buffer + 56u, &ctx->count[0], 4u);
    memcpy(ctx->buffer + 60u, &ctx->count[1], 4u);
    md5_transform(ctx->state, ctx->buffer);
    memcpy(digest, ctx->state, 16u);
    ctx->state[0] = 0; /* Matches 0x1004B490 Mem::FillZ(ctx, 4) */
}

/* =========================================================================
 * 2. Marsaglia Save-File Stream Cipher PRNG (0x1004B5C0, 0x1004B628)
 * ========================================================================= */
void save_prng_seed(uint32_t eng_addr, uint32_t s1, uint32_t s2, uint32_t s3) {
    uint32_t a = (s1 << 1) | 1u;
    mem_w32(eng_addr + 0x18190u, (3u * a) * a);
    mem_w32(eng_addr + 0x18194u, (s2 << 1) | 1u);
    mem_w32(eng_addr + 0x18198u, s3);
}

uint32_t save_prng_next(uint32_t eng_addr) {
    uint32_t a = mem_r32(eng_addr + 0x18190u);
    uint32_t b = mem_r32(eng_addr + 0x18194u);
    uint32_t prod = a * b;
    mem_w32(eng_addr + 0x18190u, b);
    mem_w32(eng_addr + 0x18194u, prod);

    uint32_t z = mem_r32(eng_addr + 0x18198u);
    z = 30903u * (z & 0xFFFFu) + (z >> 16);
    mem_w32(eng_addr + 0x18198u, z);
    return prod + (z & 0xFFFFu);
}

/* =========================================================================
 * 3. CLinkNode & CLinkedList (0x1004A050..0x1004A2EC)
 * ========================================================================= */
static uint32_t linknode_ctor(uint32_t node_addr, uint32_t list_addr, uint32_t data) {
    CLinkNode *n = GUEST_PTR(CLinkNode, node_addr);
    CLinkedList *l = GUEST_PTR(CLinkedList, list_addr);
    n->vtable = VTABLE_CLINKNODE;
    n->iList  = list_addr;
    n->iData  = data;
    if (l->iHead != 0) {
        GUEST_PTR(CLinkNode, l->iHead)->iPrev = node_addr;
    } else {
        l->iTail = node_addr;
    }
    n->iNext = l->iHead;
    n->iPrev = 0;
    l->iHead = node_addr;
    return node_addr;
}

static void linknode_dtor(uint32_t node_addr, uint32_t delete_flag) {
    CLinkNode *n = GUEST_PTR(CLinkNode, node_addr);
    n->vtable = VTABLE_CLINKNODE;
    if (n->iPrev) GUEST_PTR(CLinkNode, n->iPrev)->iNext = n->iNext;
    if (n->iNext) GUEST_PTR(CLinkNode, n->iNext)->iPrev = n->iPrev;
    CLinkedList *l = GUEST_PTR(CLinkedList, n->iList);
    if (l->iHead == node_addr) l->iHead = n->iNext;
    if (l->iTail == node_addr) l->iTail = n->iPrev;
    if (delete_flag & 1u) guest_free(node_addr);
}

void linkedlist_init(uint32_t list_addr) {
    CLinkedList *l = GUEST_PTR(CLinkedList, list_addr);
    l->vtable = VTABLE_CLINKEDLIST;
    l->iHead  = 0;
    l->iTail  = 0;
}

uint32_t linkedlist_push_front(uint32_t list_addr, uint32_t data) {
    uint32_t node = guest_alloc_zero(sizeof(CLinkNode));
    return linknode_ctor(node, list_addr, data);
}

uint32_t linkedlist_peek_tail(uint32_t list_addr) {
    uint32_t tail = GUEST_PTR(CLinkedList, list_addr)->iTail;
    return tail ? GUEST_PTR(CLinkNode, tail)->iData : 0u;
}

void linkedlist_pop_tail(uint32_t list_addr) {
    uint32_t tail = GUEST_PTR(CLinkedList, list_addr)->iTail;
    if (tail) linknode_dtor(tail, 3);
}

void linkedlist_clear(uint32_t list_addr) {
    CLinkedList *l = GUEST_PTR(CLinkedList, list_addr);
    while (l->iHead != 0) {
        linknode_dtor(l->iHead, 3);
    }
    l->iHead = 0;
    l->iTail = 0;
}

/* =========================================================================
 * 4. CAnimMeshData, CAnimMeshInstance & CMeshManager (0x10000004..0x10000BF4)
 * ========================================================================= */
static uint32_t alloc_vec4_array(int32_t count) {
    uint32_t raw = guest_alloc((uint32_t)count * sizeof(TVector4) + 4u);
    mem_w32(raw, (uint32_t)count);
    uint32_t arr = raw + 4u;
    TVector4 *v = GUEST_PTR(TVector4, arr);
    for (int32_t i = 0; i < count; i++) {
        v[i].x = 0; v[i].y = 0; v[i].z = 0; v[i].w = FX_ONE;
    }
    return arr;
}

static uint32_t alloc_i32_array(int32_t count) {
    uint32_t raw = guest_alloc_zero((uint32_t)count * 4u + 4u);
    mem_w32(raw, (uint32_t)count);
    return raw + 4u;
}

static void animmesh_compute_bounds(CAnimMeshData *m) {
    TVector4 *max_b = GUEST_PTR(TVector4, m->iMaxBounds);
    TVector4 *min_b = GUEST_PTR(TVector4, m->iMinBounds);
    TFixed   *rad2  = GUEST_PTR(TFixed, m->iRadiusSq);

    for (int32_t f = 0; f < m->iNumFrames; f++) {
        const TVector4 *verts = GUEST_PTR(const TVector4, mem_r32(m->iFrameVerts + (uint32_t)f * 4u));
        for (int32_t v = 0; v < m->iNumVerts; v++) {
            if (v == 0) {
                max_b[f] = verts[0];
                min_b[f] = verts[0];
            } else {
                if (verts[v].x > max_b[f].x) max_b[f].x = verts[v].x;
                if (verts[v].y > max_b[f].y) max_b[f].y = verts[v].y;
                if (verts[v].z > max_b[f].z) max_b[f].z = verts[v].z;
                if (verts[v].x < min_b[f].x) min_b[f].x = verts[v].x;
                if (verts[v].y < min_b[f].y) min_b[f].y = verts[v].y;
                if (verts[v].z < min_b[f].z) min_b[f].z = verts[v].z;
            }
        }
        TVector4 vmin = min_b[f]; vmin.y = 0;
        TVector4 vmax = max_b[f]; vmax.y = 0;
        TFixed dmin = vec3_dot(&vmin, &vmin);
        TFixed dmax = vec3_dot(&vmax, &vmax);
        rad2[f] = (dmin > dmax) ? dmin : dmax;
    }
}

static bool animmesh_load_bytes(CAnimMeshData *m, const uint8_t *src) {
    if (!src) return false;
    uint32_t magic;
    memcpy(&magic, src, 4); src += 4;
    (void)magic;
    memcpy(&m->iNumFrames, src, 4); src += 4;

    m->iFrameVerts = guest_alloc_zero((uint32_t)m->iNumFrames * 4u);
    m->iMaxBounds  = alloc_vec4_array(m->iNumFrames);
    m->iMinBounds  = alloc_vec4_array(m->iNumFrames);
    m->iRadiusSq   = alloc_i32_array(m->iNumFrames);

    memcpy(&m->iNumVerts, src, 4); src += 4;
    for (int32_t f = 0; f < m->iNumFrames; f++) {
        uint32_t vbuf = alloc_vec4_array(m->iNumVerts);
        mem_w32(m->iFrameVerts + (uint32_t)f * 4u, vbuf);
        TVector4 *dst = GUEST_PTR(TVector4, vbuf);
        for (int32_t v = 0; v < m->iNumVerts; v++) {
            float fx, fy, fz;
            memcpy(&fx, src + 0, 4);
            memcpy(&fy, src + 4, 4);
            memcpy(&fz, src + 8, 4);
            src += 12;
            dst[v].x = (int32_t)(fx * 4096.0f);
            dst[v].y = (int32_t)(fy * 4096.0f);
            dst[v].z = (int32_t)(fz * 4096.0f);
            dst[v].w = FX_ONE;
        }
    }

    int32_t num_tris = 0;
    memcpy(&num_tris, src, 4); src += 4;
    m->iNumIndices = num_tris * 3;
    m->iIndices    = guest_alloc((uint32_t)m->iNumIndices * 4u);
    memcpy(mem_ptr(m->iIndices), src, (size_t)m->iNumIndices * 4u);

    animmesh_compute_bounds(m);
    m->iOverrideColor = -1;
    return true;
}

static void animmesh_dtor(uint32_t addr, uint32_t delete_flag) {
    CAnimMeshData *m = GUEST_PTR(CAnimMeshData, addr);
    m->vtable = VTABLE_CANIMMESH_DATA;
    if (m->iFrameVerts) {
        for (int32_t f = 0; f < m->iNumFrames; f++) {
            uint32_t v = mem_r32(m->iFrameVerts + (uint32_t)f * 4u);
            if (v) {
                guest_free(v - 4u);
                mem_w32(m->iFrameVerts + (uint32_t)f * 4u, 0);
            }
        }
        guest_free(m->iFrameVerts);
    }
    if (m->iMaxBounds) { guest_free(m->iMaxBounds - 4u); m->iMaxBounds = 0; }
    if (m->iMinBounds) { guest_free(m->iMinBounds - 4u); m->iMinBounds = 0; }
    if (m->iRadiusSq)  { guest_free(m->iRadiusSq  - 4u); m->iRadiusSq  = 0; }
    if (m->iIndices)   { guest_free(m->iIndices);        m->iIndices   = 0; }
    if (delete_flag & 1u) guest_free(addr);
}

void animmesh_inst_init(CAnimMeshInstance *inst) {
    inst->vtable      = VTABLE_CANIMMESH_INST;
    inst->iMesh       = 0;
    inst->iCurFrame   = 0;
    inst->iFlags      = 0;
    inst->iVertsPtr   = 0;
    inst->iNumVerts   = 0;
    inst->iIndicesPtr = 0;
    inst->iNumIndices = 0;
}

void animmesh_inst_set_mesh(CAnimMeshInstance *inst, uint32_t mesh_addr) {
    CAnimMeshData *m = GUEST_PTR(CAnimMeshData, mesh_addr);
    inst->iMesh       = mesh_addr;
    inst->iCurFrame   = 0;
    inst->iFlags      = 0;
    inst->iVertsPtr   = mem_r32(m->iFrameVerts);
    inst->iNumVerts   = m->iNumVerts;
    inst->iIndicesPtr = m->iIndices;
    inst->iNumIndices = m->iNumIndices;
}

void animmesh_inst_advance(CAnimMeshInstance *inst) {
    inst->iCurFrame++;
    if (!inst->iMesh) return;
    CAnimMeshData *m = GUEST_PTR(CAnimMeshData, inst->iMesh);
    if (inst->iCurFrame >= m->iNumFrames) inst->iCurFrame = 0;
    inst->iVertsPtr = mem_r32(m->iFrameVerts + (uint32_t)inst->iCurFrame * 4u);
    inst->iNumVerts = m->iNumVerts;
}

uint32_t meshmgr_find_by_id(uint32_t mgr_addr, int32_t id) {
    uint32_t node = GUEST_PTR(CLinkedList, mgr_addr)->iHead;
    while (node != 0) {
        CLinkNode *n = GUEST_PTR(CLinkNode, node);
        if (n->iData != 0 && (int32_t)mem_r32(n->iData + 4u) == id) {
            return mem_r32(n->iData + 8u);
        }
        node = n->iNext;
    }
    return 0u;
}

/* =========================================================================
 * 5. CIniParser (0x1006EA8C..0x1006F018)
 * ========================================================================= */
static void rarray_reset_local(uint32_t arr) {
    uint32_t buf = mem_r32(arr + 4u);
    if (buf) guest_free(buf);
    mem_w32(arr + 0u, 0);
    mem_w32(arr + 4u, 0);
    mem_w32(arr + 16u, 0);
}

static void rarray_append_ptrc8(uint32_t arr, uint32_t ptr, uint32_t len) {
    uint32_t count = mem_r32(arr + 0u);
    uint32_t alloc = mem_r32(arr + 16u);
    if (count + 1u > alloc) {
        uint32_t gran = mem_r32(arr + 20u);
        if (gran == 0) gran = 8u;
        uint32_t new_alloc = alloc ? alloc * 2u : gran;
        if (new_alloc < count + 1u) new_alloc = count + 1u + gran;
        uint32_t old_buf = mem_r32(arr + 4u);
        uint32_t new_buf = guest_realloc(old_buf, new_alloc * 8u);
        mem_w32(arr + 4u, new_buf);
        mem_w32(arr + 16u, new_alloc);
    }
    uint32_t base = mem_r32(arr + 4u) + count * 8u;
    mem_w32(base + 0u, (DES_PTRC << 28) | (len & DES_LEN_MASK));
    mem_w32(base + 4u, ptr);
    mem_w32(arr + 0u, count + 1u);
}

static void ini_close(Cpu *cpu, uint32_t ini_addr) {
    uint32_t buf = mem_r32(ini_addr + 0x0Cu);
    if (buf) {
        guest_free(buf);
        mem_w32(ini_addr + 0x0Cu, 0);
        rarray_reset_local(ini_addr + 0x1Cu);
        rarray_reset_local(ini_addr + 0x34u);
    }
    guest_call(cpu, 0x10093D1Cu, ini_addr, 0, 0, 0); /* RFsBase::Close() */
}

static int32_t ini_parse(uint32_t ini_addr) {
    uint32_t base_ptr = des_data_addr(ini_addr + 0x10u);
    uint32_t total    = des_len(ini_addr + 0x10u);
    const uint8_t *s  = mem_ptr(base_ptr);
    uint32_t pos = 0;
    int32_t count = 0;

    while (pos < total) {
        while (pos < total && isspace(s[pos])) pos++;
        if (pos >= total) break;
        if (s[pos] == ';') {
            while (pos < total && s[pos] != '\n') pos++;
            continue;
        }
        uint32_t ks = pos;
        while (pos < total && s[pos] != '=' && !isspace(s[pos])) pos++;
        uint32_t ke = pos;
        while (pos < total && isspace(s[pos])) pos++;
        if (pos < total && s[pos] == '=') {
            pos++;
            while (pos < total && isspace(s[pos])) pos++;
        }
        uint32_t vs = pos, ve = pos;
        if (pos < total && s[pos] == '"') {
            pos++;
            vs = pos;
            while (pos < total && s[pos] != '"') pos++;
            ve = pos;
            if (pos < total && s[pos] == '"') pos++;
        } else {
            while (pos < total && isspace(s[pos])) pos++;
            vs = pos;
            while (pos < total && !isspace(s[pos])) pos++;
            ve = pos;
        }
        rarray_append_ptrc8(ini_addr + 0x1Cu, base_ptr + ks, ke - ks);
        rarray_append_ptrc8(ini_addr + 0x34u, base_ptr + vs, ve - vs);
        count++;
    }
    return count;
}

static int32_t ini_find_key(uint32_t ini_addr, uint32_t key_des) {
    uint32_t klen = des_len(key_des);
    const uint8_t *kbuf = mem_ptr(des_data_addr(key_des));
    uint32_t cnt = mem_r32(ini_addr + 0x1Cu);
    uint32_t entries = mem_r32(ini_addr + 0x20u);
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t elen = mem_r32(entries + i * 8u) & DES_LEN_MASK;
        uint32_t eptr = mem_r32(entries + i * 8u + 4u);
        if (elen == klen && memcmp(mem_ptr(eptr), kbuf, klen) == 0) {
            return (int32_t)i;
        }
    }
    return -1;
}

/* =========================================================================
 * 6. ARM ABI Bridge Wrappers
 * ========================================================================= */
/* --- CAnimMeshData --- */
bool decomp_animmesh_ctor(Cpu *cpu) {
    CAnimMeshData *m = GUEST_PTR(CAnimMeshData, cpu->r[0]);
    memset(m, 0, sizeof(*m));
    m->vtable         = VTABLE_CANIMMESH_DATA;
    m->iOverrideColor = -1;
    return true;
}

bool decomp_animmesh_dtor(Cpu *cpu) {
    animmesh_dtor(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_animmesh_load(Cpu *cpu) {
    uint32_t ptr = 0, len = 0;
    uint32_t w0 = cpu->r[1], w1 = cpu->r[2], w2 = cpu->r[3];
    uint32_t type = w0 >> 28;
    len = w0 & DES_LEN_MASK;
    if (type == DES_PTRC)          ptr = w1;
    else if (type == DES_PTR)      ptr = w2;
    else if (type == DES_BUFC_PTR) ptr = w2 + 4u;
    else                           ptr = w2;
    (void)len;
    cpu->r[0] = (ptr && animmesh_load_bytes(GUEST_PTR(CAnimMeshData, cpu->r[0]), mem_ptr(ptr))) ? 1u : 0u;
    return true;
}

bool decomp_animmesh_compute_bounds(Cpu *cpu) {
    animmesh_compute_bounds(GUEST_PTR(CAnimMeshData, cpu->r[0]));
    return true;
}

bool decomp_animmesh_floor_y(Cpu *cpu) {
    CAnimMeshData *m = GUEST_PTR(CAnimMeshData, cpu->r[0]);
    const TVector4 *v0 = GUEST_PTR(const TVector4, mem_r32(m->iFrameVerts));
    int32_t min_y = v0[0].y;
    for (int32_t f = 0; f < m->iNumFrames; f++) {
        const TVector4 *verts = GUEST_PTR(const TVector4, mem_r32(m->iFrameVerts + (uint32_t)f * 4u));
        for (int32_t v = 0; v < m->iNumVerts; v++) {
            if (verts[v].y < min_y) min_y = verts[v].y;
        }
    }
    for (int32_t f = 0; f < m->iNumFrames; f++) {
        TVector4 *verts = GUEST_PTR(TVector4, mem_r32(m->iFrameVerts + (uint32_t)f * 4u));
        for (int32_t v = 0; v < m->iNumVerts; v++) {
            verts[v].y -= min_y;
        }
    }
    animmesh_compute_bounds(m);
    return true;
}

bool decomp_animmesh_center_xz(Cpu *cpu) {
    CAnimMeshData *m = GUEST_PTR(CAnimMeshData, cpu->r[0]);
    const TVector4 *f0 = GUEST_PTR(const TVector4, mem_r32(m->iFrameVerts));
    int32_t sum_x = 0, sum_z = 0;
    for (int32_t v = 0; v < m->iNumVerts; v++) {
        sum_x += f0[v].x;
        sum_z += f0[v].z;
    }
    int32_t avg_x = sum_x / m->iNumVerts;
    int32_t avg_z = sum_z / m->iNumVerts;
    for (int32_t f = 0; f < m->iNumFrames; f++) {
        TVector4 *verts = GUEST_PTR(TVector4, mem_r32(m->iFrameVerts + (uint32_t)f * 4u));
        for (int32_t v = 0; v < m->iNumVerts; v++) {
            verts[v].x -= avg_x;
            verts[v].z -= avg_z;
        }
    }
    animmesh_compute_bounds(m);
    return true;
}

/* --- CAnimMeshInstance & CMeshManager --- */
bool decomp_animmesh_inst_ctor(Cpu *cpu) {
    animmesh_inst_init(GUEST_PTR(CAnimMeshInstance, cpu->r[0]));
    return true;
}

bool decomp_animmesh_inst_ctor_mesh(Cpu *cpu) {
    CAnimMeshInstance *inst = GUEST_PTR(CAnimMeshInstance, cpu->r[0]);
    inst->vtable = VTABLE_CANIMMESH_INST;
    inst->iFlags = 0;
    animmesh_inst_set_mesh(inst, cpu->r[1]);
    return true;
}

bool decomp_animmesh_inst_set_mesh(Cpu *cpu) {
    animmesh_inst_set_mesh(GUEST_PTR(CAnimMeshInstance, cpu->r[0]), cpu->r[1]);
    return true;
}

bool decomp_animmesh_inst_dtor(Cpu *cpu) {
    GUEST_PTR(CAnimMeshInstance, cpu->r[0])->vtable = VTABLE_CANIMMESH_INST;
    if (cpu->r[1] & 1u) guest_free(cpu->r[0]);
    return true;
}

static void call_draw_mesh_30620(Cpu *cpu, uint32_t rend, uint32_t mode,
                                 uint32_t verts, uint32_t nverts,
                                 uint32_t idxs, uint32_t nidxs, uint32_t mat) {
    uint32_t saved_r[16];
    uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
    memcpy(saved_r, cpu->r, sizeof(saved_r));
    cpu->r[13] -= 12u;
    mem_w32(cpu->r[13] + 0u, idxs);
    mem_w32(cpu->r[13] + 4u, nidxs);
    mem_w32(cpu->r[13] + 8u, mat);
    cpu->r[0]  = rend;
    cpu->r[1]  = mode;
    cpu->r[2]  = verts;
    cpu->r[3]  = nverts;
    cpu->r[14] = 0xFFFFFFFEu;
    recomp_call(cpu, 0x10030620u);
    memcpy(cpu->r, saved_r, sizeof(saved_r));
    cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
}

bool decomp_animmesh_inst_draw(Cpu *cpu) {
    CAnimMeshInstance *inst = GUEST_PTR(CAnimMeshInstance, cpu->r[0]);
    uint32_t rend = cpu->r[1];
    if (!inst->iMesh) return true;
    int32_t col = GUEST_PTR(CAnimMeshData, inst->iMesh)->iOverrideColor;
    if (col > 0) {
        mem_w32(rend + 0x1D8u, (uint32_t)col);
        mem_w32(rend + 0x1E0u, 1u);
    }
    call_draw_mesh_30620(cpu, rend, 0x31u, inst->iVertsPtr, (uint32_t)inst->iNumVerts,
                         inst->iIndicesPtr, (uint32_t)inst->iNumIndices, 0u);
    return true;
}

bool decomp_animmesh_inst_draw_mat(Cpu *cpu) {
    CAnimMeshInstance *inst = GUEST_PTR(CAnimMeshInstance, cpu->r[0]);
    call_draw_mesh_30620(cpu, cpu->r[1], 0x31u, inst->iVertsPtr, (uint32_t)inst->iNumVerts,
                         inst->iIndicesPtr, (uint32_t)inst->iNumIndices, cpu->r[2]);
    return true;
}

bool decomp_animmesh_inst_advance(Cpu *cpu) {
    animmesh_inst_advance(GUEST_PTR(CAnimMeshInstance, cpu->r[0]));
    return true;
}

bool decomp_meshmgr_ctor(Cpu *cpu) {
    linkedlist_init(cpu->r[0]);
    GUEST_PTR(CLinkedList, cpu->r[0])->vtable = VTABLE_CMESHMANAGER;
    return true;
}

bool decomp_meshmgr_dtor(Cpu *cpu) {
    uint32_t mgr = cpu->r[0];
    GUEST_PTR(CLinkedList, mgr)->vtable = VTABLE_CMESHMANAGER;
    uint32_t entry;
    while ((entry = linkedlist_peek_tail(mgr)) != 0) {
        uint32_t mesh = mem_r32(entry + 8u);
        if (mesh) animmesh_dtor(mesh, 3);
        guest_free(entry);
        linkedlist_pop_tail(mgr);
    }
    linkedlist_clear(mgr);
    if (cpu->r[1] & 1u) guest_free(mgr);
    return true;
}

bool decomp_meshmgr_load(Cpu *cpu) {
    uint32_t mgr = cpu->r[0];
    int32_t  id  = (int32_t)cpu->r[1];
    uint32_t w0 = cpu->r[2], w1 = cpu->r[3], w2 = mem_r32(cpu->r[13]);
    uint32_t type = w0 >> 28;
    uint32_t ptr = (type == DES_PTRC) ? w1 : ((type == DES_BUFC_PTR) ? w2 + 4u : w2);

    uint32_t m_addr = guest_alloc_zero(sizeof(CAnimMeshData));
    CAnimMeshData *m = GUEST_PTR(CAnimMeshData, m_addr);
    m->vtable = VTABLE_CANIMMESH_DATA;
    m->iOverrideColor = -1;

    if (ptr && animmesh_load_bytes(m, mem_ptr(ptr))) {
        uint32_t entry = guest_alloc_zero(12);
        mem_w32(entry + 0u, VTABLE_CMESHENTRY);
        mem_w32(entry + 4u, (uint32_t)id);
        mem_w32(entry + 8u, m_addr);
        linkedlist_push_front(mgr, entry);
        cpu->r[0] = m_addr;
    } else {
        animmesh_dtor(m_addr, 3);
        cpu->r[0] = 0;
    }
    return true;
}

bool decomp_meshmgr_load_inner(Cpu *cpu) {
    return decomp_meshmgr_load(cpu);
}

bool decomp_meshmgr_find(Cpu *cpu) {
    cpu->r[0] = meshmgr_find_by_id(cpu->r[0], (int32_t)cpu->r[1]);
    return true;
}

/* --- CLinkNode & CLinkedList --- */
bool decomp_linknode_ctor(Cpu *cpu) {
    cpu->r[0] = linknode_ctor(cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

bool decomp_linknode_dtor(Cpu *cpu) {
    linknode_dtor(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_linkedlist_ctor(Cpu *cpu) {
    linkedlist_init(cpu->r[0]);
    return true;
}

bool decomp_linkedlist_dtor(Cpu *cpu) {
    uint32_t l = cpu->r[0];
    GUEST_PTR(CLinkedList, l)->vtable = VTABLE_CLINKEDLIST;
    linkedlist_clear(l);
    if (cpu->r[1] & 1u) guest_free(l);
    return true;
}

bool decomp_linkedlist_push_front(Cpu *cpu) {
    linkedlist_push_front(cpu->r[0], cpu->r[1]);
    return true;
}

bool decomp_linkedlist_insert_second(Cpu *cpu) {
    uint32_t list_addr = cpu->r[0];
    uint32_t node_addr = linkedlist_push_front(list_addr, cpu->r[1]);
    CLinkedList *l = GUEST_PTR(CLinkedList, list_addr);
    CLinkNode   *n = GUEST_PTR(CLinkNode, node_addr);
    CLinkNode *old_head = GUEST_PTR(CLinkNode, n->iNext);
    l->iHead        = n->iNext;
    old_head->iPrev = 0;
    n->iPrev        = l->iHead;
    n->iNext        = old_head->iNext;
    old_head->iNext = node_addr;
    return true;
}

bool decomp_linkedlist_peek_tail(Cpu *cpu) {
    cpu->r[0] = linkedlist_peek_tail(cpu->r[0]);
    return true;
}

bool decomp_linkedlist_pop_tail(Cpu *cpu) {
    linkedlist_pop_tail(cpu->r[0]);
    return true;
}

bool decomp_linkedlist_pop_head(Cpu *cpu) {
    uint32_t head = GUEST_PTR(CLinkedList, cpu->r[0])->iHead;
    if (head) linknode_dtor(head, 3);
    return true;
}

bool decomp_linkedlist_clear(Cpu *cpu) {
    linkedlist_clear(cpu->r[0]);
    return true;
}

/* --- MD5 & Save Encryption --- */
bool decomp_md5_transform(Cpu *cpu) {
    md5_transform(GUEST_PTR(uint32_t, cpu->r[0]), mem_ptr(cpu->r[1]));
    return true;
}

bool decomp_md5_init(Cpu *cpu) {
    md5_init(GUEST_PTR(TMd5Context, cpu->r[0]));
    return true;
}

bool decomp_md5_update(Cpu *cpu) {
    md5_update(GUEST_PTR(TMd5Context, cpu->r[0]), mem_ptr(cpu->r[1]), cpu->r[2]);
    return true;
}

bool decomp_md5_final(Cpu *cpu) {
    md5_final(mem_ptr(cpu->r[0]), GUEST_PTR(TMd5Context, cpu->r[1]));
    return true;
}

bool decomp_save_prng_next(Cpu *cpu) {
    cpu->r[0] = save_prng_next(cpu->r[0]);
    return true;
}

bool decomp_save_prng_seed(Cpu *cpu) {
    save_prng_seed(cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3]);
    return true;
}

static bool save_encrypt_and_hash_file(Cpu *cpu, uint32_t eng_addr, uint8_t digest[16],
                                       uint32_t rfile_addr, int32_t remaining) {
    TMd5Context md5;
    memset(&md5, 0, sizeof(md5));
    md5_init(&md5);

    uint32_t chunk_buf = guest_alloc(1024);
    uint32_t tmp_des   = guest_alloc(12);
    uint32_t seek_off  = guest_alloc(4);

    while (remaining > 0) {
        mem_w32(tmp_des + 0, (DES_PTR << 28) | 0u);
        mem_w32(tmp_des + 4, 1024u);
        mem_w32(tmp_des + 8, chunk_buf);
        guest_call(cpu, 0x10093C0Cu, rfile_addr, tmp_des, 0, 0); /* RFile::Read */
        int32_t got = (int32_t)des_len(tmp_des);
        if (got <= 0) break;
        remaining -= got;
        uint8_t *p = mem_ptr(chunk_buf);
        md5_update(&md5, p, (uint32_t)got);
        for (int32_t i = 0; i < got; i++) {
            p[i] ^= (uint8_t)save_prng_next(eng_addr);
        }
        mem_w32(tmp_des + 0, (DES_PTR << 28) | (uint32_t)got);
        mem_w32(tmp_des + 4, (uint32_t)got);
        mem_w32(seek_off, (uint32_t)(-got));
        guest_call(cpu, 0x10093D5Cu, rfile_addr, 2u, seek_off, 0); /* RFile::Seek(ESeekCurrent) */
        guest_call(cpu, 0x10093D4Cu, rfile_addr, tmp_des, 0, 0);   /* RFile::Write */
    }

    guest_free(seek_off);
    guest_free(tmp_des);
    guest_free(chunk_buf);
    md5_final(digest, &md5);
    return true;
}

bool decomp_save_encrypt_and_hash(Cpu *cpu) {
    save_encrypt_and_hash_file(cpu, cpu->r[0], mem_ptr(cpu->r[1]), cpu->r[2], (int32_t)cpu->r[3]);
    cpu->r[0] = 1;
    return true;
}

bool decomp_save_open_encrypt_l(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t rfs  = cpu->r[1];
    uint32_t path = cpu->r[2];
    uint32_t strm = guest_alloc_zero(0x3C);
    guest_call(cpu, 0x10093AECu, strm + 8u, 0, 0, 0); /* RFileBuf::RFileBuf */
    int32_t err = (int32_t)guest_call(cpu, 0x10093AFCu, strm, rfs, path, 0x200u); /* Replace */
    if (err != 0) {
        guest_free(strm);
    } else {
        mem_w32(eng + 0x17F78u, strm);
    }
    guest_call(cpu, 0x10092F0Cu, eng + 0x17F84u, path, 0, 0); /* TDes16::Copy */
    cpu->r[0] = mem_r32(eng + 0x17F78u);
    return true;
}

bool decomp_save_close_encrypt_l(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t rfs  = cpu->r[1];
    uint32_t strm = cpu->r[2];
    uint32_t cur  = mem_r32(eng + 0x17F78u);
    if (cur != 0 && cur == strm) {
        guest_call(cpu, 0x10093B0Cu, cur, 0, 0, 0); /* RWriteStream::Close */
        guest_free(cur);
        mem_w32(eng + 0x17F78u, 0);
    }
    uint32_t rfile = guest_alloc_zero(8);
    int32_t err = (int32_t)guest_call(cpu, 0x10093D0Cu, rfile, rfs, eng + 0x17F84u, 0x200u);
    if (err == 0) {
        uint32_t sz_box = guest_alloc_zero(4);
        guest_call(cpu, 0x10093D3Cu, rfile, sz_box, 0, 0);
        int32_t fsize = (int32_t)mem_r32(sz_box);
        uint32_t dig_buf = guest_alloc_zero(16);
        save_prng_seed(eng, 0x1668Bu, 0x175u, 0x13D4FDu);
        save_encrypt_and_hash_file(cpu, eng, mem_ptr(dig_buf), rfile, fsize);
        uint32_t dig_des = guest_alloc(12);
        mem_w32(dig_des + 0, (DES_PTR << 28) | 16u);
        mem_w32(dig_des + 4, 16u);
        mem_w32(dig_des + 8, dig_buf);
        guest_call(cpu, 0x10093D4Cu, rfile, dig_des, 0, 0);
        guest_call(cpu, 0x10093D1Cu, rfile, 0, 0, 0);
        guest_free(dig_des);
        guest_free(dig_buf);
        guest_free(sz_box);
    }
    guest_free(rfile);
    return true;
}

bool decomp_save_open_decrypt_l(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t rfs  = cpu->r[1];
    uint32_t path = cpu->r[2];
    mem_w32(eng + 0x17F7Cu, 0);
    uint32_t rfile = guest_alloc_zero(8);
    int32_t err = (int32_t)guest_call(cpu, 0x10093D0Cu, rfile, rfs, path, 0u);
    if (err != 0) {
        guest_free(rfile);
        hle_leave(cpu, err);
        return true;
    }

    uint32_t sz_box = guest_alloc_zero(4);
    guest_call(cpu, 0x10093D3Cu, rfile, sz_box, 0, 0);
    int32_t data_len = (int32_t)mem_r32(sz_box) - 16;
    guest_free(sz_box);

    if (data_len > 0) {
        uint32_t data_buf = guest_alloc_zero((uint32_t)data_len);
        mem_w32(eng + 0x17F80u, data_buf);
        uint32_t tmp_des = guest_alloc(12);
        int32_t read_tot = 0;
        while (read_tot < data_len) {
            mem_w32(tmp_des + 0, (DES_PTR << 28) | 0u);
            mem_w32(tmp_des + 4, (uint32_t)(data_len - read_tot));
            mem_w32(tmp_des + 8, data_buf + (uint32_t)read_tot);
            guest_call(cpu, 0x10093C0Cu, rfile, tmp_des, 0, 0);
            int32_t got = (int32_t)des_len(tmp_des);
            if (got <= 0) break;
            read_tot += got;
        }
        uint32_t file_dig = guest_alloc_zero(16);
        mem_w32(tmp_des + 0, (DES_PTR << 28) | 0u);
        mem_w32(tmp_des + 4, 16u);
        mem_w32(tmp_des + 8, file_dig);
        guest_call(cpu, 0x10093C0Cu, rfile, tmp_des, 0, 0);
        guest_free(tmp_des);

        save_prng_seed(eng, 0x1668Bu, 0x175u, 0x13D4FDu);
        uint8_t *p = mem_ptr(data_buf);
        for (int32_t i = 0; i < data_len; i++) {
            p[i] ^= (uint8_t)save_prng_next(eng);
        }

        TMd5Context md5;
        uint8_t calc_dig[16];
        md5_init(&md5);
        md5_update(&md5, p, (uint32_t)data_len);
        md5_final(calc_dig, &md5);

        if (memcmp(calc_dig, mem_ptr(file_dig), 16) == 0) {
            uint32_t mstrm = guest_alloc_zero(0x1C);
            guest_call(cpu, 0x10093B1Cu, mstrm, data_buf, (uint32_t)data_len, 0); /* RMemReadStream */
            mem_w32(eng + 0x17F7Cu, mstrm);
        }
        guest_free(file_dig);
    }

    guest_call(cpu, 0x10093D1Cu, rfile, 0, 0, 0);
    guest_free(rfile);
    guest_call(cpu, 0x10092F0Cu, eng + 0x17F84u, path, 0, 0);
    cpu->r[0] = mem_r32(eng + 0x17F7Cu);
    return true;
}

bool decomp_save_close_decrypt_l(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t strm = cpu->r[2];
    uint32_t cur  = mem_r32(eng + 0x17F7Cu);
    if (cur != 0 && cur == strm) {
        guest_call(cpu, 0x10093B2Cu, cur, 0, 0, 0); /* RReadStream::Release */
        guest_free(cur);
        mem_w32(eng + 0x17F7Cu, 0);
    }
    uint32_t buf = mem_r32(eng + 0x17F80u);
    if (buf != 0) {
        guest_free(buf);
        mem_w32(eng + 0x17F80u, 0);
    }
    return true;
}

bool decomp_save_md5_file(Cpu *cpu) {
    uint32_t rfs  = cpu->r[1];
    uint32_t path = cpu->r[2];
    uint32_t out  = cpu->r[3];
    uint32_t rfile = guest_alloc_zero(8);
    if (guest_call(cpu, 0x10093D0Cu, rfile, rfs, path, 0u) == 0) {
        memset(mem_ptr(out), 0, 16);
        uint32_t sz_box = guest_alloc_zero(4);
        guest_call(cpu, 0x10093D3Cu, rfile, sz_box, 0, 0);
        int32_t sz = (int32_t)mem_r32(sz_box);
        guest_free(sz_box);
        if (sz > 0) {
            uint32_t buf = guest_alloc_zero((uint32_t)sz);
            uint32_t des = guest_alloc(12);
            mem_w32(des + 0, (DES_PTR << 28) | 0u);
            mem_w32(des + 4, (uint32_t)sz);
            mem_w32(des + 8, buf);
            guest_call(cpu, 0x10093C0Cu, rfile, des, 0, 0);
            guest_free(des);
            TMd5Context md5;
            memset(&md5, 0, sizeof(md5));
            md5_init(&md5);
            md5_update(&md5, mem_ptr(buf), (uint32_t)sz);
            md5_final(mem_ptr(out), &md5);
            guest_free(buf);
        }
        guest_call(cpu, 0x10093D1Cu, rfile, 0, 0, 0);
    }
    guest_free(rfile);
    return true;
}

/* --- CIniParser --- */
bool decomp_ini_ctor(Cpu *cpu) {
    uint32_t ini = cpu->r[0];
    memset(mem_ptr(ini), 0, 0x4C);
    mem_w32(ini + 0x08u, cpu->r[1]);
    mem_w32(ini + 0x10u, DES_PTR << 28);
    mem_w32(ini + 0x24u, 8u); mem_w32(ini + 0x30u, 8u); /* RArrayBase(8) at +0x1C */
    mem_w32(ini + 0x3Cu, 8u); mem_w32(ini + 0x48u, 8u); /* RArrayBase(8) at +0x34 */
    return true;
}

bool decomp_ini_dtor(Cpu *cpu) {
    ini_close(cpu, cpu->r[0]);
    if (cpu->r[1] & 1u) guest_free(cpu->r[0]);
    return true;
}

bool decomp_ini_open_file(Cpu *cpu) {
    uint32_t ini  = cpu->r[0];
    uint32_t path = cpu->r[1];
    ini_close(cpu, ini);
    int32_t err = (int32_t)guest_call(cpu, 0x10093D0Cu, ini, mem_r32(ini + 8u), path, 0u);
    if (err != 0) { cpu->r[0] = (uint32_t)err; return true; }
    uint32_t sz_box = guest_alloc_zero(4);
    err = (int32_t)guest_call(cpu, 0x10093D3Cu, ini, sz_box, 0, 0);
    int32_t sz = (int32_t)mem_r32(sz_box);
    guest_free(sz_box);
    if (err != 0) { ini_close(cpu, ini); cpu->r[0] = (uint32_t)err; return true; }
    uint32_t buf = guest_alloc((uint32_t)sz);
    mem_w32(ini + 0x0Cu, buf);
    mem_w32(ini + 0x10u, DES_PTR << 28);
    mem_w32(ini + 0x14u, (uint32_t)sz);
    mem_w32(ini + 0x18u, buf);
    guest_call(cpu, 0x10093DDCu, ini, ini + 0x10u, (uint32_t)sz, 0);
    guest_call(cpu, 0x10093D1Cu, ini, 0, 0, 0);
    cpu->r[0] = (uint32_t)ini_parse(ini);
    return true;
}

bool decomp_ini_open_des(Cpu *cpu) {
    uint32_t ini = cpu->r[0];
    uint32_t des = cpu->r[1];
    ini_close(cpu, ini);
    uint32_t len = des_len(des);
    uint32_t buf = guest_alloc(len);
    mem_w32(ini + 0x0Cu, buf);
    if (len) memcpy(mem_ptr(buf), mem_ptr(des_data_addr(des)), len);
    mem_w32(ini + 0x10u, (DES_PTR << 28) | len);
    mem_w32(ini + 0x14u, len);
    mem_w32(ini + 0x18u, buf);
    cpu->r[0] = (uint32_t)ini_parse(ini);
    return true;
}

bool decomp_ini_close(Cpu *cpu) {
    ini_close(cpu, cpu->r[0]);
    return true;
}

bool decomp_ini_parse(Cpu *cpu) {
    cpu->r[0] = (uint32_t)ini_parse(cpu->r[0]);
    return true;
}

bool decomp_ini_get_int(Cpu *cpu) {
    int32_t idx = ini_find_key(cpu->r[0], cpu->r[1]);
    if (idx < 0) { cpu->r[0] = (uint32_t)-1; return true; }
    uint32_t vals = mem_r32(cpu->r[0] + 0x38u) + (uint32_t)idx * 8u;
    uint32_t len  = mem_r32(vals) & DES_LEN_MASK;
    uint32_t ptr  = mem_r32(vals + 4u);
    char tmp[64];
    if (len > 63u) len = 63u;
    memcpy(tmp, mem_ptr(ptr), len);
    tmp[len] = '\0';
    mem_w32(cpu->r[2], (uint32_t)(int32_t)strtol(tmp, NULL, 10));
    cpu->r[0] = 0;
    return true;
}

bool decomp_ini_get_des16(Cpu *cpu) {
    int32_t idx = ini_find_key(cpu->r[0], cpu->r[1]);
    if (idx < 0) { cpu->r[0] = (uint32_t)-1; return true; }
    uint32_t vals = mem_r32(cpu->r[0] + 0x38u) + (uint32_t)idx * 8u;
    guest_call(cpu, 0x100936CCu, cpu->r[2], vals, 0, 0); /* TDes16::Copy(const TDesC8&) */
    cpu->r[0] = 0;
    return true;
}

bool decomp_ini_get_cstr(Cpu *cpu) {
    int32_t idx = ini_find_key(cpu->r[0], cpu->r[1]);
    if (idx < 0) { cpu->r[0] = (uint32_t)-1; return true; }
    uint32_t vals = mem_r32(cpu->r[0] + 0x38u) + (uint32_t)idx * 8u;
    uint32_t len  = mem_r32(vals) & DES_LEN_MASK;
    uint32_t ptr  = mem_r32(vals + 4u);
    int32_t  cap  = (int32_t)cpu->r[3] - 1;
    if ((int32_t)len > cap) len = (uint32_t)cap;
    if (len) memcpy(mem_ptr(cpu->r[2]), mem_ptr(ptr), len);
    mem_w8(cpu->r[2] + len, 0);
    cpu->r[0] = 0;
    return true;
}

/* --- CPakManager Mount / Load / Unload / Close (0x1006F01C..0x1006F6FC) --- */
static void pak_load_file_l(Cpu *cpu, uint32_t ret_des, uint32_t eng_addr,
                            uint32_t path_des, uint32_t rfs_addr,
                            uint32_t out_raw_ptr, uint32_t out_pak_id) {
    mem_w32(ret_des + 0, DES_PTR << 28);
    mem_w32(ret_des + 4, 0);
    mem_w32(ret_des + 8, 0);

    uint32_t rfile = guest_alloc_zero(8);
    int32_t err = (int32_t)guest_call(cpu, 0x10093D0Cu, rfile, rfs_addr, path_des, 2u);
    if (err != 0) { guest_free(rfile); hle_leave(cpu, err); return; }

    uint32_t hdr_buf = guest_alloc(10);
    uint32_t tmp_des = guest_alloc(12);
    mem_w32(tmp_des + 0, DES_PTR << 28);
    mem_w32(tmp_des + 4, 10u);
    mem_w32(tmp_des + 8, hdr_buf);
    err = (int32_t)guest_call(cpu, 0x10093C0Cu, rfile, tmp_des, 0, 0);
    if (err != 0) { guest_free(tmp_des); guest_free(hdr_buf); guest_free(rfile); hle_leave(cpu, err); return; }

    const uint8_t *h = mem_ptr(hdr_buf);
    if (h[0] != 0xF7 || h[1] != 0xD3 || h[2] != 0x1F || h[3] != 0x10) {
        /* Try Symbian S60 3rd Edition Blowfish-ECB encrypted .pakc format */
        uint32_t fsz_box = guest_alloc(4);
        guest_call(cpu, 0x10093D3Cu, rfile, fsz_box, 0, 0);
        uint32_t fsize = mem_r32(fsz_box);
        guest_free(fsz_box);

        uint32_t seek_box = guest_alloc(4);
        mem_w32(seek_box, 0u);
        guest_call(cpu, 0x10093D5Cu, rfile, 1u, seek_box, 0); /* ESeekStart = 1 */
        guest_free(seek_box);

        uint8_t *dec_buf = NULL;
        size_t   dec_len = 0;
        bool     dec_ok  = false;
        if (fsize >= 16u && fsize <= 32u * 1024u * 1024u) {
            uint32_t enc_buf = guest_alloc(fsize);
            mem_w32(tmp_des + 0, DES_PTR << 28);
            mem_w32(tmp_des + 4, fsize);
            mem_w32(tmp_des + 8, enc_buf);
            err = (int32_t)guest_call(cpu, 0x10093C0Cu, rfile, tmp_des, 0, 0);
            uint32_t got = des_len(tmp_des);
            if (err == 0 && got >= 16u) {
                dec_ok = s60_decrypt_pakc(mem_ptr(enc_buf), (size_t)got, &dec_buf, &dec_len);
            }
            guest_free(enc_buf);
        }

        guest_call(cpu, 0x10093D1Cu, rfile, 0, 0, 0);
        guest_free(tmp_des); guest_free(hdr_buf); guest_free(rfile);

        if (!dec_ok || !dec_buf || dec_len < 24u ||
            dec_buf[0] != 0xF7 || dec_buf[1] != 0xD3 || dec_buf[2] != 0x1F || dec_buf[3] != 0x10) {
            free(dec_buf);
            return;
        }

        size_t skip = (size_t)dec_buf[9] * 2u;
        size_t pos  = 10u + skip;
        if (pos + 13u > dec_len) {
            free(dec_buf);
            return;
        }
        uint32_t pak_id = (uint32_t)dec_buf[pos + 0]
                        | ((uint32_t)dec_buf[pos + 1] << 8)
                        | ((uint32_t)dec_buf[pos + 2] << 16)
                        | ((uint32_t)dec_buf[pos + 3] << 24);
        mem_w32(out_pak_id, pak_id);
        pos += 9u;

        /* Deduplicate by pak_id */
        uint32_t arr = mem_r32(eng_addr + 0x17F70u);
        int32_t  cnt = (int32_t)mem_r32(arr + 4u);
        for (int32_t i = 0; i < cnt; i++) {
            uint32_t slot  = guest_call(cpu, 0x100930ACu, arr, (uint32_t)i, 0, 0);
            uint32_t entry = mem_r32(slot);
            if (mem_r32(entry + 0x14u) == pak_id) {
                free(dec_buf);
                return;
            }
        }

        uint32_t uncomp_len = (uint32_t)dec_buf[pos + 0]
                            | ((uint32_t)dec_buf[pos + 1] << 8)
                            | ((uint32_t)dec_buf[pos + 2] << 16)
                            | ((uint32_t)dec_buf[pos + 3] << 24);
        pos += 4u;
        if (uncomp_len == 0 || uncomp_len > 32u * 1024u * 1024u || pos >= dec_len) {
            free(dec_buf);
            return;
        }

        uint32_t out_buf = guest_alloc(uncomp_len);
        mem_w32(out_raw_ptr, out_buf);
        uLongf dst_len = (uLongf)uncomp_len;
        int zret = uncompress(mem_ptr(out_buf), &dst_len, dec_buf + pos, (uLong)(dec_len - pos));
        free(dec_buf);
        if (zret != Z_OK) {
            fprintf(stderr, "[PAK] S60 .pakc uncompress failed (id=%u, zret=%d)\n", pak_id, zret);
            guest_free(out_buf);
            mem_w32(out_raw_ptr, 0);
            return;
        }

        mem_w32(ret_des + 0, (DES_PTR << 28) | ((uint32_t)dst_len & DES_LEN_MASK));
        mem_w32(ret_des + 4, uncomp_len);
        mem_w32(ret_des + 8, out_buf);
        return;
    }
    int32_t skip = (int32_t)h[9] * 2;
    guest_free(hdr_buf);

    uint32_t seek_box = guest_alloc(4);
    mem_w32(seek_box, (uint32_t)skip);
    guest_call(cpu, 0x10093D5Cu, rfile, 2u, seek_box, 0); /* ESeekCurrent */
    guest_free(seek_box);

    uint32_t id_buf = guest_alloc(9);
    mem_w32(tmp_des + 0, DES_PTR << 28);
    mem_w32(tmp_des + 4, 9u);
    mem_w32(tmp_des + 8, id_buf);
    err = (int32_t)guest_call(cpu, 0x10093C0Cu, rfile, tmp_des, 0, 0);
    if (err != 0) { guest_free(tmp_des); guest_free(id_buf); guest_free(rfile); hle_leave(cpu, err); return; }

    const uint8_t *ib = mem_ptr(id_buf);
    uint32_t pak_id = (uint32_t)ib[0] | ((uint32_t)ib[1] << 8) | ((uint32_t)ib[2] << 16) | ((uint32_t)ib[3] << 24);
    mem_w32(out_pak_id, pak_id);
    guest_free(id_buf);

    /* Deduplicate by pak_id */
    uint32_t arr = mem_r32(eng_addr + 0x17F70u);
    int32_t  cnt = (int32_t)mem_r32(arr + 4u);
    for (int32_t i = 0; i < cnt; i++) {
        uint32_t slot = guest_call(cpu, 0x100930ACu, arr, (uint32_t)i, 0, 0);
        uint32_t entry = mem_r32(slot);
        if (mem_r32(entry + 0x14u) == pak_id) {
            guest_call(cpu, 0x10093D1Cu, rfile, 0, 0, 0);
            guest_free(tmp_des); guest_free(rfile);
            return;
        }
    }

    uint32_t ulen_buf = guest_alloc(4);
    mem_w32(tmp_des + 0, DES_PTR << 28);
    mem_w32(tmp_des + 4, 4u);
    mem_w32(tmp_des + 8, ulen_buf);
    err = (int32_t)guest_call(cpu, 0x10093C0Cu, rfile, tmp_des, 0, 0);
    if (err != 0) { guest_free(tmp_des); guest_free(ulen_buf); guest_free(rfile); hle_leave(cpu, err); return; }
    uint32_t uncomp_len = mem_r32(ulen_buf);
    guest_free(ulen_buf);

    uint32_t fsz_box = guest_alloc(4);
    guest_call(cpu, 0x10093D3Cu, rfile, fsz_box, 0, 0);
    uint32_t fsize = mem_r32(fsz_box);
    guest_free(fsz_box);

    uint32_t comp_cap = fsize - 4u;
    uint32_t comp_buf = guest_alloc(comp_cap);
    mem_w32(tmp_des + 0, DES_PTR << 28);
    mem_w32(tmp_des + 4, comp_cap);
    mem_w32(tmp_des + 8, comp_buf);
    err = (int32_t)guest_call(cpu, 0x10093C0Cu, rfile, tmp_des, 0, 0);
    uint32_t comp_len = des_len(tmp_des);
    guest_call(cpu, 0x10093D1Cu, rfile, 0, 0, 0);
    guest_free(tmp_des);
    guest_free(rfile);
    if (err != 0) { guest_free(comp_buf); hle_leave(cpu, err); return; }

    /* Native zlib decompression directly into guest buffer */
    uint32_t out_buf = guest_alloc(uncomp_len);
    mem_w32(out_raw_ptr, out_buf);
    uLongf dst_len = (uLongf)uncomp_len;
    uncompress(mem_ptr(out_buf), &dst_len, mem_ptr(comp_buf), (uLong)comp_len);
    guest_free(comp_buf);

    mem_w32(ret_des + 0, (DES_PTR << 28) | ((uint32_t)dst_len & DES_LEN_MASK));
    mem_w32(ret_des + 4, uncomp_len);
    mem_w32(ret_des + 8, out_buf);
}

static void pak_load_dir_l(Cpu *cpu, uint32_t eng_addr, uint32_t cdir_addr, uint32_t find_addr) {
    int32_t cnt = (int32_t)guest_call(cpu, 0x10093DCCu, cdir_addr, 0, 0, 0);
    uint32_t tparse   = guest_alloc(0x220);
    uint32_t full_buf = guest_alloc(0x210);
    uint32_t ret_des  = guest_alloc(12);
    uint32_t boxes    = guest_alloc(12); /* +0: raw_ptr, +4: pak_id, +8: entry_ptr */

    for (int32_t i = 0; i < cnt; i++) {
        guest_call(cpu, 0x10093C4Cu, tparse, 0, 0, 0); /* TParse() */
        uint32_t dirent   = guest_call(cpu, 0x10093DACu, cdir_addr, (uint32_t)i, 0, 0);
        uint32_t dir_full = guest_call(cpu, 0x10093DBCu, find_addr + 4u, 0, 0, 0);
        guest_call(cpu, 0x10093C5Cu, tparse, dirent + 0x1Cu, dir_full, 0);
        uint32_t file_full = guest_call(cpu, 0x10093DBCu, tparse, 0, 0, 0);
        guest_call(cpu, 0x100931ECu, full_buf, file_full, 0x100u, 0);

        pak_load_file_l(cpu, ret_des, eng_addr, full_buf, eng_addr + 0x17F74u, boxes + 0u, boxes + 4u);
        if (des_len(ret_des) != 0) {
            uint32_t entry = guest_alloc_zero(0x18);
            mem_w32(entry + 0x00u, mem_r32(ret_des + 0u));
            mem_w32(entry + 0x04u, mem_r32(ret_des + 4u));
            mem_w32(entry + 0x08u, mem_r32(ret_des + 8u));
            mem_w32(entry + 0x10u, mem_r32(boxes + 0u));
            mem_w32(entry + 0x14u, mem_r32(boxes + 4u));

            uint32_t name_des = dirent + 0x1Cu;
            uint32_t nlen = des_len(name_des);
            uint32_t hbuf = hbufc16_new_u16(GUEST_PTR(const uint16_t, des_data_addr(name_des)), nlen);
            mem_w32(entry + 0x0Cu, hbuf);

            mem_w32(boxes + 8u, entry);
            uint32_t arr = mem_r32(eng_addr + 0x17F70u);
            uint32_t arr_cnt = mem_r32(arr + 4u);
            guest_call(cpu, 0x100936FCu, arr, arr_cnt, boxes + 8u, 0); /* CArrayFixBase::InsertL */
        }
    }

    guest_free(boxes);
    guest_free(ret_des);
    guest_free(full_buf);
    guest_free(tparse);
}

bool decomp_pak_mount_all_l(Cpu *cpu) {
    uint32_t eng     = cpu->r[0];
    uint32_t pattern = cpu->r[1];
    uint32_t rfs     = eng + 0x17F74u;

    int32_t err = (int32_t)guest_call(cpu, 0x10093BECu, rfs, 4u, 0, 0); /* RFs::Connect */
    if (err < 0) { hle_leave(cpu, err); return true; }

    uint32_t arr = guest_alloc_zero(0x18);
    guest_call(cpu, 0x100936DCu, arr, 0x1009358Cu, 4u, 4u);
    mem_w32(arr + 0u, 0x1009C6FCu);
    mem_w32(eng + 0x17F70u, arr);

    uint32_t tfind   = guest_alloc_zero(0x260);
    uint32_t tparse  = guest_alloc_zero(0x220);
    uint32_t dir_buf = guest_alloc_zero(0x210);
    uint32_t cdir_box = guest_alloc_zero(4);

    guest_call(cpu, 0x10093D7Cu, tfind, rfs, 0, 0); /* TFindFile(rfs) */
    guest_call(cpu, 0x10093C4Cu, tparse, 0, 0, 0);  /* TParse() */

    /* Search c:\system\apps\6R45\ */
    guest_call(cpu, 0x10093D9Cu, tfind, pattern, 0x10099CF0u, cdir_box);
    uint32_t cdir = mem_r32(cdir_box);
    if (cdir) {
        pak_load_dir_l(cpu, eng, cdir, tfind);
        guest_vcall(cpu, cdir, 8, 3, 0, 0);
        mem_w32(cdir_box, 0);
    }

    /* Search current app directory */
    mem_w32(dir_buf + 0, DES_BUF << 28);
    mem_w32(dir_buf + 4, 0x100u);
    guest_call(cpu, 0x100238E4u, dir_buf, 0, 0, 0);
    guest_call(cpu, 0x10093C5Cu, tparse, 0x10099D20u, dir_buf, 0);
    uint32_t dp_des = guest_alloc(8);
    /* DriveAndPath returns TPtrC16 in r0,r1 */
    {
        uint32_t saved_r[16];
        uint8_t sN = cpu->N, sZ = cpu->Z, sC = cpu->C, sV = cpu->V;
        memcpy(saved_r, cpu->r, sizeof(saved_r));
        cpu->r[0] = tparse;
        cpu->r[14] = 0xFFFFFFFEu;
        recomp_call(cpu, 0x10093C6Cu);
        mem_w32(dp_des + 0, cpu->r[0]);
        mem_w32(dp_des + 4, cpu->r[1]);
        memcpy(cpu->r, saved_r, sizeof(saved_r));
        cpu->N = sN; cpu->Z = sZ; cpu->C = sC; cpu->V = sV;
    }
    guest_call(cpu, 0x10093D9Cu, tfind, pattern, dp_des, cdir_box);
    cdir = mem_r32(cdir_box);
    if (cdir) {
        pak_load_dir_l(cpu, eng, cdir, tfind);
        guest_vcall(cpu, cdir, 8, 3, 0, 0);
    }

    guest_free(dp_des);
    guest_free(cdir_box);
    guest_free(dir_buf);
    guest_free(tparse);
    guest_free(tfind);
    guest_call(cpu, 0x10092E7Cu, rfs, 0, 0, 0); /* RHandleBase::Close */
    return true;
}

bool decomp_pak_load_dir_l(Cpu *cpu) {
    pak_load_dir_l(cpu, cpu->r[0], cpu->r[1], cpu->r[2]);
    return true;
}

bool decomp_pak_load_file_l(Cpu *cpu) {
    pak_load_file_l(cpu, cpu->r[0], cpu->r[1], cpu->r[2], cpu->r[3],
                    mem_r32(cpu->r[13] + 0u), mem_r32(cpu->r[13] + 4u));
    return true;
}

bool decomp_pak_unload(Cpu *cpu) {
    uint32_t eng  = cpu->r[0];
    uint32_t name = cpu->r[1];
    uint32_t arr  = mem_r32(eng + 0x17F70u);
    int32_t  cnt  = (int32_t)mem_r32(arr + 4u);
    for (int32_t i = 0; i < cnt; i++) {
        uint32_t slot  = guest_call(cpu, 0x100930ACu, arr, (uint32_t)i, 0, 0);
        uint32_t entry = mem_r32(slot);
        uint32_t ename = mem_r32(entry + 0x0Cu);
        if (guest_call(cpu, 0x10092FCCu, ename, name, 0, 0) == 0) {
            guest_free(ename);
            guest_free(mem_r32(entry + 0x10u));
            guest_call(cpu, 0x1009372Cu, arr, (uint32_t)i, 0, 0); /* Delete */
            guest_call(cpu, 0x1009373Cu, arr, 0, 0, 0);           /* Compress */
            guest_free(entry);
            break;
        }
    }
    return true;
}

bool decomp_pak_close_all(Cpu *cpu) {
    uint32_t eng = cpu->r[0];
    uint32_t arr = mem_r32(eng + 0x17F70u);
    if (arr) {
        int32_t cnt = (int32_t)mem_r32(arr + 4u);
        for (int32_t i = 0; i < cnt; i++) {
            uint32_t slot  = guest_call(cpu, 0x100930ACu, arr, (uint32_t)i, 0, 0);
            uint32_t entry = mem_r32(slot);
            guest_free(mem_r32(entry + 0x0Cu));
            guest_free(mem_r32(entry + 0x10u));
            guest_free(entry);
        }
        guest_vcall(cpu, arr, 8, 3, 0, 0);
        mem_w32(eng + 0x17F70u, 0);
    }
    return true;
}

/* --- CRenderer3D::SetTargetBitmap (0x1006F91C) --- */
bool decomp_rend_set_target_bitmap(Cpu *cpu) {
    uint32_t rend = cpu->r[0];
    uint32_t bmp  = mem_r32(cpu->r[1]);
    mem_w32(rend + 0x270u, bmp);
    if (!bmp) return true;
    mem_w32(rend + 0x274u, guest_call(cpu, 0x10093A1Cu, bmp, 0, 0, 0));
    uint32_t sz_box = guest_alloc(8);
    guest_call(cpu, 0x10093A0Cu, sz_box, bmp, 0, 0);
    uint32_t w = mem_r32(sz_box);
    guest_free(sz_box);
    mem_w32(rend + 0x278u, w);
    mem_w32(rend + 0x27Cu, w * 2u);
    uint32_t dev = guest_call(cpu, 0x1009398Cu, bmp, 0, 0, 0);
    mem_w32(rend + 0x280u, dev);
    guest_call(cpu, 0x1009397Cu, dev, rend + 0x284u, 0, 0);
    return true;
}
