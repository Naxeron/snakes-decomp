/*
 * Minimal Zero-Dependency ISO/IEC 18004 QR Code Encoder (Versions 1..6, ECC M)
 *
 * Designed for encoding local LAN share URLs (e.g. "http://192.168.1.42:26455")
 * into crisp, phone-scannable QR codes with 15% Reed-Solomon error correction.
 */
#include "qr_encode.h"

#include <stdlib.h>
#include <string.h>

typedef struct QrVerSpec {
    int version;
    int size;
    int total_cw;
    int data_cw;
    int ec_cw_per_block;
    int num_blocks;
    int byte_cap;
    int align_pos; /* 0 for V1; single alignment center (pos, pos) for V2..V6 */
} QrVerSpec;

/* ISO/IEC 18004 Table 9 — ECC Level M (all blocks uniform for V1..V6) */
static const QrVerSpec k_specs[6] = {
    { 1, 21,  26,  16, 10, 1,  14,  0 },
    { 2, 25,  44,  28, 16, 1,  26, 18 },
    { 3, 29,  70,  44, 26, 1,  42, 22 },
    { 4, 33, 100,  64, 18, 2,  62, 26 },
    { 5, 37, 134,  86, 24, 2,  84, 30 },
    { 6, 41, 172, 108, 16, 4, 106, 34 },
};

/* ================= GF(256) Reed-Solomon (poly 0x11D) ================= */

static uint8_t gf_mul(uint8_t a, uint8_t b) {
    uint8_t res = 0;
    for (int i = 0; i < 8; i++) {
        if (b & 1u) res ^= a;
        bool hi = (a & 0x80u) != 0;
        a <<= 1;
        if (hi) a ^= 0x1Du;
        b >>= 1;
    }
    return res;
}

static void rs_compute_divisor(int degree, uint8_t *out) {
    memset(out, 0, (size_t)degree);
    out[degree - 1] = 1u;
    uint8_t root = 1u;
    for (int i = 0; i < degree; i++) {
        for (int j = 0; j < degree; j++) {
            out[j] = gf_mul(out[j], root);
            if (j + 1 < degree) {
                out[j] ^= out[j + 1];
            }
        }
        root = gf_mul(root, 0x02u);
    }
}

static void rs_compute_remainder(const uint8_t *data, int data_len,
                                 const uint8_t *divisor, int degree,
                                 uint8_t *out) {
    memset(out, 0, (size_t)degree);
    for (int i = 0; i < data_len; i++) {
        uint8_t factor = (uint8_t)(data[i] ^ out[0]);
        memmove(out, out + 1, (size_t)(degree - 1));
        out[degree - 1] = 0u;
        for (int j = 0; j < degree; j++) {
            out[j] ^= gf_mul(divisor[j], factor);
        }
    }
}

/* ================= Bit Buffer Helper ================= */

typedef struct BitBuf {
    uint8_t bytes[180];
    int     bit_len;
} BitBuf;

static void bb_append(BitBuf *bb, uint32_t val, int nbits) {
    for (int i = nbits - 1; i >= 0; i--) {
        int byte_idx = bb->bit_len >> 3;
        int bit_pos  = 7 - (bb->bit_len & 7);
        if ((val >> i) & 1u) {
            bb->bytes[byte_idx] |= (uint8_t)(1u << bit_pos);
        }
        bb->bit_len++;
    }
}

/* ================= Function Pattern Placement ================= */

static void set_func(uint8_t *mods, uint8_t *is_func, int size, int x, int y, bool dark) {
    if (x < 0 || y < 0 || x >= size || y >= size) return;
    mods[y * size + x]    = dark ? 1u : 0u;
    is_func[y * size + x] = 1u;
}

static void draw_finder(uint8_t *mods, uint8_t *is_func, int size, int cx, int cy) {
    for (int dy = -4; dy <= 4; dy++) {
        for (int dx = -4; dx <= 4; dx++) {
            int adx = dx < 0 ? -dx : dx;
            int ady = dy < 0 ? -dy : dy;
            int dist = adx > ady ? adx : ady;
            bool dark = (dist != 2 && dist != 4);
            set_func(mods, is_func, size, cx + dx, cy + dy, dark);
        }
    }
}

static void draw_alignment(uint8_t *mods, uint8_t *is_func, int size, int cx, int cy) {
    for (int dy = -2; dy <= 2; dy++) {
        for (int dx = -2; dx <= 2; dx++) {
            int adx = dx < 0 ? -dx : dx;
            int ady = dy < 0 ? -dy : dy;
            int dist = adx > ady ? adx : ady;
            set_func(mods, is_func, size, cx + dx, cy + dy, dist != 1);
        }
    }
}

static void draw_format_bits(uint8_t *mods, uint8_t *is_func, int size, int ec_fmt_bits, int mask) {
    int data = (ec_fmt_bits << 3) | (mask & 7);
    int rem  = data;
    for (int i = 0; i < 10; i++) {
        rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    }
    int bits = ((data << 10) | rem) ^ 0x5412;

    /* Copy 1: around top-left finder (bit 14 at (0,8) .. bit 0 at (8,0)) */
    static const int k_tl_x[15] = { 8, 8, 8, 8, 8, 8, 8, 8, 7, 5, 4, 3, 2, 1, 0 };
    static const int k_tl_y[15] = { 0, 1, 2, 3, 4, 5, 7, 8, 8, 8, 8, 8, 8, 8, 8 };
    for (int i = 0; i < 15; i++) {
        bool dark = ((bits >> i) & 1) != 0;
        set_func(mods, is_func, size, k_tl_x[i], k_tl_y[i], dark);
    }

    /* Copy 2: bottom-left vertical strip (bits 14..8) & top-right horizontal strip (bits 7..0) */
    for (int i = 0; i < 8; i++) {
        bool dark = ((bits >> i) & 1) != 0;
        set_func(mods, is_func, size, size - 1 - i, 8, dark);
    }
    for (int i = 8; i < 15; i++) {
        bool dark = ((bits >> i) & 1) != 0;
        set_func(mods, is_func, size, 8, size - 15 + i, dark);
    }

    /* Always-dark module at (8, size - 8) */
    set_func(mods, is_func, size, 8, size - 8, true);
}

static void draw_function_patterns(uint8_t *mods, uint8_t *is_func, const QrVerSpec *sp) {
    int sz = sp->size;
    memset(mods, 0, (size_t)(sz * sz));
    memset(is_func, 0, (size_t)(sz * sz));

    /* Timing patterns */
    for (int i = 0; i < sz; i++) {
        set_func(mods, is_func, sz, 6, i, (i & 1) == 0);
        set_func(mods, is_func, sz, i, 6, (i & 1) == 0);
    }

    /* Three finder patterns (+ white separators) */
    draw_finder(mods, is_func, sz, 3, 3);
    draw_finder(mods, is_func, sz, sz - 4, 3);
    draw_finder(mods, is_func, sz, 3, sz - 4);

    /* Alignment pattern for V2..V6 */
    if (sp->align_pos > 0) {
        draw_alignment(mods, is_func, sz, sp->align_pos, sp->align_pos);
    }

    /* Reserve format info modules with dummy mask 0 (overwritten per mask) */
    draw_format_bits(mods, is_func, sz, 0, 0);
}

static void draw_codewords(uint8_t *mods, const uint8_t *is_func, int size,
                           const uint8_t *cw, int cw_len) {
    int bit_idx = 0;
    int total_bits = cw_len * 8;
    int dir = -1; /* start going upward */

    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int step = 0; step < size; step++) {
            int y = (dir < 0) ? (size - 1 - step) : step;
            for (int j = 0; j < 2; j++) {
                int x = right - j;
                if (is_func[y * size + x]) continue;
                bool dark = false;
                if (bit_idx < total_bits) {
                    dark = ((cw[bit_idx >> 3] >> (7 - (bit_idx & 7))) & 1u) != 0;
                    bit_idx++;
                }
                mods[y * size + x] = dark ? 1u : 0u;
            }
        }
        dir = -dir;
    }
}

/* ================= Masking & ISO/IEC 18004 Penalty Scoring ================= */

static bool mask_cond(int mask, int x, int y) {
    switch (mask) {
        case 0: return ((x + y) % 2) == 0;
        case 1: return (y % 2) == 0;
        case 2: return (x % 3) == 0;
        case 3: return ((x + y) % 3) == 0;
        case 4: return (((y / 2) + (x / 3)) % 2) == 0;
        case 5: return (((x * y) % 2) + ((x * y) % 3)) == 0;
        case 6: return ((((x * y) % 2) + ((x * y) % 3)) % 2) == 0;
        case 7: return ((((x + y) % 2) + ((x * y) % 3)) % 2) == 0;
        default: return false;
    }
}

static void apply_mask(const uint8_t *base, const uint8_t *is_func, int size, int mask, uint8_t *dst) {
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int idx = y * size + x;
            uint8_t v = base[idx];
            if (!is_func[idx] && mask_cond(mask, x, y)) {
                v ^= 1u;
            }
            dst[idx] = v;
        }
    }
}

static int finder_penalty_run(const uint8_t *line, int len) {
    /* ISO/IEC 18004 N3: 1:1:3:1:1 with 4 light modules on either side */
    static const uint8_t pat_a[11] = { 1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0 };
    static const uint8_t pat_b[11] = { 0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1 };
    int score = 0;
    for (int i = 0; i + 11 <= len; i++) {
        if (memcmp(line + i, pat_a, 11) == 0 || memcmp(line + i, pat_b, 11) == 0) {
            score += 40;
        }
    }
    return score;
}

static int evaluate_penalty(const uint8_t *mods, int size) {
    int penalty = 0;
    uint8_t line[SNAKES_QR_MAX_SIZE];

    /* N1 (runs >= 5) + N3 (finder-like patterns) along rows */
    for (int y = 0; y < size; y++) {
        int run_col = mods[y * size];
        int run_len = 1;
        line[0] = (uint8_t)run_col;
        for (int x = 1; x < size; x++) {
            int c = mods[y * size + x];
            line[x] = (uint8_t)c;
            if (c == run_col) {
                run_len++;
                if (run_len == 5) penalty += 3;
                else if (run_len > 5) penalty += 1;
            } else {
                run_col = c;
                run_len = 1;
            }
        }
        penalty += finder_penalty_run(line, size);
    }

    /* N1 + N3 along columns */
    for (int x = 0; x < size; x++) {
        int run_col = mods[x];
        int run_len = 1;
        line[0] = (uint8_t)run_col;
        for (int y = 1; y < size; y++) {
            int c = mods[y * size + x];
            line[y] = (uint8_t)c;
            if (c == run_col) {
                run_len++;
                if (run_len == 5) penalty += 3;
                else if (run_len > 5) penalty += 1;
            } else {
                run_col = c;
                run_len = 1;
            }
        }
        penalty += finder_penalty_run(line, size);
    }

    /* N2: 2x2 same-color blocks */
    for (int y = 0; y < size - 1; y++) {
        for (int x = 0; x < size - 1; x++) {
            uint8_t c = mods[y * size + x];
            if (c == mods[y * size + x + 1] &&
                c == mods[(y + 1) * size + x] &&
                c == mods[(y + 1) * size + x + 1]) {
                penalty += 3;
            }
        }
    }

    /* N4: dark/light balance */
    int dark = 0;
    int total = size * size;
    for (int i = 0; i < total; i++) dark += mods[i];
    int k = (abs(dark * 20 - total * 10) + total - 1) / total - 1;
    if (k < 0) k = 0;
    penalty += k * 10;

    return penalty;
}

/* ================= Public Entry Point ================= */

bool snakes_qr_encode_text(const char *text, SnakesQrCode *out) {
    if (!text || !out) return false;
    size_t len = strlen(text);
    if (len == 0u || len > 106u) return false;

    const QrVerSpec *sp = NULL;
    for (int i = 0; i < 6; i++) {
        if ((int)len <= k_specs[i].byte_cap) {
            sp = &k_specs[i];
            break;
        }
    }
    if (!sp) return false;

    /* 1. Encode Byte-mode data stream */
    BitBuf bb;
    memset(&bb, 0, sizeof(bb));
    bb_append(&bb, 0x4u, 4);                /* Mode: Byte (0100) */
    bb_append(&bb, (uint32_t)len, 8);       /* Character count (8 bits for V1..V9) */
    for (size_t i = 0; i < len; i++) {
        bb_append(&bb, (uint8_t)text[i], 8);
    }

    int data_bits = sp->data_cw * 8;
    int term = data_bits - bb.bit_len;
    if (term > 4) term = 4;
    if (term > 0) bb_append(&bb, 0u, term);

    int pad_zero = (8 - (bb.bit_len & 7)) & 7;
    if (pad_zero > 0) bb_append(&bb, 0u, pad_zero);

    uint8_t pad_byte = 0xECu;
    while (bb.bit_len < data_bits) {
        bb_append(&bb, pad_byte, 8);
        pad_byte = (pad_byte == 0xECu) ? 0x11u : 0xECu;
    }

    /* 2. Reed-Solomon ECC & Block Interleaving (all V1..V6 ECC-M blocks are equal length) */
    int nb = sp->num_blocks;
    int dcw_b = sp->data_cw / nb;
    int ecw_b = sp->ec_cw_per_block;

    uint8_t divisor[32];
    rs_compute_divisor(ecw_b, divisor);

    uint8_t ec_blocks[4][32];
    for (int b = 0; b < nb; b++) {
        rs_compute_remainder(bb.bytes + b * dcw_b, dcw_b, divisor, ecw_b, ec_blocks[b]);
    }

    uint8_t final_cw[180];
    int pos = 0;
    for (int i = 0; i < dcw_b; i++) {
        for (int b = 0; b < nb; b++) {
            final_cw[pos++] = bb.bytes[b * dcw_b + i];
        }
    }
    for (int i = 0; i < ecw_b; i++) {
        for (int b = 0; b < nb; b++) {
            final_cw[pos++] = ec_blocks[b][i];
        }
    }

    /* 3. Build unmasked matrix & pick lowest-penalty mask (0..7) */
    int sz = sp->size;
    uint8_t base_mods[SNAKES_QR_MAX_SIZE * SNAKES_QR_MAX_SIZE];
    uint8_t is_func[SNAKES_QR_MAX_SIZE * SNAKES_QR_MAX_SIZE];
    uint8_t trial[SNAKES_QR_MAX_SIZE * SNAKES_QR_MAX_SIZE];

    draw_function_patterns(base_mods, is_func, sp);
    draw_codewords(base_mods, is_func, sz, final_cw, pos);

    int best_mask = 0;
    int best_pen  = 0x7FFFFFFF;
    for (int m = 0; m < 8; m++) {
        apply_mask(base_mods, is_func, sz, m, trial);
        draw_format_bits(trial, is_func, sz, 0 /* ECC M = 00 */, m);
        int pen = evaluate_penalty(trial, sz);
        if (pen < best_pen) {
            best_pen = pen;
            best_mask = m;
            memcpy(out->modules, trial, (size_t)(sz * sz));
        }
    }

    (void)best_mask;
    out->size = sz;
    return true;
}
