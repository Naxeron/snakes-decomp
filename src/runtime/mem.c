#include "mem.h"
#include "rodata_synth.h"

uint8_t *g_code_mem = NULL;
uint32_t g_code_size = 0;
uint8_t *g_ram_mem = NULL;

static uint32_t s_static_ptr = GUEST_STATIC_BASE + 0x100;

/* Simple coalescing free-list heap allocator inside guest RAM */
typedef struct HeapHdr {
    uint32_t size;      /* payload size (8-byte aligned) */
    uint32_t is_free;
    uint32_t next_off;  /* offset from GUEST_RAM_BASE, 0 = end */
    uint32_t magic;
} HeapHdr;

#define HEAP_MAGIC 0x534E4B48u /* 'SNKH' */
static uint32_t s_heap_head = 0;

bool mem_init(const char *app_path) {
    mem_shutdown();
    s_static_ptr = GUEST_STATIC_BASE + 0x100;
    s_heap_head = 0;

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
    s_heap_head = GUEST_HEAP_BASE - GUEST_RAM_BASE;
    HeapHdr *h = (HeapHdr *)(g_ram_mem + s_heap_head);
    h->size = (GUEST_HEAP_END - GUEST_HEAP_BASE) - (uint32_t)sizeof(HeapHdr);
    h->is_free = 1;
    h->next_off = 0;
    h->magic = HEAP_MAGIC;
    return true;
}

void mem_shutdown(void) {
    free(g_code_mem);
    free(g_ram_mem);
    g_code_mem = NULL;
    g_ram_mem = NULL;
    g_code_size = 0;
    s_static_ptr = GUEST_STATIC_BASE + 0x100;
    s_heap_head = 0;
}

uint32_t guest_static_alloc(uint32_t size) {
    size = (size + 7u) & ~7u;
    if (s_static_ptr + size >= GUEST_HEAP_BASE) {
        fprintf(stderr, "[MEM FATAL] static region exhausted\n");
        abort();
    }
    uint32_t addr = s_static_ptr;
    s_static_ptr += size;
    memset(g_ram_mem + (addr - GUEST_RAM_BASE), 0, size);
    return addr;
}

uint32_t guest_alloc(uint32_t size) {
    if (size == 0) size = 8;
    size = (size + 7u) & ~7u;

    uint32_t off = s_heap_head;
    while (off) {
        HeapHdr *h = (HeapHdr *)(g_ram_mem + off);
        if (h->magic != HEAP_MAGIC) {
            fprintf(stderr, "[HEAP CORRUPT] at off=0x%X\n", off);
            abort();
        }
        /* Coalesce adjacent free blocks */
        while (h->is_free && h->next_off) {
            HeapHdr *nxt = (HeapHdr *)(g_ram_mem + h->next_off);
            if (!nxt->is_free) break;
            h->size += (uint32_t)sizeof(HeapHdr) + nxt->size;
            h->next_off = nxt->next_off;
        }
        if (h->is_free && h->size >= size) {
            if (h->size >= size + (uint32_t)sizeof(HeapHdr) + 16u) {
                uint32_t split_off = off + (uint32_t)sizeof(HeapHdr) + size;
                HeapHdr *nh = (HeapHdr *)(g_ram_mem + split_off);
                nh->size = h->size - size - (uint32_t)sizeof(HeapHdr);
                nh->is_free = 1;
                nh->next_off = h->next_off;
                nh->magic = HEAP_MAGIC;
                h->size = size;
                h->next_off = split_off;
            }
            h->is_free = 0;
            return GUEST_RAM_BASE + off + (uint32_t)sizeof(HeapHdr);
        }
        off = h->next_off;
    }
    fprintf(stderr, "[HEAP OOM] failed to alloc %u bytes\n", size);
    return 0;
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
    HeapHdr *h = (HeapHdr *)(g_ram_mem + off);
    if (h->magic != HEAP_MAGIC) {
        fprintf(stderr, "[HEAP WARN] bad free of 0x%08X\n", addr);
        return;
    }
    h->is_free = 1;
}

uint32_t guest_realloc(uint32_t addr, uint32_t new_size) {
    if (!addr) return guest_alloc(new_size);
    if (new_size == 0) { guest_free(addr); return 0; }
    uint32_t off = (addr - GUEST_RAM_BASE) - (uint32_t)sizeof(HeapHdr);
    HeapHdr *h = (HeapHdr *)(g_ram_mem + off);
    if (h->magic != HEAP_MAGIC) {
        fprintf(stderr, "[HEAP CORRUPT] realloc of 0x%08X\n", addr);
        abort();
    }
    if (h->size >= new_size) return addr;
    uint32_t np = guest_alloc(new_size);
    if (!np) return 0;
    memcpy(mem_ptr(np), mem_ptr(addr), h->size);
    guest_free(addr);
    return np;
}
