#include "hle.h"
#include "i18n.h"
#include "symbian.h"
#include "s60_assets.h"
#include "../platform/web_bridge.h"
#include <SDL3/SDL.h>
#include <ctype.h>
#include <zlib.h>

/* ================= VIRTUAL FILE SYSTEM (Symbian paths -> host) ================= */
#define MAX_OPEN_FILES 64
static FILE *s_files[MAX_OPEN_FILES];
static bool  s_file_writable[MAX_OPEN_FILES];
static uint32_t s_fman_vtbl = 0;

static int alloc_file_handle(FILE *f, bool writable) {
    for (int i = 1; i < MAX_OPEN_FILES; i++) {
        if (!s_files[i]) {
            s_files[i] = f;
            s_file_writable[i] = writable;
            return i;
        }
    }
    return 0;
}

typedef struct FindCiCtx {
    const char *dir;
    const char *fname;
    char       *out;
    size_t      out_sz;
    bool        found;
} FindCiCtx;

static SDL_EnumerationResult SDLCALL find_file_ci_cb(void *userdata, const char *dirname, const char *fname) {
    (void)dirname;
    FindCiCtx *ctx = (FindCiCtx *)userdata;
    if (SDL_strcasecmp(fname, ctx->fname) == 0) {
        snprintf(ctx->out, ctx->out_sz, "%s/%s", ctx->dir, fname);
        ctx->found = true;
        return SDL_ENUM_SUCCESS;
    }
    return SDL_ENUM_CONTINUE;
}

/* Case-insensitive file lookup inside a host directory */
static bool find_file_ci(const char *dir, const char *fname, char *out, size_t out_sz) {
    FindCiCtx ctx = { dir, fname, out, out_sz, false };
    SDL_EnumerateDirectory(dir, find_file_ci_cb, &ctx);
    return ctx.found;
}

/* Map Symbian path (e.g. "C:\SYSTEM\apps\6R45\6R45-ZZ01.PAK" or "e:\system\apps\6r45\...") to host path */
static bool map_symbian_path(const char *sym_path, char *host_out, size_t out_sz, bool for_write) {
    /* Extract basename after last '\' or '/' */
    const char *base = sym_path;
    for (const char *p = sym_path; *p; p++) {
        if (*p == '\\' || *p == '/') base = p + 1;
    }
    if (!*base) return false;

    /* User save files (sno.bin, sts.bin) belong strictly in save_dir.
     * Never fall through to app_dir: S60v3 installers (e.g. Snakes HD .sisx)
     * may declare null/placeholder sno.bin/sts.bin entries that are not saves. */
    bool is_save = (SDL_strcasecmp(base, "sno.bin") == 0 || SDL_strcasecmp(base, "sts.bin") == 0);
    if (for_write || is_save) {
        SDL_CreateDirectory(g_rt.save_dir);
        if (find_file_ci(g_rt.save_dir, base, host_out, out_sz)) return true;
        snprintf(host_out, out_sz, "%.*s/%.*s",
                 (int)(out_sz > 64 ? out_sz - 64 : out_sz / 2), g_rt.save_dir,
                 (int)60, base);
        if (for_write) return true;
        if (is_save) return false;
    }
    /* Read-only game assets from app_dir (apps/6r45_1) */
    if (find_file_ci(g_rt.app_dir, base, host_out, out_sz)) return true;

    /* S60 3rd Edition fallback: *.pak -> *.pakc */
    size_t blen = strlen(base);
    if (blen > 4 && SDL_strcasecmp(base + blen - 4, ".pak") == 0) {
        char pakc[280];
        snprintf(pakc, sizeof(pakc), "%.*sc", (int)(sizeof(pakc) - 2), base);
        if (find_file_ci(g_rt.app_dir, pakc, host_out, out_sz)) return true;
    }

    /* S60 3rd / 2nd Edition fallback: 6r45_1.rXX -> 6r45_1b.rXX / 6r45_1.rsc / 6r45_1b.rsc */
    if (SDL_strncasecmp(base, "6r45_1.", 7) == 0 && (base[7] == 'r' || base[7] == 'R')) {
        char s60r[280];
        snprintf(s60r, sizeof(s60r), "6r45_1b.%.*s", (int)(sizeof(s60r) - 10), base + 7);
        if (find_file_ci(g_rt.app_dir, s60r, host_out, out_sz)) return true;
        if (SDL_strcasecmp(base + 7, "r01") == 0 || SDL_strcasecmp(base + 7, "rsc") == 0) {
            static const char *kRscFallbacks[] = {
                "6r45_1.rsc", "6r45_1b.rsc", "6r45.r01", "6r45.rsc",
                "6r45_1.r02", "6r45_1.r03", "6r45_1.r04", "6r45_1.r05",
                "6r45_1b.r02", "6r45_1b.r03", "6r45_1b.r04", "6r45_1b.r05"
            };
            for (size_t k = 0; k < sizeof(kRscFallbacks) / sizeof(kRscFallbacks[0]); k++) {
                if (find_file_ci(g_rt.app_dir, kRscFallbacks[k], host_out, out_sz)) return true;
            }
        }
    }

    /* Fallback: also check apps/6r45 */
    char alt[560];
    snprintf(alt, sizeof(alt), "%.*s/../6r45", (int)(sizeof(alt) - 16), g_rt.app_dir);
    if (find_file_ci(alt, base, host_out, out_sz)) return true;

    snprintf(host_out, out_sz, "%.*s/%.*s",
             (int)(out_sz > 64 ? out_sz - 64 : out_sz / 2), g_rt.save_dir,
             (int)60, base);
    return false;
}

/* ================= SYMBIAN .R01 BINARY RESOURCE READER ================= */
typedef struct RscData {
    uint8_t  *buf;
    size_t    size;
    uint16_t  index_off;
    int       count;
    int       lang_id; /* 1=EN, 2=FR, 3=DE, 4=ES, 5=IT, 6=RU */
    bool      is_s60v3;
    bool      is_i18n_only;
    uint8_t **decoded;
    size_t   *decoded_len;
} RscData;

#define MAX_RSC_FILES 8
static RscData s_rsc[MAX_RSC_FILES];
static RscData s_default_rsc;
static uint8_t s_fallback_ltext[516];

static int parse_rsc_lang_id(const char *path) {
    if (!path) return 1;
    const char *dot = strrchr(path, '.');
    if (dot && (dot[1] == 'r' || dot[1] == 'R') &&
        isdigit((unsigned char)dot[2]) && isdigit((unsigned char)dot[3]) && dot[4] == '\0') {
        int id = (dot[2] - '0') * 10 + (dot[3] - '0');
        return i18n_lang_from_symbian(id);
    }
    return 1;
}

static void rsc_free(RscData *r) {
    if (!r) return;
    if (r->decoded) {
        for (int i = 0; i < r->count; i++) {
            free(r->decoded[i]);
        }
        free(r->decoded);
    }
    free(r->decoded_len);
    free(r->buf);
    memset(r, 0, sizeof(*r));
}

static bool rsc_load_host(RscData *r, const char *path) {
    rsc_free(r);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 24) { fclose(f); return false; }
    uint8_t *b = (uint8_t *)malloc((size_t)sz);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return false; }
    fclose(f);

    int lang_id = parse_rsc_lang_id(path);
    uint32_t magic = 0;
    memcpy(&magic, b, 4);
    if (magic == 0x101F4A6Bu) {
        /* Symbian v3 Compressed Unicode RSS (e.g. S60 3rd Edition 6r45_1b.r01..r161) */
        uint16_t idx_off = 0;
        memcpy(&idx_off, b + sz - 2, 2);
        if (idx_off < 20u || (size_t)idx_off >= (size_t)sz) { free(b); return false; }
        int cnt = ((int)sz - (int)idx_off) / 2 - 1;
        size_t mask_bytes = (size_t)((cnt + 7) / 8);
        if (cnt <= 0 || 19u + mask_bytes > (size_t)idx_off) { free(b); return false; }

        r->buf = b;
        r->size = (size_t)sz;
        r->index_off = idx_off;
        r->count = cnt;
        r->lang_id = lang_id;
        r->is_s60v3 = true;
        r->decoded = (uint8_t **)calloc((size_t)cnt, sizeof(uint8_t *));
        r->decoded_len = (size_t *)calloc((size_t)cnt, sizeof(size_t));
        if (!r->decoded || !r->decoded_len) { rsc_free(r); return false; }

        const uint8_t *bitmask = b + 19;
        for (int i = 0; i < cnt; i++) {
            uint16_t s0 = 0, s1 = 0;
            memcpy(&s0, b + idx_off + i * 2, 2);
            memcpy(&s1, b + idx_off + (i + 1) * 2, 2);
            if (s1 < s0 || s1 > (size_t)sz) continue;
            bool is_c = ((bitmask[i >> 3] >> (i & 7)) & 1u) != 0;
            s60_rsc_decode_entry(b + s0, (size_t)(s1 - s0), is_c,
                                 &r->decoded[i], &r->decoded_len[i]);
        }
        return true;
    }

    uint16_t idx_off = 0;
    memcpy(&idx_off, b, 2);
    if (idx_off >= (size_t)sz) { free(b); return false; }
    r->buf = b;
    r->size = (size_t)sz;
    r->index_off = idx_off;
    r->count = ((int)sz - (int)idx_off) / 2 - 1;
    r->lang_id = lang_id;
    r->is_s60v3 = false;
    return true;
}

static bool rsc_build_fallback_ltext(const char *utf8, const uint8_t **out_ptr, size_t *out_len) {
    if (!utf8) utf8 = "";
    uint16_t tmp[252];
    size_t n = i18n_utf8_to_u16(utf8, tmp, 250u);
    s_fallback_ltext[0] = (uint8_t)n;
    if (n > 0) memcpy(s_fallback_ltext + 1u, tmp, n * 2u);
    *out_ptr = s_fallback_ltext;
    *out_len = 1u + n * 2u;
    return true;
}

static bool rsc_get_entry(const RscData *r, int res_id, const uint8_t **out_ptr, size_t *out_len) {
    if (!r || (!r->buf && !r->is_i18n_only)) return false;
    uint32_t uid_hi = ((uint32_t)res_id) >> 12;
    int raw_idx = (res_id & 0xFFF);

    /* Serve repo/embedded localized strings first for N-Gage 0x5DED8xxx IDs
     * (enables Russian, runtime JSON overrides, and running without .r01..r05 on disk). */
    if (uid_hi != 0x5DCB7u) {
        const char *loc_str = i18n_rsc(r->lang_id, (uint16_t)raw_idx);
        if (loc_str != NULL) {
            return rsc_build_fallback_ltext(loc_str, out_ptr, out_len);
        }
        if (!r->buf) {
            return rsc_build_fallback_ltext("", out_ptr, out_len);
        }
    }

    if (!r->buf) return false;

    if (r->is_s60v3) {
        int s60_idx = 0;
        if (uid_hi == 0x5DCB7u) {
            /* Native S60v3 resource ID (e.g. from .lsc level script) */
            s60_idx = raw_idx;
        } else {
            /* N-Gage 0x5DED8xxx resource ID -> remap to S60v3 index */
            s60_idx = (int)s60_map_ngage_res_id((uint16_t)raw_idx);
            if (s60_idx == 0) {
                return rsc_build_fallback_ltext(s60_fallback_label((uint16_t)raw_idx, r->lang_id), out_ptr, out_len);
            }
        }
        int idx = s60_idx - 1;
        if (idx < 0 || idx >= r->count || !r->decoded || !r->decoded[idx]) {
            return rsc_build_fallback_ltext("", out_ptr, out_len);
        }
        *out_ptr = r->decoded[idx];
        *out_len = r->decoded_len[idx];
        return true;
    }

    int idx = raw_idx - 1;
    if (idx < 0 || idx >= r->count) return false;
    uint16_t s0, s1;
    memcpy(&s0, r->buf + r->index_off + idx * 2, 2);
    memcpy(&s1, r->buf + r->index_off + (idx + 1) * 2, 2);
    if (s1 < s0 || s1 > r->size) return false;
    *out_ptr = r->buf + s0;
    *out_len = (size_t)(s1 - s0);
    return true;
}

static uint32_t s_tmembuf_vtbl = 0;
static uint32_t s_cdir_vtbl = 0;
static uint32_t s_cdesc16_vtbl = 0;

void hle_fs_init(void) {
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (s_files[i]) { fclose(s_files[i]); s_files[i] = NULL; }
        s_file_writable[i] = false;
    }
    for (int i = 0; i < MAX_RSC_FILES; i++) {
        rsc_free(&s_rsc[i]);
    }
    rsc_free(&s_default_rsc);
    s_tmembuf_vtbl = 0;
    s_cdir_vtbl = 0;
    s_cdesc16_vtbl = 0;
    s_fman_vtbl = 0;
    char rpath[512];
    static const char *kDefaultRsc[] = {
        "6r45_1.r01", "6r45_1b.r01", "6r45_1.rsc", "6r45_1b.rsc", "6r45.r01", "6r45.rsc",
        "6r45_1.r02", "6r45_1.r03", "6r45_1.r04", "6r45_1.r05",
        "6r45_1b.r02", "6r45_1b.r03", "6r45_1b.r04", "6r45_1b.r05"
    };
    bool loaded_disk = false;
    for (size_t k = 0; k < sizeof(kDefaultRsc) / sizeof(kDefaultRsc[0]); k++) {
        if (find_file_ci(g_rt.app_dir, kDefaultRsc[k], rpath, sizeof(rpath))) {
            if (rsc_load_host(&s_default_rsc, rpath)) {
                fprintf(stderr, "[FS] loaded default resource file %s (%d entries%s)\n",
                        rpath, s_default_rsc.count, s_default_rsc.is_s60v3 ? ", S60v3 compressed" : "");
                loaded_disk = true;
                break;
            }
        }
    }
    if (!loaded_disk) {
        s_default_rsc.is_i18n_only = true;
        s_default_rsc.lang_id = i18n_get_lang();
        fprintf(stderr, "[FS] using built-in embedded locales (no .rXX on disk)\n");
    }
}

uint32_t hle_rsc_read_des16(int resource_id) {
    const RscData *rd = &s_default_rsc;
    for (int i = MAX_RSC_FILES - 1; i >= 1; i--) {
        if (s_rsc[i].buf || s_rsc[i].is_i18n_only) { rd = &s_rsc[i]; break; }
    }
    const uint8_t *p = NULL;
    size_t len = 0;
    if (!rsc_get_entry(rd, resource_id, &p, &len) || !p || len == 0) {
        return hbufc16_new_cstr("");
    }
    /* Strip LTEXT16 length prefix if a fallback LTEXT buffer was returned */
    if (p == s_fallback_ltext && len >= 1u && len == (size_t)p[0] * 2u + 1u) {
        uint32_t nchars = p[0];
        uint16_t tmp[252];
        if (nchars > 250u) nchars = 250u;
        if (nchars > 0u) memcpy(tmp, p + 1u, (size_t)nchars * 2u);
        return hbufc16_new_u16(tmp, nchars);
    }
    /* Symbian AllocReadResourceAsDes16LC reads raw UTF-16LE bytes (len/2 chars) */
    uint32_t nchars = (uint32_t)(len / 2);
    return hbufc16_new_u16((const uint16_t *)p, nchars);
}

bool hle_rsc_read_u16_str(uint32_t res_id, uint16_t *out, uint32_t cap, uint32_t *out_len) {
    if (!out || cap == 0) return false;
    const RscData *rd = &s_default_rsc;
    for (int i = MAX_RSC_FILES - 1; i >= 1; i--) {
        if (s_rsc[i].buf || s_rsc[i].is_i18n_only) { rd = &s_rsc[i]; break; }
    }
    const uint8_t *p = NULL;
    size_t len = 0;
    if (!rsc_get_entry(rd, (int)res_id, &p, &len) || !p || len == 0) {
        out[0] = 0;
        if (out_len) *out_len = 0;
        return false;
    }
    /* Decode Symbian LTEXT16 ([nchars][optional 0xAB pad][UTF-16LE]) or raw UTF-16LE */
    const uint8_t *chars = p;
    uint32_t nchars = 0;
    uint8_t b0 = p[0];
    if (len == (size_t)b0 * 2u + 1u) {
        nchars = b0;
        chars = p + 1;
    } else if (len == (size_t)b0 * 2u + 2u && p[1] == 0xABu) {
        nchars = b0;
        chars = p + 2;
    } else {
        nchars = (uint32_t)(len / 2u);
        chars = p;
    }
    if (nchars >= cap) nchars = cap - 1u;
    if (nchars > 0) memcpy(out, chars, (size_t)nchars * 2u);
    out[nchars] = 0;
    if (out_len) *out_len = nchars;
    return true;
}

/* ================= TParse helpers ================= */
/* Symbian TParse layout:
   TParseBase: +0 vptr, +4 TInt16 iMod, +6 TInt16 iPresent, +8.. TParseNameBuf iNameBuf (at +12 in TParse!)
   To keep it 100% consistent with our own methods, we store the full path UTF-16 string in a TBuf<256> inside TParse+16! */
static void tparse_get(uint32_t tp, char *out, size_t sz) {
    /* Stored as C string at tp + 16 (TParse is 540 bytes in Symbian!) */
    uint32_t len = mem_r32(tp + 12);
    if (len >= sz) len = (uint32_t)(sz - 1);
    if (len) memcpy(out, mem_ptr(tp + 16), len);
    out[len] = '\0';
}
static void tparse_set_cstr(uint32_t tp, const char *s) {
    uint32_t len = (uint32_t)strlen(s);
    if (len > 250) len = 250;
    mem_w32(tp + 12, len);
    memcpy(mem_ptr(tp + 16), s, len + 1);
    /* Real TBuf16<256> at tp + 264 so FullName() returns a valid const TDesC16& and data lives at tp + 272! */
    mem_w32(tp + 264, (DES_BUF << 28) | len);
    mem_w32(tp + 268, 256);
    for (uint32_t i = 0; i <= len; i++) mem_w16(tp + 272 + i * 2, (uint16_t)(uint8_t)s[i]);
}

/* ================= ESTOR StreamBuf helpers ================= */
/* TMemBuf / MStreamBuf real vtable!
   TMemBuf layout: +0 vptr (s_tmembuf_vtbl), +4 base_ptr, +8 cur_ptr, +12 end_ptr */

static void thunk_membuf_noop(Cpu *cpu, void *ctx) { (void)cpu; (void)ctx; }
static void thunk_membuf_doreadl(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t mb = cpu->r[0], dst = cpu->r[1], maxlen = cpu->r[2];
    uint32_t cur = mem_r32(mb + 8), end = mem_r32(mb + 12);
    uint32_t avail = (cur < end) ? (end - cur) : 0;
    uint32_t take = maxlen < avail ? maxlen : avail;
    if (take) memcpy(mem_ptr(dst), mem_ptr(cur), take);
    mem_w32(mb + 8, cur + take);
    cpu->r[0] = take;
}
static void thunk_membuf_doseekl(Cpu *cpu, void *ctx) {
    /* TStreamPos DoSeekL(TMark aMark, TStreamLocation aLocation, TInt anOffset)
       EStreamBeginning=0, EStreamMark=1, EStreamEnd=2 */
    (void)ctx;
    uint32_t mb = cpu->r[0];
    int loc = (int)cpu->r[2];
    int32_t off = (int32_t)cpu->r[3];
    uint32_t base = mem_r32(mb + 4), cur = mem_r32(mb + 8), end = mem_r32(mb + 12);
    int32_t len = (int32_t)(end - base);
    int32_t pos = (int32_t)(cur - base);
    if (loc == 0) pos = off;
    else if (loc == 1) pos += off;
    else if (loc == 2) pos = len + off;
    if (pos < 0) pos = 0;
    if (pos > len) pos = len;
    mem_w32(mb + 8, base + (uint32_t)pos);
    cpu->r[0] = (uint32_t)pos;
}
static uint32_t get_tmembuf_vtbl(void) {
    if (!s_tmembuf_vtbl) {
        s_tmembuf_vtbl = guest_static_alloc(64);
        uint32_t noop = hle_register_thunk("TMemBuf::noop", thunk_membuf_noop, NULL);
        for (uint32_t o = 8; o < 56; o += 4) mem_w32(s_tmembuf_vtbl + o, noop);
        mem_w32(s_tmembuf_vtbl + 0x10, hle_register_thunk("TMemBuf::DoReadL", thunk_membuf_doreadl, NULL));
        mem_w32(s_tmembuf_vtbl + 0x28, hle_register_thunk("TMemBuf::DoSeekL", thunk_membuf_doseekl, NULL));
    }
    return s_tmembuf_vtbl;
}

/* We tag stream type at [stream + 0]:
   - 0x53544600 | fh (file)
   - 0x53544D00 (inline RMemReadStream: cur at +8, end at +12)
   - OR real guest pointer to a TMemBuf whose [ptr+0] == s_tmembuf_vtbl! */
static uint32_t stream_read_bytes(Cpu *cpu, uint32_t st, void *dst, uint32_t len) {
    uint32_t tag = mem_r32(st + 0);
    if ((tag & 0xFFFFFF00u) == 0x53544600u) {
        int fh = (int)(tag & 0xFFu);
        FILE *f = (fh > 0 && fh < MAX_OPEN_FILES) ? s_files[fh] : NULL;
        if (!f) hle_leave(cpu, KErrBadHandle);
        size_t got = fread(dst, 1, len, f);
        if (got < len && ferror(f)) hle_leave(cpu, KErrGeneral);
        return (uint32_t)got;
    } else if (tag == 0x53544D00u) {
        uint32_t cur = mem_r32(st + 8), end = mem_r32(st + 12);
        uint32_t avail = (cur < end) ? (end - cur) : 0;
        uint32_t take = len < avail ? len : avail;
        if (take) memcpy(dst, mem_ptr(cur), take);
        mem_w32(st + 8, cur + take);
        return take;
    } else if (s_tmembuf_vtbl && mem_valid(tag) && mem_r32(tag) == s_tmembuf_vtbl) {
        uint32_t cur = mem_r32(tag + 8), end = mem_r32(tag + 12);
        uint32_t avail = (cur < end) ? (end - cur) : 0;
        uint32_t take = len < avail ? len : avail;
        if (take) memcpy(dst, mem_ptr(cur), take);
        mem_w32(tag + 8, cur + take);
        return take;
    }
    fprintf(stderr, "[ESTOR WARN] read on uninitialized stream 0x%08X (tag=0x%08X)\n", st, tag);
    hle_leave(cpu, KErrEof);
    return 0;
}

static void stream_write_bytes(Cpu *cpu, uint32_t st, const void *src, uint32_t len) {
    uint32_t tag = mem_r32(st + 0);
    if ((tag & 0xFFFFFF00u) == 0x53544600u) {
        int fh = (int)(tag & 0xFFu);
        FILE *f = (fh > 0 && fh < MAX_OPEN_FILES) ? s_files[fh] : NULL;
        if (!f) hle_leave(cpu, KErrBadHandle);
        if (len && fwrite(src, 1, len, f) != len) hle_leave(cpu, KErrWrite);
        return;
    } else if (tag == 0x53544D00u) {
        uint32_t cur = mem_r32(st + 8), end = mem_r32(st + 12);
        if (cur + len <= end) {
            memcpy(mem_ptr(cur), src, len);
            mem_w32(st + 8, cur + len);
        }
        return;
    }
    hle_leave(cpu, KErrBadHandle);
}

/* ================= CDir (virtual directory listing) ================= */
/* We allocate a guest CDir object:
   +0: vptr, +4: count, +8: entries_base (each TEntry is 544 bytes: +0 iAtt, +4 iSize, +8 iModified(8), +16 iType(12), +28 TBuf<256> iName!) */
#define TENTRY_SIZE 544u
static void thunk_cdir_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t buf = mem_r32(cpu->r[0] + 8);
    if (buf) guest_free(buf);
    if (cpu->r[1] & 1) guest_free(cpu->r[0]);
}

static bool wildcard_ci(const char *s, const char *p) {
    const char *star = NULL, *ss = s;
    while (*s) {
        if (*p == '?' || tolower((unsigned char)*p) == tolower((unsigned char)*s)) { s++; p++; }
        else if (*p == '*') { star = p++; ss = s; }
        else if (star) { p = star + 1; s = ++ss; }
        else return false;
    }
    while (*p == '*') p++;
    return *p == '\0';
}

typedef struct FindWildCtx {
    const char *dir;
    const char *wild;
    int         mode; /* 0 = direct wildcard, 1 = *.pakc -> *.pak, 2 = 6r45_1b.r0x -> 6r45_1.r0x */
    char        matches[128][256];
    uint32_t    sizes[128];
    int         count;
} FindWildCtx;

static uint32_t portable_file_size(const char *dir, const char *fname) {
    char full[512];
    snprintf(full, sizeof(full), "%s/%s", dir, fname);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(full, &info)) {
        return (uint32_t)info.size;
    }
    return 0;
}

static SDL_EnumerationResult SDLCALL find_wild_cb(void *userdata, const char *dirname, const char *fname) {
    (void)dirname;
    FindWildCtx *ctx = (FindWildCtx *)userdata;
    if (ctx->count >= 128) return SDL_ENUM_SUCCESS;
    if (!fname || fname[0] == '.') return SDL_ENUM_CONTINUE;

    if (ctx->mode == 0) {
        if (wildcard_ci(fname, ctx->wild)) {
            if (SDL_strcasecmp(ctx->wild, "6r45_1.r??") == 0) {
                /* Only expose the 5 languages supported by Snakes' menu/tutorial assets (.r01..r05).
                 * S60v3 packages like Snakes HD ship 35+ .rXX files (.r01..r93). */
                size_t dl = strlen(fname);
                if (dl != 10u || fname[8] != '0' || fname[9] < '1' || fname[9] > '5') {
                    return SDL_ENUM_CONTINUE;
                }
            }
            snprintf(ctx->matches[ctx->count], sizeof(ctx->matches[ctx->count]), "%s", fname);
            ctx->sizes[ctx->count] = portable_file_size(ctx->dir, fname);
            ctx->count++;
        }
    } else if (ctx->mode == 1) {
        if (wildcard_ci(fname, "*.pakc")) {
            size_t dl = strlen(fname);
            if (dl > 5 && dl < sizeof(ctx->matches[ctx->count])) {
                /* Expose virtual name without trailing 'c' so pak_unload("6R45-ZZ01.PAK") matches */
                memcpy(ctx->matches[ctx->count], fname, dl - 1);
                ctx->matches[ctx->count][dl - 1] = '\0';
                ctx->sizes[ctx->count] = portable_file_size(ctx->dir, fname);
                ctx->count++;
            }
        }
    } else if (ctx->mode == 2) {
        if (SDL_strncasecmp(fname, "6r45_1b.r", 9) == 0 &&
            strlen(fname) == 11 &&
            fname[9] == '0' &&
            fname[10] >= '1' && fname[10] <= '5') {
            snprintf(ctx->matches[ctx->count], sizeof(ctx->matches[ctx->count]),
                     "6r45_1.r%c%c", fname[9], fname[10]);
            ctx->sizes[ctx->count] = portable_file_size(ctx->dir, fname);
            ctx->count++;
        }
    }
    return SDL_ENUM_CONTINUE;
}

/* ================= CDesC16ArrayFlat ================= */
static void thunk_cdesc16_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t self = cpu->r[0];
    uint32_t cnt = mem_r32(self + 4), buf = mem_r32(self + 8);
    for (uint32_t i = 0; i < cnt; i++) guest_free(mem_r32(buf + i * 4));
    guest_free(buf);
    if (cpu->r[1] & 1) guest_free(self);
}
static void thunk_cdesc16_mdca_count(Cpu *cpu, void *ctx) {
    (void)ctx;
    cpu->r[0] = mem_r32(cpu->r[0] + 4);
}
static void thunk_cdesc16_mdca_point(Cpu *cpu, void *ctx) {
    /* TPtrC16 MdcaPoint(TInt aIndex) const -> returns TPtrC16 in {r0, r1} */
    (void)ctx;
    uint32_t self = cpu->r[0], idx = cpu->r[1];
    uint32_t hbuf = mem_r32(mem_r32(self + 8) + idx * 4);
    cpu->r[0] = (DES_PTRC << 28) | des_len(hbuf);
    cpu->r[1] = des_data_addr(hbuf);
}

bool hle_fs(Cpu *cpu, const char *dll, int ord, const char *name) {
    (void)name;
    uint32_t *r = cpu->r;

    if (strcmp(dll, "EFSRV") == 0) {
        switch (ord) {
            case 18: /* RFs::Connect(int) */
                mem_w32(r[0], 0x1000u);
                r[0] = 0;
                return true;
            case 15: { /* RFsBase::Close() -> could be RFile (1..63) or RFs (0x1000) */
                int fh = (int)mem_r32(r[0]);
                if (fh >= 1 && fh < MAX_OPEN_FILES && s_files[fh]) {
                    bool was_writable = s_file_writable[fh];
                    fclose(s_files[fh]);
                    s_files[fh] = NULL;
                    s_file_writable[fh] = false;
                    if (was_writable) web_bridge_schedule_fs_sync();
                }
                mem_w32(r[0], 0);
                return true;
            }
            case 121: { /* RFile::Open(RFs&, const TDesC16& name, uint mode) */
                char sym[512], host[512];
                des16_to_cstr(r[2], sym, sizeof(sym));
                bool want_write = (r[3] & 0x200) != 0; /* EFileWrite */
                bool exists = map_symbian_path(sym, host, sizeof(host), want_write);
                FILE *f = fopen(host, want_write ? "r+b" : "rb");
                if (!f && want_write && exists) f = fopen(host, "rb");
                if (!f) {
                    fprintf(stderr, "[FS] RFile::Open('%s') -> NOT FOUND (%s)\n", sym, host);
                    r[0] = (uint32_t)KErrNotFound;
                    return true;
                }
                int fh = alloc_file_handle(f, want_write);
                mem_w32(r[0], (uint32_t)fh);
                if (g_rt.trace_hle) fprintf(stderr, "[FS] RFile::Open('%s') -> %s (fh=%d)\n", sym, host, fh);
                r[0] = 0;
                return true;
            }
            case 25: { /* RFile::Create(RFs&, const TDesC16& name, uint mode) */
                char sym[512], host[512];
                des16_to_cstr(r[2], sym, sizeof(sym));
                map_symbian_path(sym, host, sizeof(host), true);
                FILE *f = fopen(host, "w+b");
                if (!f) { r[0] = (uint32_t)KErrAccessDenied; return true; }
                int fh = alloc_file_handle(f, true);
                mem_w32(r[0], (uint32_t)fh);
                r[0] = 0;
                return true;
            }
            case 136: /* RFile::Read(TDes8&) const */
            case 138: /* RFile::Read(TDes8&, int len) const */
            case 140: { /* RFile::Read(int pos, TDes8&) const */
                int fh = (int)mem_r32(r[0]);
                FILE *f = (fh > 0 && fh < MAX_OPEN_FILES) ? s_files[fh] : NULL;
                if (!f) { r[0] = (uint32_t)KErrBadHandle; return true; }
                uint32_t des = (ord == 140) ? r[2] : r[1];
                if (ord == 140) fseek(f, (long)r[1], SEEK_SET);
                uint32_t want = (ord == 138) ? r[2] : des_maxlen(des);
                uint32_t maxl = des_maxlen(des);
                if (want > maxl) want = maxl;
                size_t got = want ? fread(mem_ptr(des_data_addr(des)), 1, want, f) : 0;
                des_set_len(des, (uint32_t)got);
                r[0] = 0;
                return true;
            }
            case 194: /* RFile::Write(const TDesC8&) */
            case 198: { /* RFile::Write(int pos, const TDesC8&) */
                int fh = (int)mem_r32(r[0]);
                FILE *f = (fh > 0 && fh < MAX_OPEN_FILES) ? s_files[fh] : NULL;
                if (!f) { r[0] = (uint32_t)KErrBadHandle; return true; }
                uint32_t des = (ord == 198) ? r[2] : r[1];
                if (ord == 198) fseek(f, (long)r[1], SEEK_SET);
                uint32_t len = des_len(des);
                if (len) fwrite(mem_ptr(des_data_addr(des)), 1, len, f);
                r[0] = 0;
                return true;
            }
            case 162: { /* RFile::Seek(TSeek mode, int& pos) const */
                int fh = (int)mem_r32(r[0]);
                FILE *f = (fh > 0 && fh < MAX_OPEN_FILES) ? s_files[fh] : NULL;
                if (!f) { r[0] = (uint32_t)KErrBadHandle; return true; }
                /* Symbian TSeek: ESeekAddress=0, ESeekStart=1, ESeekCurrent=2, ESeekEnd=3 */
                int whence = (r[1] == 1) ? SEEK_SET : (r[1] == 2) ? SEEK_CUR : SEEK_END;
                int32_t off = (int32_t)mem_r32(r[2]);
                fseek(f, off, whence);
                mem_w32(r[2], (uint32_t)ftell(f));
                r[0] = 0;
                return true;
            }
            case 185: { /* RFile::Size(int& aSize) const */
                int fh = (int)mem_r32(r[0]);
                FILE *f = (fh > 0 && fh < MAX_OPEN_FILES) ? s_files[fh] : NULL;
                if (!f) { r[0] = (uint32_t)KErrBadHandle; return true; }
                long cur = ftell(f);
                fseek(f, 0, SEEK_END);
                long sz = ftell(f);
                fseek(f, cur, SEEK_SET);
                mem_w32(r[1], (uint32_t)sz);
                r[0] = 0;
                return true;
            }
            case 39: { /* RFs::Entry(const TDesC16& path, TEntry& entry) const */
                char sym[512], host[512];
                des16_to_cstr(r[1], sym, sizeof(sym));
                SDL_PathInfo info;
                if (!map_symbian_path(sym, host, sizeof(host), false) || !SDL_GetPathInfo(host, &info)) {
                    r[0] = (uint32_t)KErrNotFound;
                    return true;
                }
                mem_w32(r[2] + 0, 0); /* iAtt */
                mem_w32(r[2] + 4, (uint32_t)info.size);
                r[0] = 0;
                return true;
            }
            case 29: { /* RFs::Delete(const TDesC16&) */
                char sym[512], host[512];
                des16_to_cstr(r[1], sym, sizeof(sym));
                if (map_symbian_path(sym, host, sizeof(host), true)) {
                    remove(host);
                    web_bridge_schedule_fs_sync();
                }
                r[0] = 0;
                return true;
            }
            case 85: /* RFs::MkDirAll(const TDesC16&) */
            case 155: /* RFs::RmDir(const TDesC16&) */
                r[0] = 0;
                return true;
            case 28: /* RFs::DefaultPath(TDes16&) const */
                des16_copy_cstr(r[1], "C:\\SYSTEM\\APPS\\6R45\\");
                r[0] = 0;
                return true;
            case 34: { /* RFs::DriveList(TBuf8<26>&) const */
                uint8_t drives[26];
                memset(drives, 0, sizeof(drives));
                drives[2] = 1; /* C: */
                drives[4] = 1; /* E: */
                des8_copy_bytes(r[1], drives, 26);
                r[0] = 0;
                return true;
            }
            case 78: /* static RFs::IsValidDrive(int aDrive) -> arg in r[0]! */
                r[0] = (r[0] == 2 || r[0] == 4) ? 1 : 0;
                return true;
            case 193: /* RFs::Volume(TVolumeInfo&, int drive) const */
                /* TVolumeInfo: +0 TDriveInfo(16), +16 iUniqueID, +20 TInt64 iSize, +28 TInt64 iFree */
                mem_w32(r[1] + 20, 64 * 1024 * 1024); mem_w32(r[1] + 24, 0);
                mem_w32(r[1] + 28, 32 * 1024 * 1024); mem_w32(r[1] + 32, 0);
                r[0] = (r[2] == 2 || r[2] == 4) ? 0u : (uint32_t)KErrNotReady;
                return true;
            case 212: /* TVolumeInfo::TVolumeInfo() */
            case 227: /* TEntry::TEntry() */
                return true;
            case 106: { /* CFileMan::NewL(RFs&) */
                if (!s_fman_vtbl) {
                    s_fman_vtbl = guest_static_alloc(16);
                    mem_w32(s_fman_vtbl + 8, hle_register_thunk("CFileMan::~CFileMan", thunk_cdir_dtor, NULL));
                }
                uint32_t p = guest_alloc_zero(32);
                mem_w32(p, s_fman_vtbl);
                r[0] = p;
                return true;
            }
            case 21: /* CFileMan::Copy(...) */
                r[0] = 0;
                return true;

            /* TFindFile & CDir */
            case 217: /* TFindFile::TFindFile(RFs&) */
                mem_w32(r[0], r[1]);
                return true;
            case 46: { /* TFindFile::FindWildByDir(const TDesC16& wild, const TDesC16& path, CDir*& dir) */
                char wild[256], dirp[256];
                des16_to_cstr(r[1], wild, sizeof(wild));
                des16_to_cstr(r[2], dirp, sizeof(dirp));
                SDL_PathInfo dinfo;
                if (!SDL_GetPathInfo(g_rt.app_dir, &dinfo) || dinfo.type != SDL_PATHTYPE_DIRECTORY) {
                    r[0] = (uint32_t)KErrNotFound;
                    return true;
                }
                FindWildCtx fctx;
                memset(&fctx, 0, sizeof(fctx));
                fctx.dir  = g_rt.app_dir;
                fctx.wild = wild;
                fctx.mode = 0;
                if (SDL_strcasecmp(wild, "6r45_1.r??") == 0) {
                    /* All 6 locales (.r01..r05, .r16) are built into port/lang/*.json */
                    static const char *kBuiltInRsc[I18N_LANG_COUNT] = {
                        "6r45_1.r01", "6r45_1.r02", "6r45_1.r03",
                        "6r45_1.r04", "6r45_1.r05", "6r45_1.r16"
                    };
                    fctx.count = 0;
                    for (int k = 0; k < I18N_LANG_COUNT; k++) {
                        snprintf(fctx.matches[fctx.count], sizeof(fctx.matches[fctx.count]),
                                 "%s", kBuiltInRsc[k]);
                        fctx.sizes[fctx.count] = 16384u;
                        fctx.count++;
                    }
                } else {
                    SDL_EnumerateDirectory(g_rt.app_dir, find_wild_cb, &fctx);
                    if (fctx.count == 0 && SDL_strcasecmp(wild, "*.pak") == 0) {
                        fctx.mode = 1;
                        SDL_EnumerateDirectory(g_rt.app_dir, find_wild_cb, &fctx);
                    }
                }
                int n = fctx.count;
                /* Deterministic alphabetical order across Linux/Windows/macOS/Android (matches Symbian ESortByName) */
                for (int i = 0; i < n - 1; i++) {
                    for (int j = i + 1; j < n; j++) {
                        if (SDL_strcasecmp(fctx.matches[i], fctx.matches[j]) > 0) {
                            char tmp_name[256];
                            memcpy(tmp_name, fctx.matches[i], sizeof(tmp_name));
                            memcpy(fctx.matches[i], fctx.matches[j], sizeof(fctx.matches[i]));
                            memcpy(fctx.matches[j], tmp_name, sizeof(fctx.matches[j]));
                            uint32_t tmp_sz = fctx.sizes[i];
                            fctx.sizes[i] = fctx.sizes[j];
                            fctx.sizes[j] = tmp_sz;
                        }
                    }
                }
                if (n == 0) {
                    mem_w32(r[3], 0);
                    r[0] = (uint32_t)KErrNotFound;
                    return true;
                }
                if (!s_cdir_vtbl) {
                    s_cdir_vtbl = guest_static_alloc(16);
                    mem_w32(s_cdir_vtbl + 8, hle_register_thunk("CDir::~CDir", thunk_cdir_dtor, NULL));
                }
                uint32_t cdir = guest_alloc_zero(16);
                uint32_t ents = guest_alloc_zero((uint32_t)n * TENTRY_SIZE);
                mem_w32(cdir + 0, s_cdir_vtbl);
                mem_w32(cdir + 4, (uint32_t)n);
                mem_w32(cdir + 8, ents);
                for (int i = 0; i < n; i++) {
                    uint32_t e = ents + (uint32_t)i * TENTRY_SIZE;
                    mem_w32(e + 0, 0);
                    mem_w32(e + 4, fctx.sizes[i]);
                    /* TEntry::iName is TBufC<256> at offset +28 (iAtt(4)+iSize(4)+iModified(8)+iType(12)=28) */
                    uint32_t nl = (uint32_t)strlen(fctx.matches[i]);
                    mem_w32(e + 28, (DES_BUFC << 28) | nl);
                    for (uint32_t j = 0; j < nl; j++) mem_w16(e + 32 + j * 2, (uint16_t)(uint8_t)fctx.matches[i][j]);
                }
                mem_w32(r[3], cdir);
                /* Populate TFindFile::iFile (TParse at r[0] + 4) with the matched directory */
                tparse_set_cstr(r[0] + 4, dirp);
                if (g_rt.trace_hle) fprintf(stderr, "[FS] FindWildByDir('%s', '%s') -> %d files\n", wild, dirp, n);
                r[0] = 0;
                return true;
            }
            case 24: /* CDir::Count() const */
                r[0] = mem_r32(r[0] + 4);
                return true;
            case 1: /* CDir::operator[](int) const */
                r[0] = mem_r32(r[0] + 8) + r[1] * TENTRY_SIZE;
                return true;

            /* TParse / TParseBase */
            case 230: /* TParse::TParse() */
                tparse_set_cstr(r[0], "");
                return true;
            case 183: { /* TParse::Set(const TDesC16& name, const TDesC16* related, const TDesC16* def) */
                /* Symbian component merge: drive, path, stem, ext (precedence n1 > n2 > n3) */
                const char *inputs[3] = { "", "", "" };
                char b0[256] = "", b1[256] = "", b2[256] = "";
                if (r[1]) { des16_to_cstr(r[1], b0, sizeof(b0)); inputs[0] = b0; }
                if (r[2]) { des16_to_cstr(r[2], b1, sizeof(b1)); inputs[1] = b1; }
                if (r[3]) { des16_to_cstr(r[3], b2, sizeof(b2)); inputs[2] = b2; }
                char drv[8] = "", path[200] = "", stem[128] = "", ext[64] = "";
                for (int k = 2; k >= 0; k--) {
                    const char *s = inputs[k];
                    if (!*s) continue;
                    const char *p = s;
                    if (isalpha((unsigned char)p[0]) && p[1] == ':') {
                        drv[0] = p[0]; drv[1] = ':'; drv[2] = '\0';
                        p += 2;
                    }
                    const char *ls = strrchr(p, '\\');
                    if (ls) {
                        size_t pl = (size_t)(ls - p + 1);
                        if (pl >= sizeof(path)) pl = sizeof(path) - 1;
                        memcpy(path, p, pl); path[pl] = '\0';
                        p = ls + 1;
                    }
                    if (*p) {
                        const char *dot = strrchr(p, '.');
                        if (dot) {
                            if (dot > p) {
                                size_t sl = (size_t)(dot - p);
                                if (sl >= sizeof(stem)) sl = sizeof(stem) - 1;
                                memcpy(stem, p, sl); stem[sl] = '\0';
                            }
                            snprintf(ext, sizeof(ext), "%s", dot);
                        } else {
                            snprintf(stem, sizeof(stem), "%s", p);
                        }
                    }
                }
                char comb[512];
                snprintf(comb, sizeof(comb), "%s%s%s%s", drv, path, stem, ext);
                tparse_set_cstr(r[0], comb);
                r[0] = 0;
                return true;
            }
            case 3: { /* TParseBase::AddDir(const TDesC16&) */
                char cur[256], add[128], comb[512];
                tparse_get(r[0], cur, sizeof(cur));
                des16_to_cstr(r[1], add, sizeof(add));
                snprintf(comb, sizeof(comb), "%s%s\\", cur, add);
                tparse_set_cstr(r[0], comb);
                r[0] = 0;
                return true;
            }
            case 128: { /* TParseBase::PopDir() */
                char cur[256];
                tparse_get(r[0], cur, sizeof(cur));
                size_t l = strlen(cur);
                if (l > 0 && cur[l - 1] == '\\') cur[--l] = '\0';
                char *ls = strrchr(cur, '\\');
                if (ls) ls[1] = '\0';
                tparse_set_cstr(r[0], cur);
                r[0] = 0;
                return true;
            }
            /* FullName() returns `const TDesC&` (pointer in r0, this in r0!) */
            case 51: { /* FullName() */
                uint32_t tp = r[0];
                r[0] = tp + 264;
                return true;
            }
            case 33: { /* DriveAndPath() -> returns TPtrC16 in {r0, r1} */
                uint32_t tp = r[0];
                char cur[256]; tparse_get(tp, cur, sizeof(cur));
                char *ls = strrchr(cur, '\\');
                uint32_t len = ls ? (uint32_t)(ls - cur + 1) : 0;
                r[0] = (DES_PTRC << 28) | len;
                r[1] = tp + 272;
                return true;
            }
            case 127: { /* Path() -> returns TPtrC16 in {r0, r1} */
                uint32_t tp = r[0];
                char cur[256]; tparse_get(tp, cur, sizeof(cur));
                char *colon = strchr(cur, ':');
                uint32_t start = colon ? (uint32_t)(colon - cur + 1) : 0;
                char *ls = strrchr(cur, '\\');
                uint32_t end = ls ? (uint32_t)(ls - cur + 1) : start;
                uint32_t len = (end > start) ? (end - start) : 0;
                r[0] = (DES_PTRC << 28) | len;
                r[1] = tp + 272 + start * 2;
                return true;
            }
            case 92: { /* NameAndExt() -> returns TPtrC16 in {r0, r1} */
                uint32_t tp = r[0];
                char cur[256]; tparse_get(tp, cur, sizeof(cur));
                char *ls = strrchr(cur, '\\');
                uint32_t start = ls ? (uint32_t)(ls - cur + 1) : 0;
                uint32_t total = (uint32_t)strlen(cur);
                r[0] = (DES_PTRC << 28) | (total - start);
                r[1] = tp + 272 + start * 2;
                return true;
            }
            case 102: { /* Name() -> returns TPtrC16 in {r0, r1} */
                uint32_t tp = r[0];
                char cur[256]; tparse_get(tp, cur, sizeof(cur));
                char *ls = strrchr(cur, '\\');
                uint32_t start = ls ? (uint32_t)(ls - cur + 1) : 0;
                char *dot = strrchr(cur + start, '.');
                uint32_t end = dot ? (uint32_t)(dot - cur) : (uint32_t)strlen(cur);
                r[0] = (DES_PTRC << 28) | (end - start);
                r[1] = tp + 272 + start * 2;
                return true;
            }
        }
    }

    if (strcmp(dll, "ESTOR") == 0) {
        switch (ord) {
            case 515: /* TMemBuf::TMemBuf() */
                mem_w32(r[0] + 0, get_tmembuf_vtbl());
                mem_w32(r[0] + 4, 0);
                mem_w32(r[0] + 8, 0);
                mem_w32(r[0] + 12, 0);
                return true;
            case 516: /* RFileBuf::RFileBuf() */
                return true;
            case 419: /* TMemBuf::Set(uchar* ptr, uchar* end, int mode) */
                mem_w32(r[0] + 0, get_tmembuf_vtbl());
                mem_w32(r[0] + 4, r[1]);
                mem_w32(r[0] + 8, r[1]);
                mem_w32(r[0] + 12, r[2]);
                return true;
            case 490: /* RMemReadStream::RMemReadStream(const void* ptr, int len) */
                mem_w32(r[0] + 0, 0x53544D00u);
                mem_w32(r[0] + 8, r[1]);
                mem_w32(r[0] + 12, r[1] + r[2]);
                return true;
            case 21: /* RFileReadStream::Attach(RFile&, int pos) */
            case 22: { /* RFileWriteStream::Attach(RFile&, int pos) */
                int fh = (int)mem_r32(r[1]);
                if (fh >= 1 && fh < MAX_OPEN_FILES && s_files[fh]) fseek(s_files[fh], (long)r[2], SEEK_SET);
                mem_w32(r[1], 0); /* Symbian Attach transfers ownership of RFile handle */
                mem_w32(r[0] + 0, 0x53544600u | (uint32_t)(fh & 0xFF));
                return true;
            }
            case 392: { /* RFileWriteStream::Replace(RFs&, const TDesC16& name, uint mode) */
                char sym[512], host[512];
                des16_to_cstr(r[2], sym, sizeof(sym));
                map_symbian_path(sym, host, sizeof(host), true);
                FILE *f = fopen(host, "w+b");
                if (!f) { r[0] = (uint32_t)KErrAccessDenied; return true; }
                int fh = alloc_file_handle(f, true);
                mem_w32(r[0] + 0, 0x53544600u | (uint32_t)(fh & 0xFF));
                fprintf(stderr, "[FS] Save/Replace('%s') -> %s (fh=%d)\n", sym, host, fh);
                r[0] = 0;
                return true;
            }
            case 37: /* RWriteStream::Close() */
            case 378: { /* RReadStream::Release() */
                uint32_t tag = mem_r32(r[0] + 0);
                if ((tag & 0xFFFFFF00u) == 0x53544600u) {
                    int fh = (int)(tag & 0xFFu);
                    if (fh >= 1 && fh < MAX_OPEN_FILES && s_files[fh]) {
                        bool was_writable = s_file_writable[fh];
                        fclose(s_files[fh]);
                        s_files[fh] = NULL;
                        s_file_writable[fh] = false;
                        if (was_writable) web_bridge_schedule_fs_sync();
                    }
                }
                mem_w32(r[0] + 0, 0);
                return true;
            }
            case 350: { /* RReadStream::ReadInt8L() */
                int8_t v = 0;
                stream_read_bytes(cpu, r[0], &v, 1);
                r[0] = (uint32_t)(int32_t)v;
                return true;
            }
            case 348: { /* RReadStream::ReadInt16L() */
                int16_t v = 0;
                stream_read_bytes(cpu, r[0], &v, 2);
                r[0] = (uint32_t)(int32_t)v;
                return true;
            }
            case 367: { /* RReadStream::ReadUint32L() */
                uint32_t v = 0;
                stream_read_bytes(cpu, r[0], &v, 4);
                r[0] = v;
                return true;
            }
            case 355: { /* RReadStream::ReadL(TDes8&) */
                uint32_t ml = des_maxlen(r[1]);
                uint32_t got = stream_read_bytes(cpu, r[0], mem_ptr(des_data_addr(r[1])), ml);
                des_set_len(r[1], got);
                return true;
            }
            case 356: { /* RReadStream::ReadL(TDes8&, TChar delim) */
                uint32_t ml = des_maxlen(r[1]), dst = des_data_addr(r[1]);
                uint8_t delim = (uint8_t)r[2];
                uint32_t n = 0;
                while (n < ml) {
                    uint8_t ch = 0;
                    if (stream_read_bytes(cpu, r[0], &ch, 1) == 0) {
                        if (n == 0) hle_leave(cpu, KErrEof);
                        break;
                    }
                    mem_w8(dst + n++, ch);
                    if (ch == delim) break;
                }
                des_set_len(r[1], n);
                return true;
            }
            case 360: { /* RReadStream::ReadL(TDes16&, int len) */
                uint32_t want = r[2], ml = des_maxlen(r[1]);
                if (want > ml) want = ml;
                uint32_t got = stream_read_bytes(cpu, r[0], mem_ptr(des_data_addr(r[1])), want * 2);
                des_set_len(r[1], got / 2);
                return true;
            }
            case 442: { /* RWriteStream::WriteInt16L(int) */
                int16_t v = (int16_t)r[1];
                stream_write_bytes(cpu, r[0], &v, 2);
                return true;
            }
            case 443: /* RWriteStream::WriteInt32L(long) */
            case 461: { /* RWriteStream::WriteUint32L(ulong) */
                uint32_t v = r[1];
                stream_write_bytes(cpu, r[0], &v, 4);
                return true;
            }
            case 451: /* RWriteStream::WriteL(const TDesC8&) */
                stream_write_bytes(cpu, r[0], mem_ptr(des_data_addr(r[1])), des_len(r[1]));
                return true;
            case 453: /* RWriteStream::WriteL(const TDesC16&) */
                stream_write_bytes(cpu, r[0], mem_ptr(des_data_addr(r[1])), des_len(r[1]) * 2);
                return true;
            case 454: /* RWriteStream::WriteL(const TDesC16&, int len) */
                stream_write_bytes(cpu, r[0], mem_ptr(des_data_addr(r[1])), r[2] * 2);
                return true;
        }
    }

    if (strcmp(dll, "BAFL") == 0) {
        switch (ord) {
            case 158: /* RResourceFile::RResourceFile() */
                mem_w32(r[0], 0);
                return true;
            case 92: { /* RResourceFile::OpenL(RFs&, const TDesC16& name) */
                char sym[512], host[512];
                des16_to_cstr(r[2], sym, sizeof(sym));
                int req_lang = parse_rsc_lang_id(sym);
                int slot = -1;
                for (int i = 1; i < MAX_RSC_FILES; i++) {
                    if (!s_rsc[i].buf && !s_rsc[i].is_i18n_only) { slot = i; break; }
                }
                if (slot < 0) {
                    hle_leave(cpu, KErrNotFound);
                }
                if (map_symbian_path(sym, host, sizeof(host), false) &&
                    rsc_load_host(&s_rsc[slot], host)) {
                    s_rsc[slot].lang_id = req_lang;
                    s_rsc[slot].is_i18n_only = false;
                    mem_w32(r[0], (uint32_t)slot);
                    fprintf(stderr, "[BAFL] RResourceFile::OpenL('%s') -> %s (slot=%d, lang=%s, %d entries)\n",
                            sym, host, slot, i18n_lang_code(req_lang), s_rsc[slot].count);
                } else {
                    /* Virtual built-in locale resource (e.g. .R16 Russian, or no .rXX files on disk) */
                    rsc_free(&s_rsc[slot]);
                    s_rsc[slot].is_i18n_only = true;
                    s_rsc[slot].lang_id = req_lang;
                    mem_w32(r[0], (uint32_t)slot);
                    fprintf(stderr, "[BAFL] RResourceFile::OpenL('%s') -> embedded i18n (slot=%d, lang=%s)\n",
                            sym, slot, i18n_lang_code(req_lang));
                }
                return true;
            }
            case 12: { /* RResourceFile::Close() */
                int slot = (int)mem_r32(r[0]);
                if (slot > 0 && slot < MAX_RSC_FILES) {
                    rsc_free(&s_rsc[slot]);
                }
                mem_w32(r[0], 0);
                return true;
            }
            case 14: /* RResourceFile::ConfirmSignatureL(int) */
                return true;
            case 3: { /* RResourceFile::AllocReadLC(int resId) const -> HBufC8* */
                int slot = (int)mem_r32(r[0]);
                const RscData *rd = (slot > 0 && slot < MAX_RSC_FILES &&
                                     (s_rsc[slot].buf || s_rsc[slot].is_i18n_only))
                                    ? &s_rsc[slot] : &s_default_rsc;
                const uint8_t *p = NULL;
                size_t len = 0;
                if (!rsc_get_entry(rd, (int)r[1], &p, &len)) {
                    fprintf(stderr, "[BAFL WARN] AllocReadLC(0x%X) not found\n", r[1]);
                    hle_leave(cpu, KErrNotFound);
                }
                uint32_t hb = hbufc8_new_bytes(p, (uint32_t)len);
                cpu->cleanup[cpu->cleanup_depth++] = (CleanupItem){ 1, hb };
                r[0] = hb;
                return true;
            }
            case 126: { /* TResourceReader::SetBuffer(const TDesC8* aBuf) */
                uint32_t d = des_data_addr(r[1]), l = des_len(r[1]);
                mem_w32(r[0] + 0, d);
                mem_w32(r[0] + 4, d + l);
                return true;
            }
            case 100: { /* TResourceReader::ReadHBufC16L() -> LTEXT16 in Symbian RSC */
                uint32_t cur = mem_r32(r[0] + 0), end = mem_r32(r[0] + 4);
                if (cur >= end) {
                    uint32_t hb = guest_alloc_zero(8);
                    mem_w32(hb, (DES_BUFC << 28) | 0u);
                    r[0] = hb;
                    return true;
                }
                uint32_t nchars = mem_r8(cur++);
                if (nchars == 0) {
                    mem_w32(r[0] + 0, cur);
                    uint32_t hb = guest_alloc_zero(8);
                    mem_w32(hb, (DES_BUFC << 28) | 0u);
                    r[0] = hb;
                    return true;
                }
                /* Symbian LTEXT16: uncompressed RCOMP inserts a 0xAB pad byte when UTF-16LE starts
                 * on an odd byte; S60v3 compressed RSS entries omit padding. Match exact remaining size
                 * so unpadded strings starting with U+00AB ('«') are never corrupted. */
                uint32_t rem = (uint32_t)(end - cur);
                if (rem == nchars * 2u + 1u && mem_r8(cur) == 0xABu) {
                    cur++;
                    rem--;
                }
                if (nchars * 2u > rem) nchars = rem / 2u;
                uint32_t hb = guest_alloc_zero(4 + nchars * 2u + 4);
                mem_w32(hb, (DES_BUFC << 28) | nchars);
                if (nchars > 0) {
                    memcpy(mem_ptr(hb + 4), mem_ptr(cur), nchars * 2u);
                    cur += nchars * 2u;
                }
                mem_w32(r[0] + 0, cur);
                r[0] = hb;
                return true;
            }
            case 83: { /* BaflUtils::NearestLanguageFile(const RFs&, TBuf<256>& aName) */
                /* All 6 locales (EN/FR/DE/ES/IT/RU) are built-in; keep recognized .Rxx extension */
                char s[256];
                des16_to_cstr(r[1], s, sizeof(s));
                char *dot = strrchr(s, '.');
                if (dot) {
                    int lang_id = parse_rsc_lang_id(s);
                    int sym = i18n_lang_to_symbian(lang_id);
                    snprintf(dot, sizeof(s) - (size_t)(dot - s), ".r%02d", sym);
                }
                des16_copy_cstr(r[1], s);
                return true;
            }
            case 166: { /* CDesC16ArrayFlat::CDesC16ArrayFlat(int gran) */
                if (!s_cdesc16_vtbl) {
                    s_cdesc16_vtbl = guest_static_alloc(32);
                    mem_w32(s_cdesc16_vtbl + 8,  hle_register_thunk("CDesC16Array::~", thunk_cdesc16_dtor, NULL));
                    mem_w32(s_cdesc16_vtbl + 12, hle_register_thunk("CDesC16Array::MdcaCount", thunk_cdesc16_mdca_count, NULL));
                    mem_w32(s_cdesc16_vtbl + 16, hle_register_thunk("CDesC16Array::MdcaPoint", thunk_cdesc16_mdca_point, NULL));
                }
                mem_w32(r[0] + 0, s_cdesc16_vtbl);
                mem_w32(r[0] + 4, 0);
                mem_w32(r[0] + 8, guest_alloc_zero(256 * 4));
                mem_w32(r[0] + 12, 256);
                return true;
            }
            case 7: { /* CDesC16Array::AppendL(const TDesC16&) */
                uint32_t self = r[0], cnt = mem_r32(self + 4), cap = mem_r32(self + 12), buf = mem_r32(self + 8);
                if (cnt >= cap) {
                    cap = cap ? cap * 2 : 64;
                    buf = guest_realloc(buf, cap * 4);
                    mem_w32(self + 8, buf);
                    mem_w32(self + 12, cap);
                }
                uint32_t len = des_len(r[1]);
                uint32_t hb = guest_alloc_zero(4 + len * 2 + 2);
                mem_w32(hb, (DES_BUFC << 28) | len);
                if (len) memcpy(mem_ptr(hb + 4), mem_ptr(des_data_addr(r[1])), len * 2);
                mem_w32(buf + cnt * 4, hb);
                mem_w32(self + 4, cnt + 1);
                return true;
            }
        }
    }

    if (strcmp(dll, "EZLIB") == 0) {
        switch (ord) {
            case 5: { /* CEZDecompressor::DecompressL(TDes8& out, const TDesC8& in) */
                uLongf dst_len = des_maxlen(r[0]);
                uLong src_len = des_len(r[1]);
                int zret = uncompress(mem_ptr(des_data_addr(r[0])), &dst_len,
                                      mem_ptr(des_data_addr(r[1])), src_len);
                if (zret != Z_OK) {
                    fprintf(stderr, "[EZLIB] uncompress failed (%d, src=%lu dstmax=%lu)\n",
                            zret, (unsigned long)src_len, (unsigned long)des_maxlen(r[0]));
                    hle_leave(cpu, KErrCorrupt);
                }
                des_set_len(r[0], (uint32_t)dst_len);
                return true;
            }
            case 4: { /* CEZCompressor::CompressL(TDes8& out, const TDesC8& in, int level) */
                uLongf dst_len = des_maxlen(r[0]);
                uLong src_len = des_len(r[1]);
                int zret = compress2(mem_ptr(des_data_addr(r[0])), &dst_len,
                                     mem_ptr(des_data_addr(r[1])), src_len, (int)r[2]);
                if (zret != Z_OK) hle_leave(cpu, KErrGeneral);
                des_set_len(r[0], (uint32_t)dst_len);
                return true;
            }
        }
    }
    return false;
}
