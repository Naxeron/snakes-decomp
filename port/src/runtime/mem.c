#include "mem.h"
#include "rodata_synth.h"

uint8_t *g_code_mem = NULL;
uint32_t g_code_size = 0;
uint8_t *g_ram_mem = NULL;

static uint32_t s_static_ptr = GUEST_STATIC_BASE + 0x100;

/*
 * O(1) Segregated Free-List + Bidirectional Coalescing Guest Heap Allocator
 *
 * Covers [GUEST_HEAP_BASE .. GUEST_HEAP_END) inside g_ram_mem.
 * Every block has a 16-byte header (8-byte aligned payload, minimum 16 bytes)
 * storing its payload size and physically preceding block offset so free()
 * coalesces with both neighbors in O(1).
 *
 * Free blocks store doubly-linked bin pointers in the first 8 bytes of payload
 * and are indexed into 32 size-class bins with a 32-bit occupancy bitmask for
 * single-instruction best-fit bin lookup.
 */
#define HEAP_START_OFF (GUEST_HEAP_BASE - GUEST_RAM_BASE)
#define HEAP_END_OFF   (GUEST_HEAP_END  - GUEST_RAM_BASE)
#define HEAP_MAGIC     0x534E4B40u /* upper 31 bits; bit 0 = is_free */
#define HEAP_MAGIC_MSK 0xFFFFFFFEu
#define HEAP_FREE_BIT  0x00000001u
#define HEAP_GUARD     0x4850424Cu /* 'HPBL' */
#define MIN_PAYLOAD    16u
#define NUM_BINS       32

typedef struct HeapHdr {
    uint32_t size;      /* payload size (8-byte aligned, >= MIN_PAYLOAD) */
    uint32_t prev_off;  /* offset of physically previous block, or 0 */
    uint32_t flags;     /* HEAP_MAGIC | (is_free ? 1 : 0) */
    uint32_t guard;     /* HEAP_GUARD */
} HeapHdr;

typedef struct FreeLinks {
    uint32_t prev_free; /* offset in bin, or 0 */
    uint32_t next_free; /* offset in bin, or 0 */
} FreeLinks;

_Static_assert(sizeof(HeapHdr) == 16, "HeapHdr must be 16 bytes");
_Static_assert(sizeof(FreeLinks) <= MIN_PAYLOAD, "FreeLinks must fit in MIN_PAYLOAD");

static uint32_t s_free_bins[NUM_BINS];
static uint32_t s_bin_mask = 0;

static inline HeapHdr *hdr_at(uint32_t off) {
    return (HeapHdr *)(g_ram_mem + off);
}

static inline FreeLinks *links_at(uint32_t off) {
    return (FreeLinks *)(g_ram_mem + off + sizeof(HeapHdr));
}

static inline bool hdr_valid(const HeapHdr *h) {
    return ((h->flags & HEAP_MAGIC_MSK) == HEAP_MAGIC) && (h->guard == HEAP_GUARD);
}

static inline bool hdr_is_free(const HeapHdr *h) {
    return (h->flags & HEAP_FREE_BIT) != 0;
}

/* Map block payload size (>= 16) -> bin index [0 .. 31]:
 *   Bins  0..15: 16..256 bytes in 16-byte steps (bin b holds [16*(b+1) .. 16*(b+1)+15])
 *   Bins 16..31: log2 buckets starting at 256..511 -> bin 16, 512..1023 -> bin 17, ...
 */
static inline int size_to_bin(uint32_t sz) {
    if (sz < 256u) {
        int b = (int)((sz - 16u) >> 4);
        if (b < 0) b = 0;
        if (b > 15) b = 15;
        return b;
    }
    int b = 16;
    uint32_t v = sz >> 9; /* >= 256 -> v=0 -> bin 16; >= 512 -> v=1 -> bin 17 */
    while (v > 0 && b < NUM_BINS - 1) {
        v >>= 1;
        b++;
    }
    return b;
}

static inline int ctz32(uint32_t x) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_ctz(x);
#else
    int n = 0;
    while ((x & 1u) == 0u) { x >>= 1; n++; }
    return n;
#endif
}

static inline void bin_insert(uint32_t off) {
    HeapHdr *h = hdr_at(off);
    int b = size_to_bin(h->size);
    uint32_t head = s_free_bins[b];
    FreeLinks *ln = links_at(off);
    ln->prev_free = 0;
    ln->next_free = head;
    if (head) {
        links_at(head)->prev_free = off;
    }
    s_free_bins[b] = off;
    s_bin_mask |= (1u << b);
}

static inline void bin_remove(uint32_t off) {
    HeapHdr *h = hdr_at(off);
    int b = size_to_bin(h->size);
    FreeLinks *ln = links_at(off);
    uint32_t p = ln->prev_free;
    uint32_t n = ln->next_free;
    if (p) {
        links_at(p)->next_free = n;
    } else {
        s_free_bins[b] = n;
        if (n == 0) {
            s_bin_mask &= ~(1u << b);
        }
    }
    if (n) {
        links_at(n)->prev_free = p;
    }
    ln->prev_free = 0;
    ln->next_free = 0;
}

bool mem_init(const char *app_path) {
    mem_shutdown();
    s_static_ptr = GUEST_STATIC_BASE + 0x100;
    memset(s_free_bins, 0, sizeof(s_free_bins));
    s_bin_mask = 0;

    bool loaded_native_app = false;
    if (app_path && app_path[0]) {
        FILE *f = fopen(app_path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long fsize = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (fsize > 0x80) {
                uint8_t *raw = (uint8_t *)malloc((size_t)fsize);
                if (raw && fread(raw, 1, (size_t)fsize, f) == (size_t)fsize) {
                    /* Parse E32ImageHeader: code_size at 0x30, text_size at 0x60, code_offset at 0x64 */
                    uint32_t code_size = 0, text_size = 0, code_off = 0, comp_type = 0;
                    memcpy(&comp_type, raw + 0x1C, 4);
                    memcpy(&code_size, raw + 0x30, 4);
                    memcpy(&text_size, raw + 0x60, 4);
                    memcpy(&code_off,  raw + 0x64, 4);

                    if (comp_type == 0 && code_size == SYNTH_CODE_SIZE &&
                        text_size == SYNTH_TEXT_SIZE &&
                        (uint64_t)code_off + (uint64_t)code_size <= (uint64_t)fsize) {
                        g_code_size = code_size;
                        g_code_mem = (uint8_t *)calloc(1, code_size + 4096);
                        if (g_code_mem) {
                            memcpy(g_code_mem, raw + code_off, code_size);
                            /* Patch IAT at text_size: entry i -> HLE_THUNK_BASE + i * 4 */
                            uint32_t iat_pos = text_size;
                            int idx = 0;
                            while (iat_pos + 4 <= code_size) {
                                uint32_t ord;
                                memcpy(&ord, g_code_mem + iat_pos, 4);
                                if (ord == 0) break;
                                uint32_t thunk = HLE_THUNK_BASE + (uint32_t)(idx * 4);
                                memcpy(g_code_mem + iat_pos, &thunk, 4);
                                iat_pos += 4;
                                idx++;
                            }
                            fprintf(stderr, "[MEM] loaded %s: code_size=0x%X, patched %d IAT entries\n",
                                    app_path, code_size, idx);
                            loaded_native_app = true;
                        }
                    }
                }
                free(raw);
            }
            fclose(f);
        }
    }

    if (!loaded_native_app) {
        g_code_size = SYNTH_CODE_SIZE;
        g_code_mem = (uint8_t *)calloc(1, g_code_size + 4096);
        if (!g_code_mem) return false;
        rodata_synth_populate(g_code_mem, g_code_size);
        fprintf(stderr, "[MEM] initialized synthetic rodata/vtable table (no 6r45_1.app required)\n");
    }

    g_ram_mem = (uint8_t *)calloc(1, GUEST_RAM_SIZE);
    if (!g_ram_mem) return false;

    /* Initialize single free block covering GUEST_HEAP_BASE..GUEST_HEAP_END */
    HeapHdr *h = hdr_at(HEAP_START_OFF);
    h->size     = (HEAP_END_OFF - HEAP_START_OFF) - (uint32_t)sizeof(HeapHdr);
    h->prev_off = 0;
    h->flags    = HEAP_MAGIC | HEAP_FREE_BIT;
    h->guard    = HEAP_GUARD;
    bin_insert(HEAP_START_OFF);
    return true;
}

void mem_shutdown(void) {
    free(g_code_mem);
    free(g_ram_mem);
    g_code_mem = NULL;
    g_ram_mem = NULL;
    g_code_size = 0;
    s_static_ptr = GUEST_STATIC_BASE + 0x100;
    memset(s_free_bins, 0, sizeof(s_free_bins));
    s_bin_mask = 0;
}

uint32_t guest_static_alloc(uint32_t size) {
    size = (size + 7u) & ~7u;
    if (s_static_ptr + size >= GUEST_HEAP_BASE) {
        SNAKES_FATAL("[MEM FATAL] static region exhausted\n");
        abort();
    }
    uint32_t addr = s_static_ptr;
    s_static_ptr += size;
    memset(g_ram_mem + (addr - GUEST_RAM_BASE), 0, size);
    return addr;
}

uint32_t guest_alloc(uint32_t size) {
    if (size < MIN_PAYLOAD) size = MIN_PAYLOAD;
    size = (size + 7u) & ~7u;

    int start_bin = size_to_bin(size);
    uint32_t chosen = 0;

    /* 1. Check same-class bin (bounded scan for tight fit) */
    uint32_t cur = s_free_bins[start_bin];
    int steps = 0;
    while (cur && steps < 16) {
        HeapHdr *h = hdr_at(cur);
        if (!hdr_valid(h)) {
            SNAKES_FATAL("[HEAP CORRUPT] at off=0x%X\n", cur);
            abort();
        }
        if (h->size >= size) {
            chosen = cur;
            break;
        }
        cur = links_at(cur)->next_free;
        steps++;
    }

    /* 2. Single-instruction lookup of smallest larger non-empty bin (guaranteed >= size) */
    if (!chosen && start_bin + 1 < NUM_BINS) {
        uint32_t higher = s_bin_mask & (~0u << (start_bin + 1));
        if (higher) {
            int b = ctz32(higher);
            chosen = s_free_bins[b];
        }
    }

    /* 3. Fallback: scan remaining entries in start_bin if steps limit hit */
    if (!chosen) {
        while (cur) {
            HeapHdr *h = hdr_at(cur);
            if (!hdr_valid(h)) {
                SNAKES_FATAL("[HEAP CORRUPT] at off=0x%X\n", cur);
                abort();
            }
            if (h->size >= size) {
                chosen = cur;
                break;
            }
            cur = links_at(cur)->next_free;
        }
    }

    if (!chosen) {
        SNAKES_FATAL("[HEAP OOM] failed to alloc %u bytes\n", size);
        return 0;
    }

    HeapHdr *h = hdr_at(chosen);
    if (!hdr_valid(h)) {
        SNAKES_FATAL("[HEAP CORRUPT] at off=0x%X\n", chosen);
        abort();
    }
    bin_remove(chosen);

    /* Split remainder if large enough to form a valid free block */
    if (h->size >= size + (uint32_t)sizeof(HeapHdr) + MIN_PAYLOAD) {
        uint32_t next_phys_old = chosen + (uint32_t)sizeof(HeapHdr) + h->size;
        uint32_t split_off = chosen + (uint32_t)sizeof(HeapHdr) + size;
        HeapHdr *nh = hdr_at(split_off);
        nh->size     = h->size - size - (uint32_t)sizeof(HeapHdr);
        nh->prev_off = chosen;
        nh->flags    = HEAP_MAGIC | HEAP_FREE_BIT;
        nh->guard    = HEAP_GUARD;
        h->size      = size;
        if (next_phys_old < HEAP_END_OFF) {
            hdr_at(next_phys_old)->prev_off = split_off;
        }
        bin_insert(split_off);
    }

    h->flags = HEAP_MAGIC; /* allocated */
    return GUEST_RAM_BASE + chosen + (uint32_t)sizeof(HeapHdr);
}

uint32_t guest_alloc_zero(uint32_t size) {
    uint32_t p = guest_alloc(size);
    if (p && size) memset(mem_ptr(p), 0, size);
    return p;
}

void guest_free(uint32_t addr) {
    if (!addr) return;
    if (addr < GUEST_HEAP_BASE + sizeof(HeapHdr) || addr >= GUEST_HEAP_END) {
        /* Ignore frees of static/ROM pointers cleanly */
        return;
    }
    uint32_t off = (addr - GUEST_RAM_BASE) - (uint32_t)sizeof(HeapHdr);
    HeapHdr *h = hdr_at(off);
    if (!hdr_valid(h)) {
        fprintf(stderr, "[HEAP WARN] bad free of 0x%08X\n", addr);
        return;
    }
    if (hdr_is_free(h)) {
        return;
    }
    h->flags = HEAP_MAGIC | HEAP_FREE_BIT;

    /* Coalesce with physically next block if free */
    uint32_t next_off = off + (uint32_t)sizeof(HeapHdr) + h->size;
    if (next_off < HEAP_END_OFF) {
        HeapHdr *nh = hdr_at(next_off);
        if (hdr_valid(nh) && hdr_is_free(nh)) {
            bin_remove(next_off);
            h->size += (uint32_t)sizeof(HeapHdr) + nh->size;
            nh->flags = 0;
            nh->guard = 0;
            uint32_t after = off + (uint32_t)sizeof(HeapHdr) + h->size;
            if (after < HEAP_END_OFF) {
                hdr_at(after)->prev_off = off;
            }
        }
    }

    /* Coalesce with physically previous block if free */
    if (h->prev_off != 0) {
        uint32_t prev_off = h->prev_off;
        HeapHdr *ph = hdr_at(prev_off);
        if (hdr_valid(ph) && hdr_is_free(ph)) {
            bin_remove(prev_off);
            ph->size += (uint32_t)sizeof(HeapHdr) + h->size;
            h->flags = 0;
            h->guard = 0;
            off = prev_off;
            h = ph;
            uint32_t after = off + (uint32_t)sizeof(HeapHdr) + h->size;
            if (after < HEAP_END_OFF) {
                hdr_at(after)->prev_off = off;
            }
        }
    }

    bin_insert(off);
}

uint32_t guest_realloc(uint32_t addr, uint32_t new_size) {
    if (!addr) return guest_alloc(new_size);
    if (new_size == 0) { guest_free(addr); return 0; }
    uint32_t off = (addr - GUEST_RAM_BASE) - (uint32_t)sizeof(HeapHdr);
    HeapHdr *h = hdr_at(off);
    if (!hdr_valid(h)) {
        SNAKES_FATAL("[HEAP CORRUPT] realloc of 0x%08X\n", addr);
        abort();
    }
    if (h->size >= new_size) return addr;

    /* Try in-place expansion into immediately following free block */
    uint32_t aligned = new_size < MIN_PAYLOAD ? MIN_PAYLOAD : ((new_size + 7u) & ~7u);
    uint32_t next_off = off + (uint32_t)sizeof(HeapHdr) + h->size;
    if (next_off < HEAP_END_OFF) {
        HeapHdr *nh = hdr_at(next_off);
        if (hdr_valid(nh) && hdr_is_free(nh) &&
            h->size + (uint32_t)sizeof(HeapHdr) + nh->size >= aligned) {
            bin_remove(next_off);
            h->size += (uint32_t)sizeof(HeapHdr) + nh->size;
            nh->flags = 0;
            nh->guard = 0;
            uint32_t after = off + (uint32_t)sizeof(HeapHdr) + h->size;
            if (h->size >= aligned + (uint32_t)sizeof(HeapHdr) + MIN_PAYLOAD) {
                uint32_t split_off = off + (uint32_t)sizeof(HeapHdr) + aligned;
                HeapHdr *sh = hdr_at(split_off);
                sh->size     = h->size - aligned - (uint32_t)sizeof(HeapHdr);
                sh->prev_off = off;
                sh->flags    = HEAP_MAGIC | HEAP_FREE_BIT;
                sh->guard    = HEAP_GUARD;
                h->size      = aligned;
                if (after < HEAP_END_OFF) {
                    hdr_at(after)->prev_off = split_off;
                }
                bin_insert(split_off);
            } else if (after < HEAP_END_OFF) {
                hdr_at(after)->prev_off = off;
            }
            return addr;
        }
    }

    uint32_t np = guest_alloc(new_size);
    if (!np) return 0;
    memcpy(mem_ptr(np), mem_ptr(addr), h->size);
    guest_free(addr);
    return np;
}
