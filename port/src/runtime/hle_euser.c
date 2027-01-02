#include "hle.h"
#include "hooks.h"
#include "i18n.h"
#include "interp.h"
#include "symbian.h"
#include <math.h>
#include <ctype.h>
#include <stdarg.h>
#include <time.h>

/* IEEE-754 float <-> uint32 helpers */
static inline float u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static inline uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* Symbian GCC 2.9x FPA double: hi word first (r0 / addr+0), lo word second (r1 / addr+4) */
static inline double fpa_to_d(uint32_t hi, uint32_t lo) {
    uint64_t u = ((uint64_t)hi << 32) | (uint64_t)lo;
    double d;
    memcpy(&d, &u, 8);
    return d;
}
static inline void d_to_fpa(double d, uint32_t *hi, uint32_t *lo) {
    uint64_t u;
    memcpy(&u, &d, 8);
    *hi = (uint32_t)(u >> 32);
    *lo = (uint32_t)(u & 0xFFFFFFFFu);
}

/* Simple wildcard match for Symbian TDesC16::Match ('*' and '?') */
static int symbian_match16(uint32_t s_addr, uint32_t s_len, uint32_t p_addr, uint32_t p_len) {
    /* Returns index of match or KErrNotFound (-1) */
    uint32_t si = 0, pi = 0, star_p = 0xFFFFFFFFu, star_s = 0;
    while (si < s_len) {
        if (pi < p_len && (mem_r16(p_addr + pi * 2) == '?' ||
                           mem_r16(p_addr + pi * 2) == mem_r16(s_addr + si * 2))) {
            si++; pi++;
        } else if (pi < p_len && mem_r16(p_addr + pi * 2) == '*') {
            star_p = pi++;
            star_s = si;
        } else if (star_p != 0xFFFFFFFFu) {
            pi = star_p + 1;
            si = ++star_s;
        } else {
            return KErrNotFound;
        }
    }
    while (pi < p_len && mem_r16(p_addr + pi * 2) == '*') pi++;
    return (pi == p_len) ? 0 : KErrNotFound;
}

/* Symbian RArrayBase layout (24 bytes):
   +0: iCount, +4: iEntries, +8: iEntrySize, +12: iKeyOffset, +16: iAllocated, +20: iGranularity */
static void rarray_ensure(uint32_t arr, uint32_t needed) {
    uint32_t alloc = mem_r32(arr + 16);
    if (needed <= alloc) return;
    uint32_t gran = mem_r32(arr + 20);
    if (gran == 0) gran = 8;
    uint32_t new_alloc = alloc ? alloc * 2 : gran;
    if (new_alloc < needed) new_alloc = needed + gran;
    uint32_t esz = mem_r32(arr + 8);
    if (esz == 0) esz = 4;
    uint32_t old_buf = mem_r32(arr + 4);
    uint32_t new_buf = guest_realloc(old_buf, new_alloc * esz);
    mem_w32(arr + 4, new_buf);
    mem_w32(arr + 16, new_alloc);
}

/* Symbian RPointerArrayBase layout (16 bytes):
   +0: iCount, +4: iEntries, +8: iAllocated, +12: iGranularity */
static void rptrarray_ensure(uint32_t arr, uint32_t needed) {
    uint32_t alloc = mem_r32(arr + 8);
    if (needed <= alloc) return;
    uint32_t gran = mem_r32(arr + 12);
    if (gran == 0) gran = 8;
    uint32_t new_alloc = alloc ? alloc * 2 : gran;
    if (new_alloc < needed) new_alloc = needed + gran;
    uint32_t old_buf = mem_r32(arr + 4);
    uint32_t new_buf = guest_realloc(old_buf, new_alloc * 4u);
    mem_w32(arr + 4, new_buf);
    mem_w32(arr + 8, new_alloc);
}

/* CBufFlat / CBufBase layout:
   +0: vptr
   +4: TInt iSize
   +8: TInt iExpandSize
   +12: TInt iMaxSize
   +16: TUint8* iBuf (or HBufC8*) -> let's store direct guest buffer ptr at +16 and vptr at +0! */
static uint32_t s_cbuf_vtbl = 0;
static void thunk_cbuf_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t self = cpu->r[0];
    uint32_t flags = cpu->r[1];
    uint32_t buf = mem_r32(self + 16);
    if (buf) guest_free(buf);
    mem_w32(self + 16, 0);
    if (flags & 1) guest_free(self);
}
static void thunk_cbuf_compress(Cpu *cpu, void *ctx) { (void)cpu; (void)ctx; }
static void thunk_cbuf_ptr(Cpu *cpu, void *ctx) {
    /* TPtr8 Ptr(TInt aPos) -> hidden ret in r0, this in r1, pos in r2 */
    (void)ctx;
    uint32_t ret = cpu->r[0], self = cpu->r[1], pos = cpu->r[2];
    uint32_t sz = mem_r32(self + 4);
    uint32_t buf = mem_r32(self + 16);
    uint32_t rem = (pos < sz) ? (sz - pos) : 0;
    mem_w32(ret + 0, (DES_PTR << 28) | rem);
    mem_w32(ret + 4, rem);
    mem_w32(ret + 8, buf + pos);
    cpu->r[0] = ret;
}
static void thunk_cbuf_backptr(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t ret = cpu->r[0], self = cpu->r[1], pos = cpu->r[2];
    uint32_t buf = mem_r32(self + 16);
    mem_w32(ret + 0, (DES_PTR << 28) | pos);
    mem_w32(ret + 4, pos);
    mem_w32(ret + 8, buf);
    cpu->r[0] = ret;
}
static void thunk_cbuf_doinsertl(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t self = cpu->r[0], pos = cpu->r[1], data = cpu->r[2], len = cpu->r[3];
    uint32_t sz = mem_r32(self + 4);
    uint32_t maxs = mem_r32(self + 12);
    uint32_t buf = mem_r32(self + 16);
    if (sz + len > maxs) {
        uint32_t gran = mem_r32(self + 8);
        if (gran < 64) gran = 64;
        uint32_t nm = sz + len + gran;
        buf = guest_realloc(buf, nm);
        mem_w32(self + 16, buf);
        mem_w32(self + 12, nm);
    }
    if (pos < sz) {
        memmove(mem_ptr(buf + pos + len), mem_ptr(buf + pos), sz - pos);
    }
    if (data && len) memcpy(mem_ptr(buf + pos), mem_ptr(data), len);
    mem_w32(self + 4, sz + len);
}
static void thunk_cbuf_delete(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t self = cpu->r[0], pos = cpu->r[1], len = cpu->r[2];
    uint32_t sz = mem_r32(self + 4);
    uint32_t buf = mem_r32(self + 16);
    if (pos + len < sz) {
        memmove(mem_ptr(buf + pos), mem_ptr(buf + pos + len), sz - (pos + len));
    }
    mem_w32(self + 4, (sz > len) ? (sz - len) : 0);
}
static uint32_t get_cbuf_vtbl(void) {
    if (!s_cbuf_vtbl) {
        s_cbuf_vtbl = guest_static_alloc(64);
        mem_w32(s_cbuf_vtbl + 8,  hle_register_thunk("CBufFlat::~CBufFlat", thunk_cbuf_dtor, NULL));
        mem_w32(s_cbuf_vtbl + 12, hle_register_thunk("CBufFlat::Compress", thunk_cbuf_compress, NULL));
        mem_w32(s_cbuf_vtbl + 16, hle_register_thunk("CBufFlat::Delete", thunk_cbuf_delete, NULL));
        mem_w32(s_cbuf_vtbl + 20, hle_register_thunk("CBufFlat::Ptr", thunk_cbuf_ptr, NULL));
        mem_w32(s_cbuf_vtbl + 24, hle_register_thunk("CBufFlat::BackPtr", thunk_cbuf_backptr, NULL));
        mem_w32(s_cbuf_vtbl + 28, hle_register_thunk("CBufFlat::DoInsertL", thunk_cbuf_doinsertl, NULL));
    }
    return s_cbuf_vtbl;
}

/* CArrayFixBase layout:
   +0: vptr, +4: iCount, +8: iGranularity, +12: iLength (element size), +16: iBase (CBufBase*) */
static uint32_t cbuf_new_flat(uint32_t gran) {
    uint32_t obj = guest_alloc_zero(32);
    mem_w32(obj + 0, get_cbuf_vtbl());
    mem_w32(obj + 4, 0);
    mem_w32(obj + 8, gran ? gran : 64);
    mem_w32(obj + 12, 0);
    mem_w32(obj + 16, 0);
    return obj;
}

/* CPeriodic dummy vtable */
static uint32_t s_cperiodic_vtbl = 0;
static void thunk_cperiodic_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t self = cpu->r[0];
    ActiveObj *a = hle_active_find_or_add(self);
    a->armed = false;
    a->obj_addr = 0;
    if (cpu->r[1] & 1) guest_free(self);
}
static void thunk_cperiodic_noop(Cpu *cpu, void *ctx) { (void)cpu; (void)ctx; }
static uint32_t get_cperiodic_vtbl(void) {
    if (!s_cperiodic_vtbl) {
        s_cperiodic_vtbl = guest_static_alloc(32);
        mem_w32(s_cperiodic_vtbl + 8,  hle_register_thunk("CPeriodic::~CPeriodic", thunk_cperiodic_dtor, NULL));
        mem_w32(s_cperiodic_vtbl + 12, hle_register_thunk("CPeriodic::DoCancel", thunk_cperiodic_noop, NULL));
        mem_w32(s_cperiodic_vtbl + 16, hle_register_thunk("CPeriodic::RunL", thunk_cperiodic_noop, NULL));
        mem_w32(s_cperiodic_vtbl + 20, hle_register_thunk("CPeriodic::RunError", thunk_cperiodic_noop, NULL));
    }
    return s_cperiodic_vtbl;
}

void hle_euser_reset(void) {
    s_cbuf_vtbl = 0;
    s_cperiodic_vtbl = 0;
}

/* Symbian TDes8::AppendFormat helper (handles %d, %i, %u, %x, %X, %s, %S, %f, %2.2f, %+2.2f, %c, %%) */
static void do_append_format8(Cpu *cpu, uint32_t des, uint32_t fmt_des) {
    char fmt[512];
    des8_to_cstr(fmt_des, fmt, sizeof(fmt));
    char out[1024];
    size_t op = 0;
    int arg_idx = 0; /* args start at r2, r3, [sp+0], [sp+4], ... */

    /* Helper lambda via macro to read next 32-bit vararg */
    #define NEXT_ARG() (arg_idx == 0 ? (arg_idx++, cpu->r[2]) : \
                        arg_idx == 1 ? (arg_idx++, cpu->r[3]) : \
                        mem_r32(cpu->r[13] + (uint32_t)((arg_idx++ - 2) * 4)))

    for (size_t i = 0; fmt[i] && op < sizeof(out) - 1; ) {
        if (fmt[i] != '%') {
            out[op++] = fmt[i++];
            continue;
        }
        i++;
        if (fmt[i] == '%') { out[op++] = '%'; i++; continue; }
        char spec[32];
        size_t sp = 0;
        spec[sp++] = '%';
        while (fmt[i] && (strchr("-+ #0123456789.*lh", fmt[i]) != NULL) && sp < sizeof(spec) - 2) {
            spec[sp++] = fmt[i++];
        }
        char conv = fmt[i] ? fmt[i++] : '\0';
        spec[sp++] = conv;
        spec[sp] = '\0';
        char tmp[256];
        tmp[0] = '\0';
        if (conv == 'd' || conv == 'i') {
            int32_t v = (int32_t)NEXT_ARG();
            snprintf(tmp, sizeof(tmp), spec, v);
        } else if (conv == 'u' || conv == 'x' || conv == 'X' || conv == 'o') {
            uint32_t v = NEXT_ARG();
            snprintf(tmp, sizeof(tmp), spec, v);
        } else if (conv == 'c') {
            int v = (int)NEXT_ARG();
            snprintf(tmp, sizeof(tmp), "%c", v);
        } else if (conv == 's') {
            /* In Symbian TDes8::Format, %s is C string or TDesC8*? Usually %S is TDesC8*, %s is C char* */
            uint32_t p = NEXT_ARG();
            if (mem_valid(p)) snprintf(tmp, sizeof(tmp), "%s", (const char *)mem_ptr(p));
        } else if (conv == 'S') {
            uint32_t p = NEXT_ARG();
            if (mem_valid(p)) des8_to_cstr(p, tmp, sizeof(tmp));
        } else if (conv == 'f' || conv == 'e' || conv == 'g') {
            uint32_t hi = NEXT_ARG();
            uint32_t lo = NEXT_ARG();
            double d = fpa_to_d(hi, lo);
            snprintf(tmp, sizeof(tmp), spec, d);
        } else {
            (void)NEXT_ARG();
        }
        size_t tl = strlen(tmp);
        if (op + tl >= sizeof(out) - 1) tl = sizeof(out) - 1 - op;
        memcpy(out + op, tmp, tl);
        op += tl;
    }
    #undef NEXT_ARG
    out[op] = '\0';
    uint32_t cur_len = des_len(des);
    uint32_t max_len = des_maxlen(des);
    uint32_t data = des_data_addr(des);
    uint32_t add = (uint32_t)op;
    if (cur_len + add > max_len) add = (max_len > cur_len) ? (max_len - cur_len) : 0;
    if (add) memcpy(mem_ptr(data + cur_len), out, add);
    des_set_len(des, cur_len + add);
}

/* TLex8 / TLex16 layout (12 bytes):
   +0: const TText* iNext
   +4: const TText* iBuf
   +8: const TText* iEnd
   +12: const TText* iMark */

bool hle_euser(Cpu *cpu, int ord, const char *name) {
    (void)name;
    uint32_t *r = cpu->r;

    switch (ord) {
        /* 1: memset(void*, int, size_t) */
        case 1:
            if (r[2]) memset(mem_ptr(r[0]), (int)(r[1] & 0xFF), r[2]);
            return true;

        /* 2: memcpy(void*, const void*, size_t) */
        case 2:
            if (r[2]) memmove(mem_ptr(r[0]), mem_ptr(r[1]), r[2]);
            return true;

        /* 3: CBase::newL(unsigned int) */
        case 3:
        /* 1582: CBase::operator new(unsigned int) */
        case 1582: {
            uint32_t p = guest_alloc_zero(r[0]);
            if (!p && ord == 3) hle_leave(cpu, KErrNoMemory);
            r[0] = p;
            return true;
        }

        /* 1505: __builtin_new, 1507: __builtin_vec_new */
        case 1505:
        case 1507:
            r[0] = guest_alloc_zero(r[0]);
            return true;

        /* 1504: __builtin_delete, 1506: __builtin_vec_delete, 476: User::Free */
        case 1504:
        case 1506:
        case 476:
            guest_free(r[0]);
            return true;

        /* 45: User::Alloc(int), 35: User::AllocL(int), 31: User::AllocLC(int) */
        case 45:
            r[0] = guest_alloc(r[0]);
            return true;
        case 35: {
            uint32_t p = guest_alloc(r[0]);
            if (!p) hle_leave(cpu, KErrNoMemory);
            r[0] = p;
            return true;
        }
        case 31: {
            uint32_t p = guest_alloc(r[0]);
            if (!p) hle_leave(cpu, KErrNoMemory);
            cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ 1, p };
            r[0] = p;
            return true;
        }

        /* 211: User::CompressAllHeaps() */
        case 211:
            r[0] = 0;
            return true;

        /* 1359: CBase::CBase(), 1262: CBase::~CBase() */
        case 1359:
            return true;
        case 1262:
            if (r[1] & 1) guest_free(r[0]);
            return true;

        /* 1611: __pure_virtual */
        case 1611:
            fprintf(stderr, "[FATAL] pure virtual function called (r0=0x%08X lr=0x%08X)\n", r[0], r[14]);
            abort();

        /* Mem::Copy(243), Mem::FillZ(411), Mem::Fill(416), Mem::Compare(202) */
        case 243: /* Mem::Copy(void* dst, const void* src, int len) -> dst+len */
            if (r[2]) memmove(mem_ptr(r[0]), mem_ptr(r[1]), r[2]);
            r[0] = r[0] + r[2];
            return true;
        case 411: /* Mem::FillZ(void* dst, int len) */
            if (r[1]) memset(mem_ptr(r[0]), 0, r[1]);
            return true;
        case 416: /* Mem::Fill(void* dst, int len, TChar c) */
            if (r[1]) memset(mem_ptr(r[0]), (int)(r[2] & 0xFF), r[1]);
            return true;
        case 202: { /* Mem::Compare(const uchar* a, int la, const uchar* b, int lb) */
            uint32_t la = r[1], lb = r[3];
            uint32_t m = la < lb ? la : lb;
            int cmp = m ? memcmp(mem_ptr(r[0]), mem_ptr(r[2]), m) : 0;
            if (cmp == 0) cmp = (int)la - (int)lb;
            r[0] = (uint32_t)cmp;
            return true;
        }

        /* 1114: User::StringLength(const unsigned char*) */
        case 1114:
            r[0] = (uint32_t)strlen((const char *)mem_ptr(r[0]));
            return true;

        /* Trap / Leave / CleanupStack / Panic */
        case 1148: /* TTrap::Trap - handled inline by arm2c.py, fallback here */
            r[0] = 0;
            return true;
        case 1164: /* TTrap::UnTrap */
            hle_trap_pop(cpu);
            return true;
        case 630: /* User::Leave(int) */
            hle_leave(cpu, (int32_t)r[0]);
            return true;
        case 627: /* User::LeaveIfError(int) */
            if ((int32_t)r[0] < 0) hle_leave(cpu, (int32_t)r[0]);
            return true;
        case 809: { /* User::Panic(const TDesC16&, int) */
            char cat[128];
            des16_to_cstr(r[0], cat, sizeof(cat));
            fprintf(stderr, "[PANIC] User::Panic(\"%s\", %d) at lr=0x%08X\n", cat, (int32_t)r[1], r[14]);
            abort();
        }
        case 858: /* CleanupStack::PushL(CBase*) */
            cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ 0, r[0] };
            return true;
        case 859: /* CleanupStack::PushL(void*) */
            cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ 1, r[0] };
            return true;
        case 857: /* CleanupStack::PushL(TCleanupItem) -> r0=iOperation, r1=iPtr */
            cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ r[0], r[1] };
            return true;
        case 828: /* CleanupStack::Pop() */
            if (cpu->cleanup_depth > 0) cpu->cleanup_depth--;
            return true;
        case 824: /* CleanupStack::PopAndDestroy() */
        case 825: { /* CleanupStack::PopAndDestroy(int count) */
            int cnt = (ord == 825) ? (int)r[0] : 1;
            for (int i = 0; i < cnt && cpu->cleanup_depth > 0; i++) {
                CleanupItem it = cpu->cleanup[--cpu->cleanup_depth];
                if (!it.ptr) continue;
                if (it.func == 0) guest_vcall(cpu, it.ptr, 8, 3, 0, 0);
                else if (it.func == 1) guest_free(it.ptr);
                else guest_call(cpu, it.func, it.ptr, 0, 0, 0);
            }
            return true;
        }

        /* ================= DESCRIPTORS (8-bit & 16-bit) ================= */
        /* 855: TDesC8::Ptr() const, 856: TDesC16::Ptr() const */
        case 855:
        case 856:
            r[0] = des_data_addr(r[0]);
            return true;

        /* 98: TDesC8::AtC(int) const, 99: TDesC16::AtC(int) const */
        case 98:
            r[0] = des_data_addr(r[0]) + r[1];
            return true;
        case 99:
            r[0] = des_data_addr(r[0]) + r[1] * 2;
            return true;

        /* 1385: TPtrC8::TPtrC8(const uchar*) */
        case 1385: {
            uint32_t len = (uint32_t)strlen((const char *)mem_ptr(r[1]));
            mem_w32(r[0] + 0, (DES_PTRC << 28) | len);
            mem_w32(r[0] + 4, r[1]);
            return true;
        }
        /* 1386: TPtrC8::TPtrC8(const uchar*, int) */
        case 1386:
            mem_w32(r[0] + 0, (DES_PTRC << 28) | (r[2] & DES_LEN_MASK));
            mem_w32(r[0] + 4, r[1]);
            return true;
        /* 1387: TPtrC8::TPtrC8(const TDesC8&) */
        case 1387:
            mem_w32(r[0] + 0, (DES_PTRC << 28) | des_len(r[1]));
            mem_w32(r[0] + 4, des_data_addr(r[1]));
            return true;
        /* 1366: TPtr8::TPtr8(uchar*, int maxLen) */
        case 1366:
            mem_w32(r[0] + 0, (DES_PTR << 28) | 0);
            mem_w32(r[0] + 4, r[2]);
            mem_w32(r[0] + 8, r[1]);
            return true;
        /* 1367: TPtr8::TPtr8(uchar*, int len, int maxLen) */
        case 1367:
            mem_w32(r[0] + 0, (DES_PTR << 28) | (r[2] & DES_LEN_MASK));
            mem_w32(r[0] + 4, r[3]);
            mem_w32(r[0] + 8, r[1]);
            return true;
        /* 1431: TBufBase8::TBufBase8(int maxLen) */
        case 1431:
            mem_w32(r[0] + 0, (DES_BUF << 28) | 0);
            mem_w32(r[0] + 4, r[1]);
            return true;
        /* 1432: TBufBase8::TBufBase8(int len, int maxLen) */
        case 1432:
            mem_w32(r[0] + 0, (DES_BUF << 28) | (r[1] & DES_LEN_MASK));
            mem_w32(r[0] + 4, r[2]);
            return true;
        /* 1430: TBufBase8::TBufBase8(const TDesC8&, int maxLen) */
        case 1430: {
            uint32_t len = des_len(r[1]);
            if (len > r[2]) len = r[2];
            mem_w32(r[0] + 0, (DES_BUF << 28) | len);
            mem_w32(r[0] + 4, r[2]);
            if (len) memcpy(mem_ptr(r[0] + 8), mem_ptr(des_data_addr(r[1])), len);
            return true;
        }

        /* 1407: TPtrC16::TPtrC16(const ushort*) */
        case 1407: {
            uint32_t len = 0;
            while (mem_r16(r[1] + len * 2) != 0) len++;
            mem_w32(r[0] + 0, (DES_PTRC << 28) | len);
            mem_w32(r[0] + 4, r[1]);
            return true;
        }
        /* 1408: TPtrC16::TPtrC16(const ushort*, int) */
        case 1408:
            mem_w32(r[0] + 0, (DES_PTRC << 28) | (r[2] & DES_LEN_MASK));
            mem_w32(r[0] + 4, r[1]);
            return true;
        /* 1409: TPtrC16::TPtrC16(const TDesC16&) */
        case 1409:
            mem_w32(r[0] + 0, (DES_PTRC << 28) | des_len(r[1]));
            mem_w32(r[0] + 4, des_data_addr(r[1]));
            return true;
        /* 1381: TPtr16::TPtr16(ushort*, int maxLen) */
        case 1381:
            mem_w32(r[0] + 0, (DES_PTR << 28) | 0);
            mem_w32(r[0] + 4, r[2]);
            mem_w32(r[0] + 8, r[1]);
            return true;
        /* 1283: TBufBase16::TBufBase16(int maxLen) */
        case 1283:
            mem_w32(r[0] + 0, (DES_BUF << 28) | 0);
            mem_w32(r[0] + 4, r[1]);
            return true;
        /* 1281: TBufBase16::TBufBase16(const ushort*, int maxLen) */
        case 1281: {
            uint32_t len = 0;
            while (mem_r16(r[1] + len * 2) != 0) len++;
            if (len > r[2]) len = r[2];
            mem_w32(r[0] + 0, (DES_BUF << 28) | len);
            mem_w32(r[0] + 4, r[2]);
            if (len) memcpy(mem_ptr(r[0] + 8), mem_ptr(r[1]), len * 2);
            return true;
        }
        /* 1282: TBufBase16::TBufBase16(const TDesC16&, int maxLen) */
        case 1282: {
            uint32_t len = des_len(r[1]);
            if (len > r[2]) len = r[2];
            mem_w32(r[0] + 0, (DES_BUF << 28) | len);
            mem_w32(r[0] + 4, r[2]);
            if (len) memcpy(mem_ptr(r[0] + 8), mem_ptr(des_data_addr(r[1])), len * 2);
            return true;
        }
        /* 1292: TBufCBase16::TBufCBase16() */
        case 1292:
            mem_w32(r[0] + 0, (DES_BUFC << 28) | 0);
            return true;
        /* 1294: TBufCBase16::TBufCBase16(const TDesC16&, int maxLen) */
        case 1294: {
            uint32_t len = des_len(r[1]);
            if (len > r[2]) len = r[2];
            mem_w32(r[0] + 0, (DES_BUFC << 28) | len);
            if (len) memcpy(mem_ptr(r[0] + 4), mem_ptr(des_data_addr(r[1])), len * 2);
            return true;
        }
        /* 242: TBufCBase16::Copy(const TDesC16&, int maxLen) */
        case 242: {
            uint32_t len = des_len(r[1]);
            if (len > r[2]) len = r[2];
            mem_w32(r[0] + 0, (DES_BUFC << 28) | len);
            if (len) memcpy(mem_ptr(r[0] + 4), mem_ptr(des_data_addr(r[1])), len * 2);
            return true;
        }

        /* HBufC8 / HBufC16 allocation & Des() */
        /* 720: HBufC8::NewLC(int maxLen) */
        case 720: {
            uint32_t p = guest_alloc_zero(4 + r[0] + 4);
            mem_w32(p, (DES_BUFC << 28) | 0);
            /* Store maxLen? Wait: Symbian stores heap cell size; we'll record maxLen in a small way or allow big! */
            cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ 1, p };
            r[0] = p;
            return true;
        }
        /* 732: HBufC16::NewL(int), 750: HBufC16::New(int) */
        case 732:
        case 750: {
            uint32_t p = guest_alloc_zero(4 + r[0] * 2 + 4);
            mem_w32(p, (DES_BUFC << 28) | 0);
            r[0] = p;
            return true;
        }
        /* 874: HBufC16::ReAllocL(int newMax) */
        case 874: {
            uint32_t old = r[0], nmax = r[1];
            uint32_t np = guest_realloc(old, 4 + nmax * 2 + 4);
            r[0] = np;
            return true;
        }
        /* 34: TDesC16::AllocLC(), 38: TDesC16::AllocL(), 48: TDesC16::Alloc() */
        case 34:
        case 38:
        case 48: {
            uint32_t len = des_len(r[0]);
            uint32_t p = guest_alloc_zero(4 + len * 2 + 4);
            mem_w32(p, (DES_BUFC << 28) | len);
            if (len) memcpy(mem_ptr(p + 4), mem_ptr(des_data_addr(r[0])), len * 2);
            if (ord == 34) cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ 1, p };
            r[0] = p;
            return true;
        }
        /* 317: HBufC8::Des() -> returns TPtr8 by value (hidden ret in r0, this in r1) */
        case 317: {
            uint32_t ret = r[0], self = r[1];
            uint32_t len = des_len(self);
            /* Compute maxLen from heap header */
            uint32_t off = (self - GUEST_RAM_BASE) - 16u;
            uint32_t cell_sz = mem_r32(GUEST_RAM_BASE + off);
            uint32_t maxl = (cell_sz > 4) ? (cell_sz - 4) : len;
            mem_w32(ret + 0, (DES_BUFC_PTR << 28) | len);
            mem_w32(ret + 4, maxl);
            mem_w32(ret + 8, self);
            r[0] = ret;
            return true;
        }
        /* 318: HBufC16::Des() -> returns TPtr16 by value (hidden ret in r0, this in r1) */
        case 318: {
            uint32_t ret = r[0], self = r[1];
            uint32_t len = des_len(self);
            uint32_t off = (self - GUEST_RAM_BASE) - 16u;
            uint32_t cell_sz = mem_r32(GUEST_RAM_BASE + off);
            uint32_t maxl = (cell_sz > 4) ? ((cell_sz - 4) / 2) : len;
            mem_w32(ret + 0, (DES_BUFC_PTR << 28) | len);
            mem_w32(ret + 4, maxl);
            mem_w32(ret + 8, self);
            r[0] = ret;
            return true;
        }
        /* 1502: HBufC16::operator=(const ushort*), 1503: HBufC16::operator=(const TDesC16&) */
        case 1502: {
            uint32_t len = 0;
            while (mem_r16(r[1] + len * 2) != 0) len++;
            mem_w32(r[0], (DES_BUFC << 28) | len);
            if (len) memcpy(mem_ptr(r[0] + 4), mem_ptr(r[1]), len * 2);
            return true;
        }
        case 1503: {
            uint32_t len = des_len(r[1]);
            mem_w32(r[0], (DES_BUFC << 28) | len);
            if (len) memcpy(mem_ptr(r[0] + 4), mem_ptr(des_data_addr(r[1])), len * 2);
            return true;
        }

        /* TDes8::Copy / Append / ZeroTerminate / PtrZ / Num / Compare / AppendFormat */
        case 245: /* TDes8::Copy(const uchar*, int) */
            des8_copy_bytes(r[0], mem_ptr(r[1]), r[2]);
            return true;
        case 246: /* TDes8::Copy(const TDesC8&) */
            des8_copy_bytes(r[0], mem_ptr(des_data_addr(r[1])), des_len(r[1]));
            return true;
        case 85: { /* TDes8::Append(TChar) */
            uint32_t l = des_len(r[0]), ml = des_maxlen(r[0]);
            if (l < ml) { mem_w8(des_data_addr(r[0]) + l, (uint8_t)r[1]); des_set_len(r[0], l + 1); }
            return true;
        }
        case 87: { /* TDes8::Append(const TDesC8&) */
            uint32_t l = des_len(r[0]), ml = des_maxlen(r[0]), al = des_len(r[1]);
            if (l + al > ml) al = (ml > l) ? (ml - l) : 0;
            if (al) memcpy(mem_ptr(des_data_addr(r[0]) + l), mem_ptr(des_data_addr(r[1])), al);
            des_set_len(r[0], l + al);
            return true;
        }
        case 88: { /* TDes8::Append(const TDesC16&) */
            uint32_t l = des_len(r[0]), ml = des_maxlen(r[0]), al = des_len(r[1]);
            uint32_t dst = des_data_addr(r[0]) + l, src = des_data_addr(r[1]);
            if (l + al > ml) al = (ml > l) ? (ml - l) : 0;
            for (uint32_t i = 0; i < al; i++) mem_w8(dst + i, (uint8_t)mem_r16(src + i * 2));
            des_set_len(r[0], l + al);
            return true;
        }
        case 54: /* TDes8::AppendFormat(TRefByValue<const TDesC8>, ...) */
            do_append_format8(cpu, r[0], r[1]);
            return true;
        case 782: { /* TDes8::Num(int) */
            char tmp[32];
            snprintf(tmp, sizeof(tmp), "%d", (int32_t)r[1]);
            des8_copy_bytes(r[0], tmp, (uint32_t)strlen(tmp));
            return true;
        }
        case 1244: /* TDes8::ZeroTerminate() */
            mem_w8(des_data_addr(r[0]) + des_len(r[0]), 0);
            return true;
        case 851: /* TDes8::PtrZ() */
            mem_w8(des_data_addr(r[0]) + des_len(r[0]), 0);
            r[0] = des_data_addr(r[0]);
            return true;
        case 205: { /* TDesC8::Compare(const TDesC8&) const */
            uint32_t la = des_len(r[0]), lb = des_len(r[1]);
            uint32_t m = la < lb ? la : lb;
            int cmp = m ? memcmp(mem_ptr(des_data_addr(r[0])), mem_ptr(des_data_addr(r[1])), m) : 0;
            if (cmp == 0) cmp = (int)la - (int)lb;
            r[0] = (uint32_t)cmp;
            return true;
        }

        /* TDes16::Copy / Append / Fill / Delete / Trim / SetLength / Num / Compare / Find / Locate / Match / Left/Mid/Right */
        case 248: { /* TDes16::Copy(const ushort*) */
            uint32_t len = 0;
            while (mem_r16(r[1] + len * 2) != 0) len++;
            uint32_t ml = des_maxlen(r[0]);
            if (len > ml) len = ml;
            if (len) memcpy(mem_ptr(des_data_addr(r[0])), mem_ptr(r[1]), len * 2);
            des_set_len(r[0], len);
            return true;
        }
        case 250: { /* TDes16::Copy(const TDesC8&) */
            uint32_t len = des_len(r[1]), ml = des_maxlen(r[0]);
            if (len > ml) len = ml;
            uint32_t dst = des_data_addr(r[0]), src = des_data_addr(r[1]);
            for (uint32_t i = 0; i < len; i++) mem_w16(dst + i * 2, mem_r8(src + i));
            des_set_len(r[0], len);
            return true;
        }
        case 251: { /* TDes16::Copy(const TDesC16&) */
            uint32_t len = des_len(r[1]), ml = des_maxlen(r[0]);
            if (len > ml) len = ml;
            if (len) memmove(mem_ptr(des_data_addr(r[0])), mem_ptr(des_data_addr(r[1])), len * 2);
            des_set_len(r[0], len);
            return true;
        }
        case 89: { /* TDes16::Append(TChar) */
            uint32_t l = des_len(r[0]), ml = des_maxlen(r[0]);
            if (l < ml) { mem_w16(des_data_addr(r[0]) + l * 2, (uint16_t)r[1]); des_set_len(r[0], l + 1); }
            return true;
        }
        case 91: { /* TDes16::Append(const TDesC16&) */
            uint32_t l = des_len(r[0]), ml = des_maxlen(r[0]), al = des_len(r[1]);
            if (l + al > ml) al = (ml > l) ? (ml - l) : 0;
            if (al) memmove(mem_ptr(des_data_addr(r[0]) + l * 2), mem_ptr(des_data_addr(r[1])), al * 2);
            des_set_len(r[0], l + al);
            return true;
        }
        case 82: { /* TDes16::AppendNum(int) */
            char tmp[32];
            snprintf(tmp, sizeof(tmp), "%d", (int32_t)r[1]);
            uint32_t l = des_len(r[0]), ml = des_maxlen(r[0]), al = (uint32_t)strlen(tmp);
            uint32_t dst = des_data_addr(r[0]) + l * 2;
            if (l + al > ml) al = (ml > l) ? (ml - l) : 0;
            for (uint32_t i = 0; i < al; i++) mem_w16(dst + i * 2, (uint16_t)(uint8_t)tmp[i]);
            des_set_len(r[0], l + al);
            return true;
        }
        case 68: { /* TDes16::AppendNumFixedWidth(uint val, TRadix, int width) */
            char tmp[64];
            const char *fmt = (r[2] == 16) ? "%0*x" : "%0*u";
            snprintf(tmp, sizeof(tmp), fmt, (int)r[3], r[1]);
            uint32_t l = des_len(r[0]), ml = des_maxlen(r[0]), al = (uint32_t)strlen(tmp);
            uint32_t dst = des_data_addr(r[0]) + l * 2;
            if (l + al > ml) al = (ml > l) ? (ml - l) : 0;
            for (uint32_t i = 0; i < al; i++) mem_w16(dst + i * 2, (uint16_t)(uint8_t)tmp[i]);
            des_set_len(r[0], l + al);
            return true;
        }
        case 787: { /* TDes16::Num(int) */
            char tmp[32];
            snprintf(tmp, sizeof(tmp), "%d", (int32_t)r[1]);
            des16_copy_cstr(r[0], tmp);
            return true;
        }
        case 999: /* TDes16::SetLength(int) */
            des_set_len(r[0], r[1]);
            return true;
        case 414: { /* TDes16::FillZ() */
            uint32_t l = des_len(r[0]);
            if (l) memset(mem_ptr(des_data_addr(r[0])), 0, l * 2);
            return true;
        }
        case 419: { /* TDes16::Fill(TChar) */
            uint32_t l = des_len(r[0]), dst = des_data_addr(r[0]);
            for (uint32_t i = 0; i < l; i++) mem_w16(dst + i * 2, (uint16_t)r[1]);
            return true;
        }
        case 312: { /* TDes16::Delete(int pos, int len) */
            uint32_t l = des_len(r[0]), pos = r[1], dlen = r[2];
            if (pos < l) {
                if (pos + dlen > l) dlen = l - pos;
                uint32_t d = des_data_addr(r[0]);
                if (pos + dlen < l) memmove(mem_ptr(d + pos * 2), mem_ptr(d + (pos + dlen) * 2), (l - pos - dlen) * 2);
                des_set_len(r[0], l - dlen);
            }
            return true;
        }
        case 1156: { /* TDes16::Trim() */
            uint32_t l = des_len(r[0]), d = des_data_addr(r[0]);
            uint32_t s = 0, e = l;
            while (s < e && mem_r16(d + s * 2) <= ' ') s++;
            while (e > s && mem_r16(d + (e - 1) * 2) <= ' ') e--;
            if (s > 0 && e > s) memmove(mem_ptr(d), mem_ptr(d + s * 2), (e - s) * 2);
            des_set_len(r[0], e - s);
            return true;
        }
        case 1245: /* TDes16::ZeroTerminate() */
            mem_w16(des_data_addr(r[0]) + des_len(r[0]) * 2, 0);
            return true;
        case 852: /* TDes16::PtrZ() */
            mem_w16(des_data_addr(r[0]) + des_len(r[0]) * 2, 0);
            r[0] = des_data_addr(r[0]);
            return true;
        case 207: { /* TDesC16::Compare(const TDesC16&) const */
            uint32_t la = des_len(r[0]), lb = des_len(r[1]);
            uint32_t da = des_data_addr(r[0]), db = des_data_addr(r[1]);
            uint32_t m = la < lb ? la : lb;
            int cmp = 0;
            for (uint32_t i = 0; i < m; i++) {
                uint16_t a = mem_r16(da + i * 2), b = mem_r16(db + i * 2);
                if (a != b) { cmp = (int)a - (int)b; break; }
            }
            if (cmp == 0) cmp = (int)la - (int)lb;
            r[0] = (uint32_t)cmp;
            return true;
        }
        case 451: { /* TDesC16::Find(const TDesC16&) const */
            uint32_t la = des_len(r[0]), lb = des_len(r[1]);
            uint32_t da = des_data_addr(r[0]), db = des_data_addr(r[1]);
            int found = KErrNotFound;
            if (lb == 0) found = 0;
            else if (lb <= la) {
                for (uint32_t i = 0; i <= la - lb; i++) {
                    if (memcmp(mem_ptr(da + i * 2), mem_ptr(db), lb * 2) == 0) { found = (int)i; break; }
                }
            }
            r[0] = (uint32_t)found;
            return true;
        }
        case 654: { /* TDesC16::Locate(TChar) const */
            uint32_t l = des_len(r[0]), d = des_data_addr(r[0]);
            int found = KErrNotFound;
            for (uint32_t i = 0; i < l; i++) {
                if (mem_r16(d + i * 2) == (uint16_t)r[1]) { found = (int)i; break; }
            }
            r[0] = (uint32_t)found;
            return true;
        }
        case 652: { /* TDesC16::LocateReverse(TChar) const */
            uint32_t l = des_len(r[0]), d = des_data_addr(r[0]);
            int found = KErrNotFound;
            for (int i = (int)l - 1; i >= 0; i--) {
                if (mem_r16(d + (uint32_t)i * 2) == (uint16_t)r[1]) { found = i; break; }
            }
            r[0] = (uint32_t)found;
            return true;
        }
        case 690: /* TDesC16::Match(const TDesC16&) const */
            r[0] = (uint32_t)symbian_match16(des_data_addr(r[0]), des_len(r[0]), des_data_addr(r[1]), des_len(r[1]));
            return true;
        /* Substring slicing returning TPtrC16 in {r0, r1}: this in r0, arg1 in r1, arg2 in r2 */
        case 632: { /* TDesC16::Left(int) const */
            uint32_t self = r[0], n = r[1];
            uint32_t l = des_len(self);
            if (n > l) n = l;
            r[0] = (DES_PTRC << 28) | n;
            r[1] = des_data_addr(self);
            return true;
        }
        case 956: { /* TDesC16::Right(int) const */
            uint32_t self = r[0], n = r[1];
            uint32_t l = des_len(self);
            if (n > l) n = l;
            r[0] = (DES_PTRC << 28) | n;
            r[1] = des_data_addr(self) + (l - n) * 2;
            return true;
        }
        case 698: { /* TDesC16::Mid(int pos) const */
            uint32_t self = r[0], pos = r[1];
            uint32_t l = des_len(self);
            if (pos > l) pos = l;
            r[0] = (DES_PTRC << 28) | (l - pos);
            r[1] = des_data_addr(self) + pos * 2;
            return true;
        }
        case 699: { /* TDesC16::Mid(int pos, int len) const */
            uint32_t self = r[0], pos = r[1], n = r[2];
            uint32_t l = des_len(self);
            if (pos > l) pos = l;
            if (pos + n > l) n = l - pos;
            r[0] = (DES_PTRC << 28) | n;
            r[1] = des_data_addr(self) + pos * 2;
            return true;
        }

        /* ================= TLex8 & TLex16 ================= */
        case 95: { /* TLex8::Assign(const TDesC8&) */
            uint32_t d = des_data_addr(r[1]), l = des_len(r[1]);
            mem_w32(r[0] + 0, d);
            mem_w32(r[0] + 4, d);
            mem_w32(r[0] + 8, d + l);
            mem_w32(r[0] + 12, d);
            return true;
        }
        case 97: { /* TLex16::Assign(const TDesC16&) */
            uint32_t d = des_data_addr(r[1]), l = des_len(r[1]);
            mem_w32(r[0] + 0, d);
            mem_w32(r[0] + 4, d);
            mem_w32(r[0] + 8, d + l * 2);
            mem_w32(r[0] + 12, d);
            return true;
        }
        case 509: { /* TLex8::Get() */
            uint32_t next = mem_r32(r[0]), end = mem_r32(r[0] + 8);
            if (next < end) { uint8_t c = mem_r8(next); mem_w32(r[0], next + 1); r[0] = c; }
            else r[0] = 0;
            return true;
        }
        case 818: { /* TLex8::Peek() const */
            uint32_t next = mem_r32(r[0]), end = mem_r32(r[0] + 8);
            r[0] = (next < end) ? mem_r8(next) : 0;
            return true;
        }
        case 538: { /* TLex8::Inc() */
            uint32_t next = mem_r32(r[0]), end = mem_r32(r[0] + 8);
            if (next < end) mem_w32(r[0], next + 1);
            return true;
        }
        case 1094: { /* TLex8::SkipSpace() */
            uint32_t next = mem_r32(r[0]), end = mem_r32(r[0] + 8);
            while (next < end && isspace(mem_r8(next))) next++;
            mem_w32(r[0], next);
            return true;
        }
        case 609: /* TChar::IsSpace() const -> r0 is TChar*! */
            r[0] = isspace((int)(mem_r32(r[0]) & 0xFF)) ? 1 : 0;
            return true;
        case 681: { /* TLex8::MarkedToken() const -> returns TPtrC8 in {r0, r1} */
            uint32_t self = r[0];
            uint32_t next = mem_r32(self + 0), mark = mem_r32(self + 12);
            uint32_t len = (next >= mark) ? (next - mark) : 0;
            r[0] = (DES_PTRC << 28) | len;
            r[1] = mark;
            return true;
        }
        case 754: { /* TLex8::NextToken() -> returns TPtrC8 in {r0, r1} */
            uint32_t self = r[0];
            uint32_t next = mem_r32(self + 0), end = mem_r32(self + 8);
            while (next < end && isspace(mem_r8(next))) next++;
            uint32_t start = next;
            while (next < end && !isspace(mem_r8(next))) next++;
            mem_w32(self + 0, next);
            mem_w32(self + 12, start);
            r[0] = (DES_PTRC << 28) | (next - start);
            r[1] = start;
            return true;
        }
        case 755: { /* TLex16::NextToken() -> returns TPtrC16 in {r0, r1} */
            uint32_t self = r[0];
            uint32_t next = mem_r32(self + 0), end = mem_r32(self + 8);
            while (next < end && mem_r16(next) <= ' ') next += 2;
            uint32_t start = next;
            while (next < end && mem_r16(next) > ' ') next += 2;
            mem_w32(self + 0, next);
            mem_w32(self + 12, start);
            r[0] = (DES_PTRC << 28) | ((next - start) / 2);
            r[1] = start;
            return true;
        }
        case 1187: { /* TLex8::Val(long& aVal) */
            uint32_t self = r[0], outp = r[1];
            uint32_t next = mem_r32(self + 0), end = mem_r32(self + 8);
            char tmp[64];
            size_t n = 0;
            while (next + n < end && n < sizeof(tmp) - 1) { tmp[n] = (char)mem_r8(next + (uint32_t)n); n++; }
            tmp[n] = '\0';
            char *ep = NULL;
            long v = strtol(tmp, &ep, 10);
            if (ep == tmp) { r[0] = (uint32_t)KErrGeneral; return true; }
            mem_w32(self + 0, next + (uint32_t)(ep - tmp));
            mem_w32(outp, (uint32_t)v);
            r[0] = 0;
            return true;
        }
        case 1203: { /* TLex16::Val(long& aVal) */
            uint32_t self = r[0], outp = r[1];
            uint32_t next = mem_r32(self + 0), end = mem_r32(self + 8);
            char tmp[64];
            size_t n = 0;
            while (next + n * 2 < end && n < sizeof(tmp) - 1) {
                uint16_t c = mem_r16(next + (uint32_t)n * 2);
                tmp[n] = (c < 128) ? (char)c : '?';
                n++;
            }
            tmp[n] = '\0';
            char *ep = NULL;
            long v = strtol(tmp, &ep, 10);
            if (ep == tmp) { r[0] = (uint32_t)KErrGeneral; return true; }
            mem_w32(self + 0, next + (uint32_t)(ep - tmp) * 2);
            mem_w32(outp, (uint32_t)v);
            r[0] = 0;
            return true;
        }

        /* ================= ARRAYS & CBUFFLAT ================= */
        case 1278: /* RArrayBase::RArrayBase(int entrySize) */
            mem_w32(r[0] + 0, 0);
            mem_w32(r[0] + 4, 0);
            mem_w32(r[0] + 8, r[1] ? r[1] : 4);
            mem_w32(r[0] + 12, 0);
            mem_w32(r[0] + 16, 0);
            mem_w32(r[0] + 20, 8);
            return true;
        case 1347: /* RPointerArrayBase::RPointerArrayBase() (16 bytes!) */
            mem_w32(r[0] + 0, 0);
            mem_w32(r[0] + 4, 0);
            mem_w32(r[0] + 8, 0);
            mem_w32(r[0] + 12, 8);
            return true;
        case 265: /* RArrayBase::Count() */
        case 266: /* RPointerArrayBase::Count() */
            r[0] = mem_r32(r[0] + 0);
            return true;
        case 112: { /* RArrayBase::At(int) -> returns TAny* to entry */
            uint32_t esz = mem_r32(r[0] + 8);
            r[0] = mem_r32(r[0] + 4) + r[1] * esz;
            return true;
        }
        case 119: /* RPointerArrayBase::At(int) -> returns TAny*& (pointer to slot!) Wait: TAny*& or TAny*? */
            /* In Symbian 6.1 RPointerArrayBase::At(TInt) returns TAny*& (actually TAny*&) -> check!
               Wait: in 6r45_1_analyze earlier (0x10094a4c): `bl RPointerArrayBase::At; ldr r0, [r0]` -> YES, returns pointer to slot! */
            r[0] = mem_r32(r[0] + 4) + r[1] * 4;
            return true;
        case 83: { /* RArrayBase::Append(const void* anEntry) */
            uint32_t cnt = mem_r32(r[0] + 0), esz = mem_r32(r[0] + 8);
            rarray_ensure(r[0], cnt + 1);
            memcpy(mem_ptr(mem_r32(r[0] + 4) + cnt * esz), mem_ptr(r[1]), esz);
            mem_w32(r[0] + 0, cnt + 1);
            r[0] = 0;
            return true;
        }
        case 84: { /* RPointerArrayBase::Append(const void* aPtr) */
            uint32_t cnt = mem_r32(r[0] + 0);
            rptrarray_ensure(r[0], cnt + 1);
            mem_w32(mem_r32(r[0] + 4) + cnt * 4, r[1]);
            mem_w32(r[0] + 0, cnt + 1);
            r[0] = 0;
            return true;
        }
        case 551: { /* RArrayBase::InsertIsqSigned(const void* entry, int allowDups) */
            uint32_t cnt = mem_r32(r[0] + 0), esz = mem_r32(r[0] + 8), koff = mem_r32(r[0] + 12);
            int32_t key = (int32_t)mem_r32(r[1] + koff);
            rarray_ensure(r[0], cnt + 1);
            uint32_t buf = mem_r32(r[0] + 4);
            uint32_t pos = 0;
            while (pos < cnt && (int32_t)mem_r32(buf + pos * esz + koff) < key) pos++;
            if (pos < cnt && !r[2] && (int32_t)mem_r32(buf + pos * esz + koff) == key) {
                r[0] = (uint32_t)KErrAlreadyExists; return true;
            }
            if (pos < cnt) memmove(mem_ptr(buf + (pos + 1) * esz), mem_ptr(buf + pos * esz), (cnt - pos) * esz);
            memcpy(mem_ptr(buf + pos * esz), mem_ptr(r[1]), esz);
            mem_w32(r[0] + 0, cnt + 1);
            r[0] = 0;
            return true;
        }
        case 556: { /* RPointerArrayBase::InsertIsq(const void* ptr, TGeneralLinearOrder fn, int allowDups) */
            uint32_t arr = r[0], item = r[1], cmp_fn = r[2], allow_dups = r[3];
            uint32_t cnt = mem_r32(arr + 0);
            rptrarray_ensure(arr, cnt + 1);
            uint32_t buf = mem_r32(arr + 4);
            uint32_t pos = 0;
            while (pos < cnt) {
                uint32_t cur = mem_r32(buf + pos * 4);
                int32_t c = (int32_t)guest_call(cpu, cmp_fn, cur, item, 0, 0);
                if (c > 0) break;
                if (c == 0 && !allow_dups) { r[0] = (uint32_t)KErrAlreadyExists; return true; }
                pos++;
            }
            if (pos < cnt) memmove(mem_ptr(buf + (pos + 1) * 4), mem_ptr(buf + pos * 4), (cnt - pos) * 4);
            mem_w32(buf + pos * 4, item);
            mem_w32(arr + 0, cnt + 1);
            r[0] = 0;
            return true;
        }
        case 439: { /* RPointerArrayBase::FindIsq(const void* item, TGeneralLinearOrder fn) const */
            uint32_t arr = r[0], item = r[1], cmp_fn = r[2];
            uint32_t cnt = mem_r32(arr + 0), buf = mem_r32(arr + 4);
            int lo = 0, hi = (int)cnt - 1, found = KErrNotFound;
            while (lo <= hi) {
                int mid = (lo + hi) >> 1;
                uint32_t cur = mem_r32(buf + (uint32_t)mid * 4);
                int32_t c = (int32_t)guest_call(cpu, cmp_fn, item, cur, 0, 0);
                if (c == 0) { found = mid; break; }
                if (c < 0) hi = mid - 1; else lo = mid + 1;
            }
            r[0] = (uint32_t)found;
            return true;
        }
        case 935: /* RArrayBase::Reset() */
            if (mem_r32(r[0] + 4)) guest_free(mem_r32(r[0] + 4));
            mem_w32(r[0] + 0, 0);
            mem_w32(r[0] + 4, 0);
            mem_w32(r[0] + 16, 0);
            return true;
        case 943: /* RPointerArrayBase::Reset() */
        case 174: /* RPointerArrayBase::Close() */
            if (mem_r32(r[0] + 4)) guest_free(mem_r32(r[0] + 4));
            mem_w32(r[0] + 0, 0);
            mem_w32(r[0] + 4, 0);
            mem_w32(r[0] + 8, 0);
            return true;
        case 217: /* RPointerArrayBase::Compress() */
            return true;

        /* CBufFlat / CBufBase / CArrayFixBase */
        case 733: /* CBufFlat::NewL(int gran) */
            r[0] = cbuf_new_flat(r[0]);
            return true;
        case 1026: { /* CBufFlat::SetReserveL(int size) */
            uint32_t self = r[0], sz = r[1];
            uint32_t maxs = mem_r32(self + 12);
            if (sz > maxs) {
                uint32_t nb = guest_realloc(mem_r32(self + 16), sz);
                mem_w32(self + 16, nb);
                mem_w32(self + 12, sz);
            }
            return true;
        }
        case 561: { /* CBufBase::InsertL(int pos, const void* ptr, int len) */
            uint32_t self = r[0], pos = r[1], ptr = r[2], len = r[3];
            uint32_t sz = mem_r32(self + 4), maxs = mem_r32(self + 12), buf = mem_r32(self + 16);
            if (sz + len > maxs) {
                uint32_t nm = sz + len + 256;
                buf = guest_realloc(buf, nm);
                mem_w32(self + 16, buf);
                mem_w32(self + 12, nm);
            }
            if (pos < sz) memmove(mem_ptr(buf + pos + len), mem_ptr(buf + pos), sz - pos);
            if (ptr && len) memcpy(mem_ptr(buf + pos), mem_ptr(ptr), len);
            mem_w32(self + 4, sz + len);
            return true;
        }
        case 1324: /* CArrayFixBase::CArrayFixBase(TBufRep, int aRecordLength, int aGranularity) */
            mem_w32(r[0] + 4, 0);        /* iCount */
            mem_w32(r[0] + 8, r[3]);     /* iGranularity */
            mem_w32(r[0] + 12, r[2]);    /* iLength */
            mem_w32(r[0] + 16, cbuf_new_flat(r[2] * (r[3] ? r[3] : 4))); /* iBase */
            return true;
        case 1255: { /* CArrayFixBase::~CArrayFixBase() */
            uint32_t cb = mem_r32(r[0] + 16);
            if (cb) {
                if (mem_r32(cb + 16)) guest_free(mem_r32(cb + 16));
                guest_free(cb);
            }
            if (r[1] & 1) guest_free(r[0]);
            return true;
        }
        case 116: { /* CArrayFixBase::At(int idx) const */
            uint32_t cb = mem_r32(r[0] + 16);
            uint32_t elen = mem_r32(r[0] + 12);
            r[0] = mem_r32(cb + 16) + r[1] * elen;
            return true;
        }
        case 557: { /* CArrayFixBase::InsertL(int idx, const void* ptr) */
            uint32_t self = r[0], idx = r[1], ptr = r[2];
            uint32_t cnt = mem_r32(self + 4), elen = mem_r32(self + 12), cb = mem_r32(self + 16);
            uint32_t sz = mem_r32(cb + 4), maxs = mem_r32(cb + 12), buf = mem_r32(cb + 16);
            if (sz + elen > maxs) {
                uint32_t nm = sz + elen * 8 + 64;
                buf = guest_realloc(buf, nm);
                mem_w32(cb + 16, buf);
                mem_w32(cb + 12, nm);
            }
            uint32_t byte_pos = idx * elen;
            if (byte_pos < sz) memmove(mem_ptr(buf + byte_pos + elen), mem_ptr(buf + byte_pos), sz - byte_pos);
            memcpy(mem_ptr(buf + byte_pos), mem_ptr(ptr), elen);
            mem_w32(cb + 4, sz + elen);
            mem_w32(self + 4, cnt + 1);
            return true;
        }
        case 305: { /* CArrayFixBase::Delete(int idx) */
            uint32_t self = r[0], idx = r[1];
            uint32_t cnt = mem_r32(self + 4), elen = mem_r32(self + 12), cb = mem_r32(self + 16);
            if (idx < cnt) {
                uint32_t buf = mem_r32(cb + 16), sz = mem_r32(cb + 4);
                uint32_t bp = idx * elen;
                if (bp + elen < sz) memmove(mem_ptr(buf + bp), mem_ptr(buf + bp + elen), sz - bp - elen);
                mem_w32(cb + 4, sz - elen);
                mem_w32(self + 4, cnt - 1);
            }
            return true;
        }
        case 939: { /* CArrayFixBase::Reset() */
            mem_w32(r[0] + 4, 0);
            uint32_t cb = mem_r32(r[0] + 16);
            if (cb) mem_w32(cb + 4, 0);
            return true;
        }
        case 214: /* CArrayFixBase::Compress() */
            return true;

        /* ================= GEOMETRY, TIME, MATH, ACTIVE OBJECTS ================= */
        case 1369: /* TRect::TRect() */
            mem_w32(r[0] + 0, 0); mem_w32(r[0] + 4, 0); mem_w32(r[0] + 8, 0); mem_w32(r[0] + 12, 0);
            return true;
        case 1370: /* TRect::TRect(const TSize&) */
            mem_w32(r[0] + 0, 0); mem_w32(r[0] + 4, 0);
            mem_w32(r[0] + 8, mem_r32(r[1] + 0));
            mem_w32(r[0] + 12, mem_r32(r[1] + 4));
            return true;
        case 1373: /* TRect::TRect(int x0, int y0, int x1, int y1) -> stack has y1! */
            mem_w32(r[0] + 0, r[1]); mem_w32(r[0] + 4, r[2]);
            mem_w32(r[0] + 8, r[3]); mem_w32(r[0] + 12, mem_r32(r[13]));
            return true;
        case 1222: /* TRect::Width() const */
            r[0] = mem_r32(r[0] + 8) - mem_r32(r[0] + 0);
            return true;
        case 530: /* TRect::Height() const */
            r[0] = mem_r32(r[0] + 12) - mem_r32(r[0] + 4);
            return true;
        case 1040: /* TPoint::SetXY(int x, int y) */
            mem_w32(r[0] + 0, r[1]); mem_w32(r[0] + 4, r[2]);
            return true;
        case 1422: /* TVersion::TVersion() */
            mem_w32(r[0], 0);
            return true;
        case 1517: /* TUid::operator==(const TUid&) const */
            r[0] = (mem_r32(r[0]) == mem_r32(r[1])) ? 1 : 0;
            return true;
        case 1379: { /* TInt64::TInt64(int) */
            int64_t v = (int32_t)r[1];
            mem_w32(r[0] + 0, (uint32_t)(v & 0xFFFFFFFFu));
            mem_w32(r[0] + 4, (uint32_t)((uint64_t)v >> 32));
            return true;
        }
        case 1540: { /* TInt64::operator<(const TInt64&) const */
            int64_t a = (int64_t)(((uint64_t)mem_r32(r[0] + 4) << 32) | mem_r32(r[0]));
            int64_t b = (int64_t)(((uint64_t)mem_r32(r[1] + 4) << 32) | mem_r32(r[1]));
            r[0] = (a < b) ? 1 : 0;
            return true;
        }

        /* Time & RNG & Language & TickCount */
        case 1137: /* User::TickCount() -> 64 Hz ticks on Symbian/N-Gage! */
            r[0] = (uint32_t)((rt_now_us() * 64ull) / 1000000ull);
            return true;
        case 625: { /* User::Language() */
            int cli_lang = i18n_get_cli_lang();
            if (cli_lang > 0) {
                r[0] = (uint32_t)i18n_lang_to_symbian(cli_lang);
            } else if (g_rt.use_virtual_time) {
                r[0] = 1u; /* deterministic English for headless tests */
            } else {
                r[0] = (uint32_t)i18n_lang_to_symbian(i18n_detect_system_lang());
            }
            return true;
        }
        case 933: /* User::ResetInactivityTime() */
            return true;
        case 535: /* User::InactivityTime() -> returns TTimeIntervalSeconds (4 bytes) */
            r[0] = 0;
            return true;
        case 531: { /* TTime::HomeTime() -> microseconds since 0000-01-01 */
            uint64_t us = ((uint64_t)time(NULL) + 62167219200ull) * 1000000ull;
            mem_w32(r[0] + 0, (uint32_t)(us & 0xFFFFFFFFu));
            mem_w32(r[0] + 4, (uint32_t)(us >> 32));
            return true;
        }
        case 295: { /* TTime::DateTime() const -> returns TDateTime (28 bytes) via hidden r0, this in r1 */
            uint32_t ret = r[0];
            time_t t = time(NULL);
            struct tm *tmv = localtime(&t);
            mem_w32(ret + 0, (uint32_t)(tmv->tm_year + 1900));
            mem_w32(ret + 4, (uint32_t)tmv->tm_mon);
            mem_w32(ret + 8, (uint32_t)(tmv->tm_mday - 1));
            mem_w32(ret + 12, (uint32_t)tmv->tm_hour);
            mem_w32(ret + 16, (uint32_t)tmv->tm_min);
            mem_w32(ret + 20, (uint32_t)tmv->tm_sec);
            mem_w32(ret + 24, 0);
            r[0] = ret;
            return true;
        }
        case 1070: { /* TDateTime::Set(yr, mon, day, hr, min, sec, usec) */
            mem_w32(r[0] + 0, r[1]);
            mem_w32(r[0] + 4, r[2]);
            mem_w32(r[0] + 8, r[3]);
            mem_w32(r[0] + 12, mem_r32(r[13] + 0));
            mem_w32(r[0] + 16, mem_r32(r[13] + 4));
            mem_w32(r[0] + 20, mem_r32(r[13] + 8));
            mem_w32(r[0] + 24, mem_r32(r[13] + 12));
            r[0] = 0;
            return true;
        }
        case 1376: /* TTime::TTime(const TDateTime&) */
            mem_w32(r[0] + 0, 0); mem_w32(r[0] + 4, 0x00E00000u);
            return true;
        case 1243: /* TTime::YearsFrom(TTime) const */
            r[0] = 0;
            return true;
        case 869: { /* Math::Rand(TInt64& aSeed) -> Symbian LCG */
            uint64_t seed = ((uint64_t)mem_r32(r[0] + 4) << 32) | mem_r32(r[0]);
            seed = seed * 214013ull + 2531011ull;
            mem_w32(r[0] + 0, (uint32_t)(seed & 0xFFFFFFFFu));
            mem_w32(r[0] + 4, (uint32_t)(seed >> 32));
            r[0] = (uint32_t)((seed >> 16) & 0x7FFFFFFFu);
            return true;
        }
        case 1101: { /* Math::Sqrt(double& aTrg, const double& aSrc) */
            double x = fpa_to_d(mem_r32(r[1]), mem_r32(r[1] + 4));
            if (x < 0.0) { r[0] = (uint32_t)KErrArgument; return true; }
            double y = sqrt(x);
            uint32_t hi, lo;
            d_to_fpa(y, &hi, &lo);
            mem_w32(r[0], hi);
            mem_w32(r[0] + 4, lo);
            r[0] = 0;
            return true;
        }

        /* Active Objects, Timers, CPeriodic, RHandleBase, RNotifier */
        case 1395: /* CActive::CActive(int priority) */
            mem_w32(r[0] + 4, 0);
            mem_w32(r[0] + 8, 0);
            mem_w32(r[0] + 20, r[1]);
            return true;
        case 1265: /* CActive::~CActive() */
        case 1264: { /* CTimer::~CTimer() */
            ActiveObj *a = hle_active_find_or_add(r[0]);
            a->armed = false;
            a->obj_addr = 0;
            if (r[1] & 1) guest_free(r[0]);
            return true;
        }
        case 13: /* CActiveScheduler::Add(CActive*) */
            hle_active_add(r[0]);
            return true;
        case 979: /* CActive::SetActive() */
            mem_w32(r[0] + 8, 1);
            hle_active_find_or_add(r[0]);
            return true;
        case 152: { /* CActive::Cancel() */
            if (mem_r32(r[0] + 8)) {
                mem_w32(r[0] + 8, 0);
                ActiveObj *a = hle_active_find_or_add(r[0]);
                a->armed = false;
                /* Call DoCancel() at vtable +12 */
                guest_vcall(cpu, r[0], 12, 0, 0, 0);
            }
            return true;
        }
        case 962: /* CActive::RunError(int) */
            r[0] = r[1];
            return true;
        case 1377: /* CTimer::CTimer(int priority) */
            mem_w32(r[0] + 4, 0);
            mem_w32(r[0] + 8, 0);
            mem_w32(r[0] + 20, r[1]);
            return true;
        case 224: { /* CTimer::ConstructL() */
            ActiveObj *a = hle_active_find_or_add(r[0]);
            a->is_timer = true;
            return true;
        }
        case 22: { /* CTimer::After(TTimeIntervalMicroSeconds32) */
            ActiveObj *a = hle_active_find_or_add(r[0]);
            a->is_timer = true;
            uint64_t now = (g_rt.pump_now_us > 0) ? g_rt.pump_now_us : rt_now_us();
            if (!g_rt.use_virtual_time && g_cfg.interp_60fps &&
                mem_r32(r[0]) == 0x1009B2CCu && (r[1] == 0xB71Au || r[1] == 0xF423u)) {
                /* Drift-free phase-locked 3/64s (46,875 us) or 4/64s (62,500 us) game tick clock */
                uint64_t period = (r[1] == 0xB71Au) ? 46875ull : 62500ull;
                if (a->due_us > 0 && now >= a->due_us && (now - a->due_us) < period * 2ull) {
                    a->due_us += period;
                } else {
                    a->due_us = now + period;
                }
                interp_set_tick_clock_from_timer(a->due_us - period, period);
            } else {
                a->due_us = now + (uint64_t)r[1];
            }
            a->armed = true;
            mem_w32(r[0] + 4, K_REQUEST_PENDING);
            mem_w32(r[0] + 8, 1);
            return true;
        }
        case 350: { /* CTimer::DoCancel() */
            ActiveObj *a = hle_active_find_or_add(r[0]);
            a->armed = false;
            return true;
        }
        case 738: { /* CPeriodic::NewL(int priority) */
            uint32_t p = guest_alloc_zero(48);
            mem_w32(p + 0, get_cperiodic_vtbl());
            mem_w32(p + 20, r[0]);
            ActiveObj *a = hle_active_find_or_add(p);
            a->is_periodic = true;
            r[0] = p;
            return true;
        }
        case 1111: { /* CPeriodic::Start(delay, interval, TCallBack{fn=r3, ptr=[sp]}) */
            ActiveObj *a = hle_active_find_or_add(r[0]);
            a->is_periodic = true;
            a->due_us = rt_now_us() + (uint64_t)r[1];
            a->interval_us = (uint64_t)r[2];
            a->cb_fn = r[3];
            a->cb_ptr = mem_r32(r[13]);
            a->armed = true;
            fprintf(stderr, "[HLE] CPeriodic::Start delay=%u interval=%u fn=0x%08X ptr=0x%08X\n",
                    r[1], r[2], a->cb_fn, a->cb_ptr);
            return true;
        }
        case 926: { /* User::RequestComplete(TRequestStatus*& aStatus, int aReason) */
            uint32_t st = mem_r32(r[0]);
            if (st) mem_w32(st, r[1]);
            mem_w32(r[0], 0);
            return true;
        }
        case 1210: /* User::WaitForRequest(TRequestStatus&) */
            return true;
        case 172: /* RHandleBase::Close() */
            mem_w32(r[0], 0);
            return true;
        case 1426: /* RNotifier::RNotifier() */
            mem_w32(r[0], 0);
            return true;
        case 223: /* RNotifier::Connect() */
            r[0] = 0;
            return true;
        case 150: /* RNotifier::CancelNotifier(TUid) */
            r[0] = 0;
            return true;
        case 1103: /* RNotifier::StartNotifierAndGetResponse(...) -> cancel offline */
            mem_w32(r[1], (uint32_t)KErrCancel);
            return true;

        /* ================= COMPILER SOFT-FLOAT & INT DIV/MOD ================= */
        case 1455: r[0] = f2u(u2f(r[0]) + u2f(r[1])); return true; /* __addsf3 */
        case 1614: r[0] = f2u(u2f(r[0]) - u2f(r[1])); return true; /* __subsf3 */
        case 1571: r[0] = f2u(u2f(r[0]) * u2f(r[1])); return true; /* __mulsf3 */
        case 1513: r[0] = f2u(u2f(r[0]) / u2f(r[1])); return true; /* __divsf3 */
        case 1527: r[0] = (uint32_t)(int32_t)u2f(r[0]); return true; /* __fixsfsi */
        case 1529: r[0] = f2u((float)(int32_t)r[0]); return true; /* __floatsisf */
        case 1525: { /* __extendsfdf2(float) -> FPA double (r0=hi, r1=lo) */
            double d = (double)u2f(r[0]);
            d_to_fpa(d, &r[0], &r[1]);
            return true;
        }
        case 1615: { /* __truncdfsf2(FPA double r0=hi, r1=lo) -> float */
            double d = fpa_to_d(r[0], r[1]);
            r[0] = f2u((float)d);
            return true;
        }
        case 1524: { float a = u2f(r[0]), b = u2f(r[1]); r[0] = (a == b) ? 0u : 1u; return true; } /* __eqsf2: 0 if eq */
        case 1535: { float a = u2f(r[0]), b = u2f(r[1]); r[0] = (a > b) ? 1u : (a < b ? (uint32_t)-1 : 0u); return true; } /* __gtsf2 */
        case 1538: { float a = u2f(r[0]), b = u2f(r[1]); r[0] = (a < b) ? (uint32_t)-1 : (a > b ? 1u : 0u); return true; } /* __lesf2 */
        case 1542: { float a = u2f(r[0]), b = u2f(r[1]); r[0] = (a < b) ? (uint32_t)-1 : (a > b ? 1u : 0u); return true; } /* __ltsf2 */
        case 1514: { /* __divsi3 */
            int32_t a = (int32_t)r[0], b = (int32_t)r[1];
            r[0] = b ? (uint32_t)(a / b) : 0u;
            return true;
        }
        case 1569: { /* __modsi3 */
            int32_t a = (int32_t)r[0], b = (int32_t)r[1];
            r[0] = b ? (uint32_t)(a % b) : 0u;
            return true;
        }
        case 1616: { /* __udivsi3 */
            r[0] = r[1] ? (r[0] / r[1]) : 0u;
            return true;
        }
        case 1617: { /* __umodsi3 */
            r[0] = r[1] ? (r[0] % r[1]) : 0u;
            return true;
        }
    }
    return false;
}
