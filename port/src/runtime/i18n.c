/*
 * In-repo UTF-8 localization system for Snakes HD (EN / FR / DE / ES / IT / RU).
 *
 * Loads all 6 languages embedded at build time from port/lang/ and merges
 * optional runtime override files from:
 *   1. <exe_dir>/lang/<code>.json
 *   2. <app_dir>/lang/<code>.json
 *   3. <save_dir>/lang/<code>.json
 */
#include "i18n.h"
#include "lang_embed.h"

#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __ANDROID__
#include <android/log.h>
#define I18N_LOG(...) __android_log_print(ANDROID_LOG_INFO, "Snakes", __VA_ARGS__)
#else
#define I18N_LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

typedef struct KvEntry {
    char *key;
    char *val;
} KvEntry;

typedef struct KvTable {
    KvEntry *items;
    size_t   count;
    size_t   cap;
} KvTable;

typedef struct IntroEntry {
    char *stem;
    char *lines[9];
    int   num_lines;
} IntroEntry;

typedef struct I18nLocale {
    int         lang_id;
    int         symbian_lang;
    char        code[16];
    char        name[64];
    char       *rsc[I18N_MAX_RSC_ID + 1];
    char       *banners[I18N_BANNER_COUNT];
    bool        banners_overridden;
    KvTable     levels;
    KvTable     ui;
    KvTable     touch;
    IntroEntry *intros;
    size_t      intro_count;
    size_t      intro_cap;
} I18nLocale;

static I18nLocale s_locales[I18N_LANG_COUNT + 1];
static bool       s_inited   = false;
static int        s_cur_lang = I18N_LANG_EN;
static int        s_cli_lang = 0;

/* ================= UTF-8 Helpers ================= */

uint32_t i18n_utf8_next(const char **p) {
    const uint8_t *s = (const uint8_t *)*p;
    uint8_t c0 = s[0];
    if (c0 == 0u) return 0u;
    if (c0 < 0x80u) {
        *p = (const char *)(s + 1);
        return c0;
    }
    if ((c0 & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) {
        uint32_t cp = ((uint32_t)(c0 & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
        *p = (const char *)(s + 2);
        return cp;
    }
    if ((c0 & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
        uint32_t cp = ((uint32_t)(c0 & 0x0Fu) << 12) |
                      ((uint32_t)(s[1] & 0x3Fu) << 6)  |
                      (uint32_t)(s[2] & 0x3Fu);
        *p = (const char *)(s + 3);
        return cp;
    }
    if ((c0 & 0xF8u) == 0xF0u && (s[1] & 0xC0u) == 0x80u &&
        (s[2] & 0xC0u) == 0x80u && (s[3] & 0xC0u) == 0x80u) {
        uint32_t cp = ((uint32_t)(c0 & 0x07u) << 18) |
                      ((uint32_t)(s[1] & 0x3Fu) << 12) |
                      ((uint32_t)(s[2] & 0x3Fu) << 6)  |
                      (uint32_t)(s[3] & 0x3Fu);
        *p = (const char *)(s + 4);
        return cp;
    }
    *p = (const char *)(s + 1);
    return '?';
}

size_t i18n_utf8_to_u16(const char *utf8, uint16_t *out, size_t max_chars) {
    if (!out || max_chars == 0u) return 0u;
    if (!utf8) {
        out[0] = 0u;
        return 0u;
    }
    const char *p = utf8;
    size_t n = 0u;
    while (*p && n + 1u < max_chars) {
        uint32_t cp = i18n_utf8_next(&p);
        if (cp == 0u) break;
        if (cp > 0xFFFFu) cp = '?';
        out[n++] = (uint16_t)cp;
    }
    out[n] = 0u;
    return n;
}

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *copy = (char *)malloc(n + 1u);
    if (copy) memcpy(copy, s, n + 1u);
    return copy;
}

/* ================= Table Storage Helpers ================= */

static void kv_set(KvTable *t, const char *key, const char *val) {
    if (!key || !val) return;
    for (size_t i = 0; i < t->count; i++) {
        if (SDL_strcasecmp(t->items[i].key, key) == 0) {
            free(t->items[i].val);
            t->items[i].val = dup_str(val);
            return;
        }
    }
    if (t->count >= t->cap) {
        size_t ncap = t->cap ? t->cap * 2u : 32u;
        KvEntry *ni = (KvEntry *)realloc(t->items, ncap * sizeof(KvEntry));
        if (!ni) return;
        t->items = ni;
        t->cap = ncap;
    }
    t->items[t->count].key = dup_str(key);
    t->items[t->count].val = dup_str(val);
    t->count++;
}

static const char *kv_get(const KvTable *t, const char *key) {
    if (!t || !key) return NULL;
    for (size_t i = 0; i < t->count; i++) {
        if (SDL_strcasecmp(t->items[i].key, key) == 0) {
            return t->items[i].val;
        }
    }
    return NULL;
}

static void kv_free(KvTable *t) {
    if (!t) return;
    for (size_t i = 0; i < t->count; i++) {
        free(t->items[i].key);
        free(t->items[i].val);
    }
    free(t->items);
    t->items = NULL;
    t->count = 0;
    t->cap = 0;
}

static IntroEntry *intro_find_or_add(I18nLocale *loc, const char *stem) {
    for (size_t i = 0; i < loc->intro_count; i++) {
        if (SDL_strcasecmp(loc->intros[i].stem, stem) == 0) {
            return &loc->intros[i];
        }
    }
    if (loc->intro_count >= loc->intro_cap) {
        size_t ncap = loc->intro_cap ? loc->intro_cap * 2u : 24u;
        IntroEntry *ni = (IntroEntry *)realloc(loc->intros, ncap * sizeof(IntroEntry));
        if (!ni) return NULL;
        loc->intros = ni;
        loc->intro_cap = ncap;
    }
    IntroEntry *e = &loc->intros[loc->intro_count++];
    memset(e, 0, sizeof(*e));
    e->stem = dup_str(stem);
    return e;
}

static void locale_free(I18nLocale *loc) {
    for (int i = 0; i <= I18N_MAX_RSC_ID; i++) {
        free(loc->rsc[i]);
        loc->rsc[i] = NULL;
    }
    for (int i = 0; i < I18N_BANNER_COUNT; i++) {
        free(loc->banners[i]);
        loc->banners[i] = NULL;
    }
    kv_free(&loc->levels);
    kv_free(&loc->ui);
    kv_free(&loc->touch);
    for (size_t i = 0; i < loc->intro_count; i++) {
        free(loc->intros[i].stem);
        for (int j = 0; j < 9; j++) free(loc->intros[i].lines[j]);
    }
    free(loc->intros);
    loc->intros = NULL;
    loc->intro_count = 0;
    loc->intro_cap = 0;
    loc->banners_overridden = false;
}

/* ================= Minimal Strict UTF-8 JSON Parser ================= */

typedef struct JsonCur {
    const char *p;
    const char *end;
} JsonCur;

static void j_skip_ws(JsonCur *c) {
    while (c->p < c->end) {
        unsigned char ch = (unsigned char)*c->p;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            c->p++;
        } else {
            break;
        }
    }
}

static bool j_consume(JsonCur *c, char ch) {
    j_skip_ws(c);
    if (c->p < c->end && *c->p == ch) {
        c->p++;
        return true;
    }
    return false;
}

static int hex_val(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static bool j_push_utf8(char **buf, size_t *len, size_t *cap, uint32_t cp) {
    if (*len + 5u > *cap) {
        size_t ncap = (*cap == 0u) ? 64u : (*cap * 2u);
        char *nb = (char *)realloc(*buf, ncap);
        if (!nb) return false;
        *buf = nb;
        *cap = ncap;
    }
    if (cp < 0x80u) {
        (*buf)[(*len)++] = (char)cp;
    } else if (cp < 0x800u) {
        (*buf)[(*len)++] = (char)(0xC0u | (cp >> 6));
        (*buf)[(*len)++] = (char)(0x80u | (cp & 0x3Fu));
    } else if (cp < 0x10000u) {
        (*buf)[(*len)++] = (char)(0xE0u | (cp >> 12));
        (*buf)[(*len)++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        (*buf)[(*len)++] = (char)(0x80u | (cp & 0x3Fu));
    } else {
        (*buf)[(*len)++] = (char)(0xF0u | (cp >> 18));
        (*buf)[(*len)++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        (*buf)[(*len)++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        (*buf)[(*len)++] = (char)(0x80u | (cp & 0x3Fu));
    }
    return true;
}

static bool j_parse_hex4(JsonCur *c, uint32_t *out) {
    if (c->p + 4 > c->end) return false;
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        int h = hex_val(c->p[i]);
        if (h < 0) return false;
        v = (v << 4) | (uint32_t)h;
    }
    c->p += 4;
    *out = v;
    return true;
}

static char *j_parse_string(JsonCur *c) {
    if (!j_consume(c, '"')) return NULL;
    char *buf = NULL;
    size_t len = 0, cap = 0;

    while (c->p < c->end) {
        unsigned char ch = (unsigned char)*c->p++;
        if (ch == '"') {
            if (!buf) buf = dup_str("");
            else buf[len] = '\0';
            return buf;
        }
        if (ch == '\\') {
            if (c->p >= c->end) break;
            char esc = *c->p++;
            switch (esc) {
                case '"':  if (!j_push_utf8(&buf, &len, &cap, '"'))  goto fail; break;
                case '\\': if (!j_push_utf8(&buf, &len, &cap, '\\')) goto fail; break;
                case '/':  if (!j_push_utf8(&buf, &len, &cap, '/'))  goto fail; break;
                case 'b':  if (!j_push_utf8(&buf, &len, &cap, '\b')) goto fail; break;
                case 'f':  if (!j_push_utf8(&buf, &len, &cap, '\f')) goto fail; break;
                case 'n':  if (!j_push_utf8(&buf, &len, &cap, '\n')) goto fail; break;
                case 'r':  if (!j_push_utf8(&buf, &len, &cap, '\r')) goto fail; break;
                case 't':  if (!j_push_utf8(&buf, &len, &cap, '\t')) goto fail; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!j_parse_hex4(c, &cp)) goto fail;
                    if (cp >= 0xD800u && cp <= 0xDBFFu &&
                        c->p + 6 <= c->end && c->p[0] == '\\' && c->p[1] == 'u') {
                        c->p += 2;
                        uint32_t lo = 0;
                        if (!j_parse_hex4(c, &lo)) goto fail;
                        if (lo >= 0xDC00u && lo <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                        }
                    }
                    if (!j_push_utf8(&buf, &len, &cap, cp)) goto fail;
                    break;
                }
                default:
                    if (!j_push_utf8(&buf, &len, &cap, (uint32_t)(unsigned char)esc)) goto fail;
                    break;
            }
        } else {
            if (len + 2u > cap) {
                size_t ncap = (cap == 0u) ? 64u : (cap * 2u);
                char *nb = (char *)realloc(buf, ncap);
                if (!nb) goto fail;
                buf = nb;
                cap = ncap;
            }
            buf[len++] = (char)ch;
        }
    }
fail:
    free(buf);
    return NULL;
}

static bool j_skip_value(JsonCur *c);

static bool j_skip_object(JsonCur *c) {
    if (!j_consume(c, '{')) return false;
    if (j_consume(c, '}')) return true;
    for (;;) {
        char *k = j_parse_string(c);
        if (!k) return false;
        free(k);
        if (!j_consume(c, ':')) return false;
        if (!j_skip_value(c)) return false;
        if (j_consume(c, ',')) continue;
        return j_consume(c, '}');
    }
}

static bool j_skip_array(JsonCur *c) {
    if (!j_consume(c, '[')) return false;
    if (j_consume(c, ']')) return true;
    for (;;) {
        if (!j_skip_value(c)) return false;
        if (j_consume(c, ',')) continue;
        return j_consume(c, ']');
    }
}

static bool j_skip_value(JsonCur *c) {
    j_skip_ws(c);
    if (c->p >= c->end) return false;
    char ch = *c->p;
    if (ch == '"') {
        char *s = j_parse_string(c);
        if (!s) return false;
        free(s);
        return true;
    }
    if (ch == '{') return j_skip_object(c);
    if (ch == '[') return j_skip_array(c);
    while (c->p < c->end) {
        char t = *c->p;
        if (t == ',' || t == '}' || t == ']' || t == ' ' || t == '\t' || t == '\r' || t == '\n') break;
        c->p++;
    }
    return true;
}

static bool j_parse_int(JsonCur *c, int *out) {
    j_skip_ws(c);
    if (c->p >= c->end) return false;
    const char *start = c->p;
    if (*c->p == '-') c->p++;
    if (c->p >= c->end || !isdigit((unsigned char)*c->p)) return false;
    while (c->p < c->end && isdigit((unsigned char)*c->p)) c->p++;
    char tmp[32];
    size_t n = (size_t)(c->p - start);
    if (n >= sizeof(tmp)) n = sizeof(tmp) - 1u;
    memcpy(tmp, start, n);
    tmp[n] = '\0';
    *out = atoi(tmp);
    return true;
}

static bool parse_locale_json(I18nLocale *loc, const char *data, size_t len, bool is_override) {
    JsonCur cur = { data, data + len };
    /* Skip UTF-8 BOM if present */
    if (len >= 3u && (uint8_t)data[0] == 0xEFu && (uint8_t)data[1] == 0xBBu && (uint8_t)data[2] == 0xBFu) {
        cur.p += 3;
    }
    if (!j_consume(&cur, '{')) return false;
    if (j_consume(&cur, '}')) return true;

    for (;;) {
        char *sec = j_parse_string(&cur);
        if (!sec) return false;
        if (!j_consume(&cur, ':')) { free(sec); return false; }

        if (strcmp(sec, "meta") == 0) {
            if (!j_consume(&cur, '{')) { free(sec); return false; }
            if (!j_consume(&cur, '}')) {
                for (;;) {
                    char *mk = j_parse_string(&cur);
                    if (!mk || !j_consume(&cur, ':')) { free(mk); free(sec); return false; }
                    if (strcmp(mk, "name") == 0) {
                        char *v = j_parse_string(&cur);
                        if (v) { snprintf(loc->name, sizeof(loc->name), "%s", v); free(v); }
                    } else if (strcmp(mk, "code") == 0) {
                        char *v = j_parse_string(&cur);
                        if (v) { snprintf(loc->code, sizeof(loc->code), "%s", v); free(v); }
                    } else if (strcmp(mk, "id") == 0) {
                        int v = 0;
                        if (j_parse_int(&cur, &v) && v >= 1 && v <= I18N_LANG_COUNT) loc->lang_id = v;
                    } else if (strcmp(mk, "symbian_lang") == 0) {
                        int v = 0;
                        if (j_parse_int(&cur, &v) && v > 0) loc->symbian_lang = v;
                    } else {
                        if (!j_skip_value(&cur)) { free(mk); free(sec); return false; }
                    }
                    free(mk);
                    if (j_consume(&cur, ',')) continue;
                    if (!j_consume(&cur, '}')) { free(sec); return false; }
                    break;
                }
            }
        } else if (strcmp(sec, "rsc") == 0) {
            if (!j_consume(&cur, '{')) { free(sec); return false; }
            if (!j_consume(&cur, '}')) {
                for (;;) {
                    char *rk = j_parse_string(&cur);
                    if (!rk || !j_consume(&cur, ':')) { free(rk); free(sec); return false; }
                    char *rv = j_parse_string(&cur);
                    if (!rv) { free(rk); free(sec); return false; }
                    int id = atoi(rk);
                    if (id >= 1 && id <= I18N_MAX_RSC_ID) {
                        free(loc->rsc[id]);
                        loc->rsc[id] = rv;
                    } else {
                        free(rv);
                    }
                    free(rk);
                    if (j_consume(&cur, ',')) continue;
                    if (!j_consume(&cur, '}')) { free(sec); return false; }
                    break;
                }
            }
        } else if (strcmp(sec, "banners") == 0) {
            if (!j_consume(&cur, '{')) { free(sec); return false; }
            if (!j_consume(&cur, '}')) {
                for (;;) {
                    char *bk = j_parse_string(&cur);
                    if (!bk || !j_consume(&cur, ':')) { free(bk); free(sec); return false; }
                    char *bv = j_parse_string(&cur);
                    if (!bv) { free(bk); free(sec); return false; }
                    int idx = atoi(bk);
                    if (idx >= 0 && idx < I18N_BANNER_COUNT) {
                        free(loc->banners[idx]);
                        loc->banners[idx] = bv;
                        if (is_override) loc->banners_overridden = true;
                    } else {
                        free(bv);
                    }
                    free(bk);
                    if (j_consume(&cur, ',')) continue;
                    if (!j_consume(&cur, '}')) { free(sec); return false; }
                    break;
                }
            }
        } else if (strcmp(sec, "levels") == 0 || strcmp(sec, "ui") == 0 || strcmp(sec, "touch") == 0) {
            KvTable *tbl = (strcmp(sec, "levels") == 0) ? &loc->levels
                         : (strcmp(sec, "ui") == 0)     ? &loc->ui
                                                        : &loc->touch;
            if (!j_consume(&cur, '{')) { free(sec); return false; }
            if (!j_consume(&cur, '}')) {
                for (;;) {
                    char *k = j_parse_string(&cur);
                    if (!k || !j_consume(&cur, ':')) { free(k); free(sec); return false; }
                    char *v = j_parse_string(&cur);
                    if (!v) { free(k); free(sec); return false; }
                    kv_set(tbl, k, v);
                    free(k);
                    free(v);
                    if (j_consume(&cur, ',')) continue;
                    if (!j_consume(&cur, '}')) { free(sec); return false; }
                    break;
                }
            }
        } else if (strcmp(sec, "intros") == 0) {
            if (!j_consume(&cur, '{')) { free(sec); return false; }
            if (!j_consume(&cur, '}')) {
                for (;;) {
                    char *stem = j_parse_string(&cur);
                    if (!stem || !j_consume(&cur, ':')) { free(stem); free(sec); return false; }
                    if (!j_consume(&cur, '[')) { free(stem); free(sec); return false; }
                    IntroEntry *e = intro_find_or_add(loc, stem);
                    free(stem);
                    if (e) {
                        for (int j = 0; j < 9; j++) { free(e->lines[j]); e->lines[j] = NULL; }
                        e->num_lines = 0;
                    }
                    if (!j_consume(&cur, ']')) {
                        int li = 0;
                        for (;;) {
                            char *line = j_parse_string(&cur);
                            if (!line) { free(sec); return false; }
                            if (e && li < 9) {
                                e->lines[li++] = line;
                                e->num_lines = li;
                            } else {
                                free(line);
                            }
                            if (j_consume(&cur, ',')) continue;
                            if (!j_consume(&cur, ']')) { free(sec); return false; }
                            break;
                        }
                    }
                    if (j_consume(&cur, ',')) continue;
                    if (!j_consume(&cur, '}')) { free(sec); return false; }
                    break;
                }
            }
        } else {
            if (!j_skip_value(&cur)) { free(sec); return false; }
        }

        free(sec);
        if (j_consume(&cur, ',')) continue;
        return j_consume(&cur, '}');
    }
}

static void try_merge_override_file(I18nLocale *loc, const char *path) {
    if (!path || !path[0]) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 2 || sz > 2 * 1024 * 1024) {
        fclose(f);
        return;
    }
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return;
    }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = '\0';
    if (parse_locale_json(loc, buf, got, true)) {
        I18N_LOG("[I18N] Applied runtime override %s (%s)\n", path, loc->code);
    } else {
        I18N_LOG("[I18N] Failed to parse override %s\n", path);
    }
    free(buf);
}

/* ================= Public Lifecycle & Lookup API ================= */

void i18n_init(const char *save_dir, const char *app_dir) {
    if (s_inited) i18n_shutdown();
    memset(s_locales, 0, sizeof(s_locales));

    const char *base_path = SDL_GetBasePath();
    char exe_dir[512] = "";
    if (base_path && base_path[0]) {
        snprintf(exe_dir, sizeof(exe_dir), "%s", base_path);
        size_t el = strlen(exe_dir);
        while (el > 1 && (exe_dir[el - 1] == '/' || exe_dir[el - 1] == '\\')) {
            exe_dir[--el] = '\0';
        }
    }

    const size_t n_emb = sizeof(k_embedded_locales) / sizeof(k_embedded_locales[0]);
    for (size_t i = 0; i < n_emb; i++) {
        const EmbeddedLocale *em = &k_embedded_locales[i];
        if (em->lang_id < 1 || em->lang_id > I18N_LANG_COUNT) continue;
        I18nLocale *loc = &s_locales[em->lang_id];
        loc->lang_id      = em->lang_id;
        loc->symbian_lang = em->symbian_lang;
        snprintf(loc->code, sizeof(loc->code), "%s", em->code);

        if (!parse_locale_json(loc, em->data, em->len, false)) {
            I18N_LOG("[I18N] ERROR: failed to parse embedded locale '%s'\n", em->code);
        }

        /* Optional runtime overrides on disk (merge per-key on top of embedded locale) */
        char ovr[640];
        if (exe_dir[0]) {
            snprintf(ovr, sizeof(ovr), "%s/lang/%s.json", exe_dir, em->code);
            try_merge_override_file(loc, ovr);
        }
        if (app_dir && app_dir[0]) {
            snprintf(ovr, sizeof(ovr), "%s/lang/%s.json", app_dir, em->code);
            try_merge_override_file(loc, ovr);
        }
        if (save_dir && save_dir[0]) {
            snprintf(ovr, sizeof(ovr), "%s/lang/%s.json", save_dir, em->code);
            try_merge_override_file(loc, ovr);
        }
    }

    s_inited = true;
    if (s_cli_lang >= 1 && s_cli_lang <= I18N_LANG_COUNT) {
        s_cur_lang = s_cli_lang;
    } else if (s_cur_lang < 1 || s_cur_lang > I18N_LANG_COUNT) {
        s_cur_lang = I18N_LANG_EN;
    }
}

void i18n_shutdown(void) {
    for (int i = 1; i <= I18N_LANG_COUNT; i++) {
        locale_free(&s_locales[i]);
    }
    s_inited = false;
}

int i18n_lang_from_code(const char *code) {
    if (!code || !code[0]) return 0;
    if (SDL_strncasecmp(code, "en", 2) == 0) return I18N_LANG_EN;
    if (SDL_strncasecmp(code, "fr", 2) == 0) return I18N_LANG_FR;
    if (SDL_strncasecmp(code, "de", 2) == 0) return I18N_LANG_DE;
    if (SDL_strncasecmp(code, "es", 2) == 0) return I18N_LANG_ES;
    if (SDL_strncasecmp(code, "it", 2) == 0) return I18N_LANG_IT;
    if (SDL_strncasecmp(code, "ru", 2) == 0) return I18N_LANG_RU;
    return 0;
}

int i18n_lang_from_symbian(int symbian_lang) {
    switch (symbian_lang) {
        case 2: case 11: case 21: case 24: case 51: return I18N_LANG_FR;
        case 3: case 12: case 22:                   return I18N_LANG_DE;
        case 4: case 44: case 82: case 83:          return I18N_LANG_ES;
        case 5: case 61:                            return I18N_LANG_IT;
        case 6: case 16:                            return I18N_LANG_RU;
        default:                                    return I18N_LANG_EN;
    }
}

int i18n_lang_to_symbian(int lang_id) {
    switch (lang_id) {
        case I18N_LANG_FR: return 2;
        case I18N_LANG_DE: return 3;
        case I18N_LANG_ES: return 4;
        case I18N_LANG_IT: return 5;
        case I18N_LANG_RU: return I18N_SYMBIAN_RUSSIAN;
        default:           return 1;
    }
}

const char *i18n_lang_code(int lang_id) {
    int id = i18n_lang_from_symbian(lang_id);
    if (s_inited && s_locales[id].code[0]) return s_locales[id].code;
    static const char *const kCodes[7] = { "en", "en", "fr", "de", "es", "it", "ru" };
    return (id >= 1 && id <= I18N_LANG_COUNT) ? kCodes[id] : "en";
}

const char *i18n_lang_name(int lang_id) {
    int id = i18n_lang_from_symbian(lang_id);
    if (s_inited && s_locales[id].name[0]) return s_locales[id].name;
    static const char *const kNames[7] = {
        "English", "English", "Français", "Deutsch", "Español", "Italiano", "Русский"
    };
    return (id >= 1 && id <= I18N_LANG_COUNT) ? kNames[id] : "English";
}

int i18n_detect_system_lang(void) {
    int count = 0;
    SDL_Locale **locs = SDL_GetPreferredLocales(&count);
    int found = I18N_LANG_EN;
    if (locs) {
        for (int i = 0; i < count; i++) {
            if (locs[i] && locs[i]->language) {
                int lid = i18n_lang_from_code(locs[i]->language);
                if (lid != 0) {
                    found = lid;
                    break;
                }
            }
        }
        SDL_free(locs);
    }
    return found;
}

int i18n_get_lang(void) {
    return (s_cur_lang >= 1 && s_cur_lang <= I18N_LANG_COUNT) ? s_cur_lang : I18N_LANG_EN;
}

void i18n_set_lang(int lang_id) {
    s_cur_lang = i18n_lang_from_symbian(lang_id);
}

void i18n_set_cli_lang(int lang_id) {
    if (lang_id >= 1 && lang_id <= I18N_LANG_COUNT) {
        s_cli_lang = lang_id;
        s_cur_lang = lang_id;
    } else {
        s_cli_lang = 0;
    }
}

int i18n_get_cli_lang(void) {
    return s_cli_lang;
}

const char *i18n_rsc(int lang_id, uint16_t res_idx) {
    if (!s_inited || res_idx < 1u || res_idx > I18N_MAX_RSC_ID) return NULL;
    int id = i18n_lang_from_symbian(lang_id);
    const char *s = s_locales[id].rsc[res_idx];
    if (s) return s;
    return s_locales[I18N_LANG_EN].rsc[res_idx];
}

const char *i18n_ui(const char *key) {
    if (!key) return "";
    if (!s_inited) return key;
    int id = i18n_get_lang();
    const char *s = kv_get(&s_locales[id].ui, key);
    if (s) return s;
    s = kv_get(&s_locales[I18N_LANG_EN].ui, key);
    return s ? s : key;
}

const char *i18n_touch(const char *key) {
    if (!key) return "";
    if (!s_inited) return key;
    int id = i18n_get_lang();
    const char *s = kv_get(&s_locales[id].touch, key);
    if (s) return s;
    s = kv_get(&s_locales[I18N_LANG_EN].touch, key);
    return s ? s : key;
}

const char *i18n_banner(int lang_id, int banner_idx) {
    if (!s_inited || banner_idx < 0 || banner_idx >= I18N_BANNER_COUNT) return NULL;
    int id = i18n_lang_from_symbian(lang_id);
    const char *s = s_locales[id].banners[banner_idx];
    if (s) return s;
    return s_locales[I18N_LANG_EN].banners[banner_idx];
}

bool i18n_banner_use_text(int lang_id) {
    int id = i18n_lang_from_symbian(lang_id);
    if (id >= I18N_LANG_RU) return true;
    return s_inited && s_locales[id].banners_overridden;
}

const char *i18n_level_name(int lang_id, const char *stem) {
    if (!s_inited || !stem || !stem[0]) return NULL;
    int id = i18n_lang_from_symbian(lang_id);
    const char *s = kv_get(&s_locales[id].levels, stem);
    if (s) return s;
    return kv_get(&s_locales[I18N_LANG_EN].levels, stem);
}

const char *i18n_intro_line(int lang_id, const char *stem, int line_idx) {
    if (!s_inited || !stem || !stem[0] || line_idx < 0 || line_idx >= 9) return NULL;
    int id = i18n_lang_from_symbian(lang_id);
    const I18nLocale *loc = &s_locales[id];
    for (size_t i = 0; i < loc->intro_count; i++) {
        if (SDL_strcasecmp(loc->intros[i].stem, stem) == 0) {
            if (line_idx < loc->intros[i].num_lines) return loc->intros[i].lines[line_idx];
            return "";
        }
    }
    if (id != I18N_LANG_EN) {
        loc = &s_locales[I18N_LANG_EN];
        for (size_t i = 0; i < loc->intro_count; i++) {
            if (SDL_strcasecmp(loc->intros[i].stem, stem) == 0) {
                if (line_idx < loc->intros[i].num_lines) return loc->intros[i].lines[line_idx];
                return "";
            }
        }
    }
    return NULL;
}
