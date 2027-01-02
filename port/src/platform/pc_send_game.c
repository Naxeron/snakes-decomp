/*
 * Cross-Platform PC "Send Game" (Portable ZIP Exporter + Offline LAN Web Share)
 *
 * Keeps the repository and official releases 100% clean-room while bringing back
 * Snakes' classic Main Menu "Send Game" feature on Windows, macOS, and Linux:
 *
 *   1. Portable ZIP Bundler (pure C11 + zlib):
 *      - Packs the currently running snakeshd binary + bundled SDL3 library
 *        (if present next to the binary) + user's game assets from apps/6r45_1/
 *        (and optional apps/6r45/) into SnakesHD-<os>.zip.
 *      - Strictly excludes personal saves (sno.bin, sts.bin) & snakes.ini.
 *      - Preserves UNIX executable permissions (0755) in ZIP attributes.
 *      - Also builds a compact assets-only 6r45_1.zip for friends on another OS,
 *        Android, or the Web port.
 *      - Caches both archives with a content/mtime stamp for instant reuse.
 *
 *   2. Native Export & Reveal:
 *      - SDL_ShowSaveFileDialog to save SnakesHD-<os>.zip anywhere (Discord,
 *        USB, AirDrop, Nearby Share) + Open Share Folder.
 *
 *   3. Built-in Offline LAN HTTP Server + Scannable QR Code:
 *      - Zero-dependency non-blocking select() HTTP server on LAN IP:port.
 *      - Auto-copies the LAN link to clipboard via SDL_SetClipboardText.
 *      - Renders an integer-pixel-snapped ISO/IEC 18004 QR code overlay directly
 *        inside Snakes' OpenGL renderer (works in HD Widescreen & Vanilla modes).
 *      - Serves a dark Snakes-themed offline landing page (no JS, hardened HTTP
 *        headers) with one-click downloads for both the portable PC ZIP and
 *        6r45_1.zip, streaming live transfer progress back to Snakes' progress bar.
 */
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)

#ifndef _WIN32
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#endif

#include "pc_send_game.h"
#include "qr_encode.h"
#include "android_bridge.h"
#include "../runtime/hle.h"
#include "../runtime/hooks.h"
#include "../runtime/i18n.h"
#include "../renderer/gl_renderer.h"
#include "../net/lan_comms.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zlib.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
typedef SOCKET pc_sock_t;
#define PC_SOCK_INVALID INVALID_SOCKET
typedef int pc_socklen_t;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
typedef int pc_sock_t;
#define PC_SOCK_INVALID (-1)
typedef socklen_t pc_socklen_t;
#endif

/* ================= Platform Constants ================= */

#if defined(_WIN32)
static const char k_os_slug[]      = "windows";
static const char k_os_label[]     = "Windows (x64)";
static const char k_exe_name[]     = "snakeshd.exe";
static const char k_portable_zip[] = "SnakesHD-windows.zip";
#elif defined(__APPLE__)
static const char k_os_slug[]      = "macos";
#if defined(__aarch64__) || defined(__arm64__)
static const char k_os_label[]     = "macOS (Apple Silicon)";
#else
static const char k_os_label[]     = "macOS";
#endif
static const char k_exe_name[]     = "snakeshd";
static const char k_portable_zip[] = "SnakesHD-macos.zip";
#else
static const char k_os_slug[]      = "linux";
static const char k_os_label[]     = "Linux";
static const char k_exe_name[]     = "snakeshd";
static const char k_portable_zip[] = "SnakesHD-linux.zip";
#endif

static const char k_assets_zip[]   = "6r45_1.zip";
static const char k_stamp_name[]   = "share.stamp";

#define MAX_ZIP_SOURCES   256
#define MAX_SINGLE_FILE   (64u * 1024u * 1024u)
#define MAX_HTTP_CLIENTS  4
#define HTTP_REQ_MAX      4096
#define HTTP_TX_CHUNK     32768
#define HTTP_IDLE_US      8000000ull

/* ================= Module State ================= */

static SDL_Mutex    *s_lock = NULL;
static SDL_Window   *s_window = NULL;

static SDL_Thread   *s_build_thread = NULL;
static bool          s_build_running = false;
static bool          s_build_cancel = false;

static SDL_Thread   *s_lan_thread = NULL;
static pc_sock_t     s_lan_listen_fd = PC_SOCK_INVALID;
static bool          s_lan_active = false;
static bool          s_lan_stop = false;

static int           s_state = ANDROID_SEND_STATE_IDLE;
static int           s_pct   = 0;
static char          s_status[128] = "";
static char          s_url[96] = "";
static bool          s_dirty = false;
static bool          s_page_visible = false;
static bool          s_archives_ready = false;
static bool          s_has_bundled_sdl = false;
static int           s_downloads = 0;

static char          s_share_dir[768] = "";
static char          s_portable_path[1024] = "";
static char          s_assets_path[1024] = "";
static uint64_t      s_portable_size = 0;
static uint64_t      s_assets_size = 0;

static bool          s_pending_lan_after_build = false;
static bool          s_pending_save_after_build = false;
static bool          s_save_dialog_open = false;

static SnakesQrCode  s_qr;

/* ================= UTF-8 File & Path Helpers ================= */

static FILE *open_file_utf8(const char *path, const char *mode) {
    if (!path || !mode) return NULL;
#ifdef _WIN32
    int wplen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    int wmlen = MultiByteToWideChar(CP_UTF8, 0, mode, -1, NULL, 0);
    if (wplen <= 0 || wmlen <= 0 || wplen > 2048 || wmlen > 16) return NULL;
    wchar_t wpath[2048], wmode[16];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, wplen);
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, wmlen);
    return _wfopen(wpath, wmode);
#else
    return fopen(path, mode);
#endif
}

static void remove_file_utf8(const char *path) {
    if (!path || !path[0]) return;
#ifdef _WIN32
    int wplen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (wplen > 0 && wplen <= 2048) {
        wchar_t wpath[2048];
        MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, wplen);
        DeleteFileW(wpath);
    }
#else
    remove(path);
#endif
}

static bool rename_replace_utf8(const char *src, const char *dst) {
    if (!src || !dst) return false;
#ifdef _WIN32
    int slen = MultiByteToWideChar(CP_UTF8, 0, src, -1, NULL, 0);
    int dlen = MultiByteToWideChar(CP_UTF8, 0, dst, -1, NULL, 0);
    if (slen <= 0 || dlen <= 0 || slen > 2048 || dlen > 2048) return false;
    wchar_t wsrc[2048], wdst[2048];
    MultiByteToWideChar(CP_UTF8, 0, src, -1, wsrc, slen);
    MultiByteToWideChar(CP_UTF8, 0, dst, -1, wdst, dlen);
    return MoveFileExW(wsrc, wdst, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    remove(dst);
    return rename(src, dst) == 0;
#endif
}

static void strip_trailing_sep(char *p) {
    size_t n = strlen(p);
    while (n > 1u && (p[n - 1] == '/' || p[n - 1] == '\\')) {
        p[--n] = '\0';
    }
}

static bool get_self_exe_path(char *out, size_t cap) {
    if (!out || cap < 8u) return false;
    out[0] = '\0';
#if defined(_WIN32)
    wchar_t wbuf[2048];
    DWORD n = GetModuleFileNameW(NULL, wbuf, 2048);
    if (n == 0 || n >= 2048) return false;
    int ulen = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, out, (int)cap, NULL, NULL);
    return ulen > 0 && (size_t)ulen <= cap;
#elif defined(__APPLE__)
    uint32_t sz = (uint32_t)cap;
    char raw[PATH_MAX];
    uint32_t rsz = (uint32_t)sizeof(raw);
    if (_NSGetExecutablePath(raw, &rsz) != 0) return false;
    char resolved[PATH_MAX];
    if (realpath(raw, resolved)) {
        snprintf(out, cap, "%s", resolved);
    } else {
        snprintf(out, cap, "%s", raw);
    }
    (void)sz;
    return out[0] != '\0';
#else
    ssize_t n = readlink("/proc/self/exe", out, cap - 1u);
    if (n > 0 && (size_t)n < cap) {
        out[n] = '\0';
        return true;
    }
    const char *base = SDL_GetBasePath();
    if (base && base[0]) {
        snprintf(out, cap, "%s%s", base, k_exe_name);
        SDL_PathInfo info;
        if (SDL_GetPathInfo(out, &info) && info.type == SDL_PATHTYPE_FILE) {
            return true;
        }
    }
    out[0] = '\0';
    return false;
#endif
}

static void get_parent_dir(const char *path, char *out, size_t cap) {
    snprintf(out, cap, "%s", path ? path : "");
    size_t len = strlen(out);
    while (len > 0 && out[len - 1] != '/' && out[len - 1] != '\\') {
        len--;
    }
    if (len > 1) len--;
    out[len] = '\0';
}

static void resolve_abs_path(const char *path, char *out, size_t cap) {
    if (!path || !out || cap == 0) return;
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (wlen > 0 && wlen <= 2048) {
        wchar_t win[2048], wout[2048];
        MultiByteToWideChar(CP_UTF8, 0, path, -1, win, wlen);
        DWORD rn = GetFullPathNameW(win, 2048, wout, NULL);
        if (rn > 0 && rn < 2048) {
            if (WideCharToMultiByte(CP_UTF8, 0, wout, -1, out, (int)cap, NULL, NULL) > 0) {
                return;
            }
        }
    }
    snprintf(out, cap, "%s", path);
#else
    char resolved[PATH_MAX];
    if (realpath(path, resolved)) {
        snprintf(out, cap, "%s", resolved);
    } else {
        snprintf(out, cap, "%s", path);
    }
#endif
}

static bool resolve_share_dir(char *out, size_t cap) {
    if (g_rt.save_dir[0] != '\0') {
        char base[512];
        snprintf(base, sizeof(base), "%s", g_rt.save_dir);
        strip_trailing_sep(base);
        SDL_CreateDirectory(base);
        snprintf(out, cap, "%s/share", base);
        if (SDL_CreateDirectory(out)) {
            char abs_dir[768];
            resolve_abs_path(out, abs_dir, sizeof(abs_dir));
            snprintf(out, cap, "%s", abs_dir);
            return true;
        }
    }
    char *pref = SDL_GetPrefPath("SnakesHD", "Share");
    if (pref) {
        snprintf(out, cap, "%s", pref);
        SDL_free(pref);
        strip_trailing_sep(out);
        if (SDL_CreateDirectory(out)) return true;
    }
    return false;
}

static void lock_state(void) {
    if (s_lock) SDL_LockMutex(s_lock);
}

static void unlock_state(void) {
    if (s_lock) SDL_UnlockMutex(s_lock);
}

static void set_status_locked(int state, int pct, const char *msg) {
    s_state = state;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    s_pct = pct;
    if (msg) {
        snprintf(s_status, sizeof(s_status), "%s", msg);
    }
    s_dirty = true;
}

static void set_status_mt(int state, int pct, const char *msg) {
    lock_state();
    set_status_locked(state, pct, msg);
    unlock_state();
}

static void format_size_mb(uint64_t bytes, char *out, size_t cap) {
    double mb = (double)bytes / (1024.0 * 1024.0);
    if (mb >= 0.95) {
        snprintf(out, cap, "%.1f MB", mb);
    } else {
        double kb = (double)bytes / 1024.0;
        snprintf(out, cap, "%.0f KB", kb < 1.0 ? 1.0 : kb);
    }
}

/* ================= Pure C11 Streaming ZIP Writer (zlib DEFLATE / STORE) ================= */

typedef struct ZipEntryMeta {
    char     zip_name[256];
    uint32_t crc;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint16_t method;
    uint16_t mod_time;
    uint16_t mod_date;
    uint32_t local_off;
    uint32_t unix_mode;
} ZipEntryMeta;

typedef struct ZipWriter {
    FILE         *fp;
    uint32_t      offset;
    ZipEntryMeta *entries;
    int           count;
    int           cap;
    uint16_t      dos_time;
    uint16_t      dos_date;
} ZipWriter;

static void w16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void w32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void get_dos_timestamp(uint16_t *out_time, uint16_t *out_date) {
    time_t now = time(NULL);
    struct tm tm_buf;
    struct tm *t = NULL;
#ifdef _WIN32
    if (localtime_s(&tm_buf, &now) == 0) t = &tm_buf;
#else
    t = localtime_r(&now, &tm_buf);
#endif
    if (!t || t->tm_year < 80) {
        *out_time = 0;
        *out_date = (uint16_t)(((2025 - 1980) << 9) | (1 << 5) | 1);
        return;
    }
    int yr = t->tm_year + 1900 - 1980;
    if (yr < 0) yr = 0;
    if (yr > 127) yr = 127;
    *out_time = (uint16_t)(((t->tm_hour & 31) << 11) |
                           ((t->tm_min  & 63) << 5)  |
                           ((t->tm_sec / 2) & 31));
    *out_date = (uint16_t)(((yr & 127) << 9) |
                           (((t->tm_mon + 1) & 15) << 5) |
                           (t->tm_mday & 31));
}

static bool zip_writer_open(ZipWriter *zw, const char *path) {
    memset(zw, 0, sizeof(*zw));
    zw->fp = open_file_utf8(path, "wb");
    if (!zw->fp) return false;
    get_dos_timestamp(&zw->dos_time, &zw->dos_date);
    return true;
}

static void zip_writer_abort(ZipWriter *zw) {
    if (zw->fp) {
        fclose(zw->fp);
        zw->fp = NULL;
    }
    free(zw->entries);
    zw->entries = NULL;
    zw->count = zw->cap = 0;
}

static bool zip_writer_add_file(ZipWriter *zw, const char *zip_name, const char *host_path, uint32_t unix_mode) {
    if (!zw || !zw->fp || !zip_name || !host_path) return false;
    size_t name_len = strlen(zip_name);
    if (name_len == 0u || name_len >= sizeof(zw->entries[0].zip_name)) return false;

    FILE *in = open_file_utf8(host_path, "rb");
    if (!in) return false;
    if (fseek(in, 0, SEEK_END) != 0) { fclose(in); return false; }
    long fsz = ftell(in);
    if (fsz < 0 || (uint64_t)fsz > MAX_SINGLE_FILE) { fclose(in); return false; }
    if (fseek(in, 0, SEEK_SET) != 0) { fclose(in); return false; }

    size_t raw_sz = (size_t)fsz;
    uint8_t *raw = (uint8_t *)malloc(raw_sz > 0 ? raw_sz : 1u);
    if (!raw) { fclose(in); return false; }
    if (raw_sz > 0 && fread(raw, 1, raw_sz, in) != raw_sz) {
        free(raw);
        fclose(in);
        return false;
    }
    fclose(in);

    uint32_t crc = (uint32_t)crc32(0uL, Z_NULL, 0u);
    if (raw_sz > 0) {
        crc = (uint32_t)crc32(crc, raw, (uInt)raw_sz);
    }

    uint16_t method = 0; /* STORE */
    const uint8_t *payload = raw;
    uint32_t payload_sz = (uint32_t)raw_sz;
    uint8_t *comp = NULL;

    if (raw_sz > 64u) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK) {
            uLong bound = deflateBound(&zs, (uLong)raw_sz) + 64u;
            comp = (uint8_t *)malloc((size_t)bound);
            if (comp) {
                zs.next_in   = raw;
                zs.avail_in  = (uInt)raw_sz;
                zs.next_out  = comp;
                zs.avail_out = (uInt)bound;
                int rc = deflate(&zs, Z_FINISH);
                if (rc == Z_STREAM_END && zs.total_out < (uLong)raw_sz) {
                    method = 8; /* DEFLATE */
                    payload = comp;
                    payload_sz = (uint32_t)zs.total_out;
                }
            }
            deflateEnd(&zs);
        }
    }

    if (zw->count >= zw->cap) {
        int ncap = zw->cap ? zw->cap * 2 : 32;
        ZipEntryMeta *ne = (ZipEntryMeta *)realloc(zw->entries, (size_t)ncap * sizeof(ZipEntryMeta));
        if (!ne) {
            free(comp);
            free(raw);
            return false;
        }
        zw->entries = ne;
        zw->cap = ncap;
    }

    uint32_t local_off = zw->offset;
    uint8_t lfh[30];
    w32_le(lfh +  0, 0x04034B50u);
    w16_le(lfh +  4, 20u);           /* version needed */
    w16_le(lfh +  6, 0x0800u);       /* UTF-8 filename flag */
    w16_le(lfh +  8, method);
    w16_le(lfh + 10, zw->dos_time);
    w16_le(lfh + 12, zw->dos_date);
    w32_le(lfh + 14, crc);
    w32_le(lfh + 18, payload_sz);
    w32_le(lfh + 22, (uint32_t)raw_sz);
    w16_le(lfh + 26, (uint16_t)name_len);
    w16_le(lfh + 28, 0u);

    bool ok = (fwrite(lfh, 1, sizeof(lfh), zw->fp) == sizeof(lfh)) &&
              (fwrite(zip_name, 1, name_len, zw->fp) == name_len) &&
              (payload_sz == 0 || fwrite(payload, 1, payload_sz, zw->fp) == payload_sz);

    free(comp);
    free(raw);
    if (!ok) return false;

    zw->offset += (uint32_t)(sizeof(lfh) + name_len + payload_sz);

    ZipEntryMeta *m = &zw->entries[zw->count++];
    snprintf(m->zip_name, sizeof(m->zip_name), "%s", zip_name);
    m->crc = crc;
    m->comp_size = payload_sz;
    m->uncomp_size = (uint32_t)raw_sz;
    m->method = method;
    m->mod_time = zw->dos_time;
    m->mod_date = zw->dos_date;
    m->local_off = local_off;
    m->unix_mode = unix_mode;
    return true;
}

static bool zip_writer_finish(ZipWriter *zw, uint64_t *out_size) {
    if (!zw || !zw->fp) return false;
    uint32_t cd_off = zw->offset;
    uint32_t cd_sz  = 0;

    for (int i = 0; i < zw->count; i++) {
        const ZipEntryMeta *m = &zw->entries[i];
        size_t nlen = strlen(m->zip_name);
        uint8_t cdh[46];
        w32_le(cdh +  0, 0x02014B50u);
        w16_le(cdh +  4, 0x0314u);        /* version made by: UNIX (3), v2.0 (20) */
        w16_le(cdh +  6, 20u);            /* version needed */
        w16_le(cdh +  8, 0x0800u);        /* UTF-8 */
        w16_le(cdh + 10, m->method);
        w16_le(cdh + 12, m->mod_time);
        w16_le(cdh + 14, m->mod_date);
        w32_le(cdh + 16, m->crc);
        w32_le(cdh + 20, m->comp_size);
        w32_le(cdh + 24, m->uncomp_size);
        w16_le(cdh + 28, (uint16_t)nlen);
        w16_le(cdh + 30, 0u);             /* extra len */
        w16_le(cdh + 32, 0u);             /* comment len */
        w16_le(cdh + 34, 0u);             /* disk start */
        w16_le(cdh + 36, 0u);             /* internal attr */
        w32_le(cdh + 38, (m->unix_mode << 16)); /* external attr: UNIX mode */
        w32_le(cdh + 42, m->local_off);

        if (fwrite(cdh, 1, sizeof(cdh), zw->fp) != sizeof(cdh) ||
            fwrite(m->zip_name, 1, nlen, zw->fp) != nlen) {
            zip_writer_abort(zw);
            return false;
        }
        cd_sz += (uint32_t)(sizeof(cdh) + nlen);
    }

    uint8_t eocd[22];
    w32_le(eocd +  0, 0x06054B50u);
    w16_le(eocd +  4, 0u);
    w16_le(eocd +  6, 0u);
    w16_le(eocd +  8, (uint16_t)zw->count);
    w16_le(eocd + 10, (uint16_t)zw->count);
    w32_le(eocd + 12, cd_sz);
    w32_le(eocd + 16, cd_off);
    w16_le(eocd + 20, 0u);

    if (fwrite(eocd, 1, sizeof(eocd), zw->fp) != sizeof(eocd)) {
        zip_writer_abort(zw);
        return false;
    }

    if (out_size) {
        *out_size = (uint64_t)cd_off + (uint64_t)cd_sz + (uint64_t)sizeof(eocd);
    }
    bool closed_ok = (fclose(zw->fp) == 0);
    zw->fp = NULL;
    free(zw->entries);
    zw->entries = NULL;
    zw->count = zw->cap = 0;
    return closed_ok;
}

/* ================= Bundle Source Collection & Cache Stamp ================= */

typedef struct BundleSrcFile {
    char     host_path[768];
    char     portable_entry[256];
    char     assets_entry[256]; /* empty if binary/lib (portable-only) */
    uint32_t unix_mode;
    uint64_t size;
    int64_t  mtime;
} BundleSrcFile;

typedef struct BundleList {
    BundleSrcFile items[MAX_ZIP_SOURCES];
    int           count;
    bool          has_sdl_lib;
} BundleList;

static bool is_excluded_asset(const char *fname) {
    if (!fname || fname[0] == '\0' || fname[0] == '.') return true;
    if (SDL_strcasecmp(fname, "sno.bin") == 0)    return true;
    if (SDL_strcasecmp(fname, "sts.bin") == 0)    return true;
    if (SDL_strcasecmp(fname, "snakes.ini") == 0) return true;
    size_t n = strlen(fname);
    if (n > 4u && SDL_strcasecmp(fname + n - 4u, ".tmp") == 0)   return true;
    if (n > 6u && SDL_strcasecmp(fname + n - 6u, ".stamp") == 0) return true;
    return false;
}

static void add_bundle_src(BundleList *bl, const char *host_path,
                           const char *portable_entry, const char *assets_entry,
                           uint32_t unix_mode) {
    if (!bl || bl->count >= MAX_ZIP_SOURCES || !host_path || !portable_entry) return;
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(host_path, &info) || info.type != SDL_PATHTYPE_FILE || info.size == 0) {
        return;
    }
    BundleSrcFile *it = &bl->items[bl->count++];
    snprintf(it->host_path, sizeof(it->host_path), "%s", host_path);
    snprintf(it->portable_entry, sizeof(it->portable_entry), "%s", portable_entry);
    snprintf(it->assets_entry, sizeof(it->assets_entry), "%s", assets_entry ? assets_entry : "");
    it->unix_mode = unix_mode;
    it->size      = (uint64_t)info.size;
    it->mtime     = (int64_t)info.modify_time;
}

typedef struct EnumAssetsCtx {
    BundleList *bl;
    const char *dir;
    const char *sub_folder; /* "6r45_1" or "6r45" */
} EnumAssetsCtx;

static SDL_EnumerationResult SDLCALL enum_assets_cb(void *userdata, const char *dirname, const char *fname) {
    (void)dirname;
    EnumAssetsCtx *ctx = (EnumAssetsCtx *)userdata;
    if (ctx->bl->count >= MAX_ZIP_SOURCES) return SDL_ENUM_SUCCESS;
    if (is_excluded_asset(fname)) return SDL_ENUM_CONTINUE;

    char host[768];
    snprintf(host, sizeof(host), "%s/%s", ctx->dir, fname);
    char p_entry[256], a_entry[256];
    snprintf(p_entry, sizeof(p_entry), "SnakesHD/apps/%s/%s", ctx->sub_folder, fname);
    snprintf(a_entry, sizeof(a_entry), "%s/%s", ctx->sub_folder, fname);
    add_bundle_src(ctx->bl, host, p_entry, a_entry, 0100644u);
    return SDL_ENUM_CONTINUE;
}

static int cmp_bundle_src(const void *a, const void *b) {
    const BundleSrcFile *fa = (const BundleSrcFile *)a;
    const BundleSrcFile *fb = (const BundleSrcFile *)b;
    return SDL_strcasecmp(fa->portable_entry, fb->portable_entry);
}

static bool collect_bundle_sources(BundleList *bl) {
    memset(bl, 0, sizeof(*bl));

    /* 1. Currently running executable + sibling SDL3 runtime library */
    char exe_path[768];
    if (!get_self_exe_path(exe_path, sizeof(exe_path))) {
        return false;
    }
    char exe_dir[768];
    get_parent_dir(exe_path, exe_dir, sizeof(exe_dir));

    char entry_buf[256];
    snprintf(entry_buf, sizeof(entry_buf), "SnakesHD/%s", k_exe_name);
    add_bundle_src(bl, exe_path, entry_buf, "", 0100755u);

#if defined(_WIN32)
    static const char *const k_rt_libs[] = { "SDL3.dll", "zlib1.dll", "freetype.dll" };
#elif defined(__APPLE__)
    static const char *const k_rt_libs[] = { "libSDL3.0.dylib", "libSDL3.dylib" };
#else
    static const char *const k_rt_libs[] = { "libSDL3.so.0", "libSDL3.so" };
#endif
    for (size_t i = 0; i < sizeof(k_rt_libs) / sizeof(k_rt_libs[0]); i++) {
        char lib_path[900];
        snprintf(lib_path, sizeof(lib_path), "%s/%s", exe_dir, k_rt_libs[i]);
        SDL_PathInfo info;
        if (SDL_GetPathInfo(lib_path, &info) && info.type == SDL_PATHTYPE_FILE && info.size > 0) {
            snprintf(entry_buf, sizeof(entry_buf), "SnakesHD/%s", k_rt_libs[i]);
            add_bundle_src(bl, lib_path, entry_buf, "", 0100755u);
            bl->has_sdl_lib = true;
            break;
        }
    }

    /* Optional sibling README.md (present in portable releases) */
    {
        char readme_path[900];
        snprintf(readme_path, sizeof(readme_path), "%s/README.md", exe_dir);
        SDL_PathInfo info;
        if (SDL_GetPathInfo(readme_path, &info) && info.type == SDL_PATHTYPE_FILE && info.size > 0) {
            add_bundle_src(bl, readme_path, "SnakesHD/README.md", "", 0100644u);
        }
    }

    /* 2. Required game assets from apps/6r45_1 (excluding saves & snakes.ini) */
    int before_assets = bl->count;
    char app_dir[512];
    snprintf(app_dir, sizeof(app_dir), "%s", g_rt.app_dir);
    strip_trailing_sep(app_dir);

    EnumAssetsCtx ectx = { bl, app_dir, "6r45_1" };
    SDL_EnumerateDirectory(app_dir, enum_assets_cb, &ectx);
    if (bl->count <= before_assets) {
        return false;
    }

    /* 3. Optional sibling apps/6r45 assets */
    char alt_dir[560];
    snprintf(alt_dir, sizeof(alt_dir), "%s/../6r45", app_dir);
    SDL_PathInfo alt_info;
    if (SDL_GetPathInfo(alt_dir, &alt_info) && alt_info.type == SDL_PATHTYPE_DIRECTORY) {
        EnumAssetsCtx actx = { bl, alt_dir, "6r45" };
        SDL_EnumerateDirectory(alt_dir, enum_assets_cb, &actx);
    }

    if (bl->count > 1) {
        qsort(bl->items, (size_t)bl->count, sizeof(BundleSrcFile), cmp_bundle_src);
    }
    return true;
}

static uint64_t fnv1a_bytes(uint64_t h, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ull;
    }
    return h;
}

static void compute_bundle_stamp(const BundleList *bl, char *out, size_t cap) {
    uint64_t h = 14695981039346656037ull;
    const char *ver = "snakeshd-pc-share-v1|";
    h = fnv1a_bytes(h, ver, strlen(ver));
    h = fnv1a_bytes(h, k_os_slug, strlen(k_os_slug));
    for (int i = 0; i < bl->count; i++) {
        const BundleSrcFile *it = &bl->items[i];
        h = fnv1a_bytes(h, it->portable_entry, strlen(it->portable_entry) + 1u);
        h = fnv1a_bytes(h, &it->size, sizeof(it->size));
        h = fnv1a_bytes(h, &it->mtime, sizeof(it->mtime));
        h = fnv1a_bytes(h, &it->unix_mode, sizeof(it->unix_mode));
    }
    snprintf(out, cap, "%016llx-%d", (unsigned long long)h, bl->count);
}

static bool read_stamp_file(const char *path, char *out, size_t cap) {
    FILE *f = open_file_utf8(path, "rb");
    if (!f) return false;
    size_t n = fread(out, 1, cap - 1u, f);
    fclose(f);
    out[n] = '\0';
    while (n > 0 && (out[n - 1] == '\r' || out[n - 1] == '\n' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
    return n > 0;
}

static void write_stamp_file(const char *path, const char *stamp) {
    FILE *f = open_file_utf8(path, "wb");
    if (!f) return;
    fwrite(stamp, 1, strlen(stamp), f);
    fclose(f);
}

/* ================= Background ZIP Builder Thread ================= */

static int SDLCALL build_worker_fn(void *userdata) {
    (void)userdata;

    set_status_mt(ANDROID_SEND_STATE_WORKING, 5, i18n_ui("send_pc_checking"));

    char share_dir[768];
    if (!resolve_share_dir(share_dir, sizeof(share_dir))) {
        lock_state();
        s_build_running = false;
        set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_dir"));
        unlock_state();
        return 0;
    }

    BundleList *bl = (BundleList *)calloc(1u, sizeof(BundleList));
    if (!bl || !collect_bundle_sources(bl)) {
        free(bl);
        lock_state();
        s_build_running = false;
        set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_assets"));
        unlock_state();
        return 0;
    }

    char portable_dst[1024], assets_dst[1024], stamp_path[1024];
    snprintf(portable_dst, sizeof(portable_dst), "%s/%s", share_dir, k_portable_zip);
    snprintf(assets_dst,   sizeof(assets_dst),   "%s/%s", share_dir, k_assets_zip);
    snprintf(stamp_path,   sizeof(stamp_path),   "%s/%s", share_dir, k_stamp_name);

    char want_stamp[64], have_stamp[64];
    compute_bundle_stamp(bl, want_stamp, sizeof(want_stamp));

    SDL_PathInfo pinfo, ainfo;
    bool cache_hit = read_stamp_file(stamp_path, have_stamp, sizeof(have_stamp)) &&
                     strcmp(want_stamp, have_stamp) == 0 &&
                     SDL_GetPathInfo(portable_dst, &pinfo) && pinfo.type == SDL_PATHTYPE_FILE && pinfo.size > 0 &&
                     SDL_GetPathInfo(assets_dst, &ainfo)   && ainfo.type == SDL_PATHTYPE_FILE && ainfo.size > 0;

    uint64_t portable_sz = 0, assets_sz = 0;

    if (cache_hit) {
        portable_sz = (uint64_t)pinfo.size;
        assets_sz   = (uint64_t)ainfo.size;
    } else {
        char portable_tmp[1040], assets_tmp[1040];
        snprintf(portable_tmp, sizeof(portable_tmp), "%s.tmp", portable_dst);
        snprintf(assets_tmp,   sizeof(assets_tmp),   "%s.tmp", assets_dst);

        /* Pass 1: Build Portable PC ZIP (10% -> 72%) */
        set_status_mt(ANDROID_SEND_STATE_WORKING, 10, i18n_ui("send_pc_packing"));
        ZipWriter zw;
        if (!zip_writer_open(&zw, portable_tmp)) {
            free(bl);
            lock_state();
            s_build_running = false;
            set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
            unlock_state();
            return 0;
        }
        for (int i = 0; i < bl->count; i++) {
            if (s_build_cancel) {
                zip_writer_abort(&zw);
                remove_file_utf8(portable_tmp);
                free(bl);
                lock_state();
                s_build_running = false;
                unlock_state();
                return 0;
            }
            const BundleSrcFile *it = &bl->items[i];
            if (!zip_writer_add_file(&zw, it->portable_entry, it->host_path, it->unix_mode)) {
                zip_writer_abort(&zw);
                remove_file_utf8(portable_tmp);
                free(bl);
                lock_state();
                s_build_running = false;
                set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
                unlock_state();
                return 0;
            }
            int pct = 10 + ((i + 1) * 62) / (bl->count > 0 ? bl->count : 1);
            set_status_mt(ANDROID_SEND_STATE_WORKING, pct, i18n_ui("send_pc_packing"));
        }
        if (!zip_writer_finish(&zw, &portable_sz)) {
            remove_file_utf8(portable_tmp);
            free(bl);
            lock_state();
            s_build_running = false;
            set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
            unlock_state();
            return 0;
        }

        /* Pass 2: Build Assets-Only 6r45_1.zip (74% -> 96%) */
        set_status_mt(ANDROID_SEND_STATE_WORKING, 74, i18n_ui("send_pc_packing_assets"));
        if (!zip_writer_open(&zw, assets_tmp)) {
            remove_file_utf8(portable_tmp);
            free(bl);
            lock_state();
            s_build_running = false;
            set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
            unlock_state();
            return 0;
        }
        int asset_total = 0;
        for (int i = 0; i < bl->count; i++) {
            if (bl->items[i].assets_entry[0] != '\0') asset_total++;
        }
        int asset_done = 0;
        for (int i = 0; i < bl->count; i++) {
            const BundleSrcFile *it = &bl->items[i];
            if (it->assets_entry[0] == '\0') continue;
            if (s_build_cancel) {
                zip_writer_abort(&zw);
                remove_file_utf8(portable_tmp);
                remove_file_utf8(assets_tmp);
                free(bl);
                lock_state();
                s_build_running = false;
                unlock_state();
                return 0;
            }
            if (!zip_writer_add_file(&zw, it->assets_entry, it->host_path, it->unix_mode)) {
                zip_writer_abort(&zw);
                remove_file_utf8(portable_tmp);
                remove_file_utf8(assets_tmp);
                free(bl);
                lock_state();
                s_build_running = false;
                set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
                unlock_state();
                return 0;
            }
            asset_done++;
            int pct = 74 + (asset_done * 22) / (asset_total > 0 ? asset_total : 1);
            set_status_mt(ANDROID_SEND_STATE_WORKING, pct, i18n_ui("send_pc_packing_assets"));
        }
        if (!zip_writer_finish(&zw, &assets_sz)) {
            remove_file_utf8(portable_tmp);
            remove_file_utf8(assets_tmp);
            free(bl);
            lock_state();
            s_build_running = false;
            set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
            unlock_state();
            return 0;
        }

        if (!rename_replace_utf8(portable_tmp, portable_dst) ||
            !rename_replace_utf8(assets_tmp, assets_dst)) {
            remove_file_utf8(portable_tmp);
            remove_file_utf8(assets_tmp);
            free(bl);
            lock_state();
            s_build_running = false;
            set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
            unlock_state();
            return 0;
        }
        write_stamp_file(stamp_path, want_stamp);
    }

    char sz_str[32], msg[128];
    format_size_mb(portable_sz, sz_str, sizeof(sz_str));
    snprintf(msg, sizeof(msg), i18n_ui("send_pc_ready_fmt"), sz_str);

    bool has_sdl = bl->has_sdl_lib;
    free(bl);

    lock_state();
    snprintf(s_share_dir, sizeof(s_share_dir), "%s", share_dir);
    snprintf(s_portable_path, sizeof(s_portable_path), "%s", portable_dst);
    snprintf(s_assets_path, sizeof(s_assets_path), "%s", assets_dst);
    s_portable_size = portable_sz;
    s_assets_size = assets_sz;
    s_has_bundled_sdl = has_sdl;
    s_archives_ready = true;
    s_build_running = false;
    set_status_locked(ANDROID_SEND_STATE_READY, 100, msg);
    unlock_state();
    return 0;
}

/* ================= Local LAN HTTP Server ================= */

static void pc_sock_close(pc_sock_t *fd) {
    if (!fd || *fd == PC_SOCK_INVALID) return;
#ifdef _WIN32
    closesocket(*fd);
#else
    close(*fd);
#endif
    *fd = PC_SOCK_INVALID;
}

static void pc_sock_set_nonblock(pc_sock_t fd) {
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(fd, FIONBIO, &nb);
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif
}

static bool pc_sock_would_block(void) {
#ifdef _WIN32
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINTR;
#else
    return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINTR;
#endif
}

static int pc_sock_send_nb(pc_sock_t fd, const void *buf, size_t len) {
#ifdef _WIN32
    return send(fd, (const char *)buf, (int)len, 0);
#elif defined(MSG_NOSIGNAL)
    return (int)send(fd, buf, len, MSG_NOSIGNAL);
#else
    return (int)send(fd, buf, len, 0);
#endif
}

typedef struct HttpClient {
    bool      active;
    pc_sock_t fd;
    uint64_t  last_active_us;

    char      req[HTTP_REQ_MAX];
    int       req_len;
    bool      req_done;

    /* Response buffer (header + optional small inline body) */
    char     *mem_buf;
    size_t    mem_len;
    size_t    mem_sent;

    /* Optional streaming file body (after mem_buf finishes) */
    FILE     *file;
    uint64_t  file_total;
    uint64_t  file_sent;
    uint8_t   chunk[HTTP_TX_CHUNK];
    size_t    chunk_len;
    size_t    chunk_pos;
    bool      is_download;
    int       last_reported_pct;
} HttpClient;

static void http_client_close(HttpClient *c) {
    if (!c || !c->active) return;
    pc_sock_close(&c->fd);
    if (c->file) {
        fclose(c->file);
        c->file = NULL;
    }
    free(c->mem_buf);
    c->mem_buf = NULL;
    memset(c, 0, sizeof(*c));
    c->fd = PC_SOCK_INVALID;
}

static char *build_landing_html(size_t *out_len) {
    char port_sz_str[32], asset_sz_str[32];
    bool has_sdl = false;
    lock_state();
    format_size_mb(s_portable_size, port_sz_str, sizeof(port_sz_str));
    format_size_mb(s_assets_size, asset_sz_str, sizeof(asset_sz_str));
    has_sdl = s_has_bundled_sdl;
    unlock_state();

    const char *sdl_note = has_sdl
        ? "Unzip and run — includes executable, SDL3, and game files (no saves)."
        : "Unzip and run — includes executable and game files (no saves; requires system SDL3).";

#ifdef __APPLE__
    const char *mac_note =
        "<p class=\"hint\">macOS tip: if Gatekeeper warns on a LAN download, right-click "
        "<code>snakeshd</code> and choose Open, or run <code>xattr -dr com.apple.quarantine SnakesHD</code>.</p>";
#else
    const char *mac_note = "";
#endif

    size_t cap = 8192u;
    char *html = (char *)malloc(cap);
    if (!html) return NULL;

    int n = snprintf(
        html, cap,
        "<!DOCTYPE html>\n"
        "<html lang=\"en\">\n"
        "<head>\n"
        "<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
        "<meta name=\"color-scheme\" content=\"dark\">\n"
        "<title>Snakes HD — Local Share</title>\n"
        "<style>\n"
        ":root{color-scheme:dark;--bg:#040510;--panel:#0b0e24;--line:#4455cc;--hi:#77aaff;--ok:#66ffaa;--txt:#eef2ff;--muted:#99a8d8;}\n"
        "*{box-sizing:border-box;}\n"
        "body{margin:0;min-height:100svh;display:grid;place-items:center;padding:20px;background:radial-gradient(circle at 50%% 25%%,#12184a 0%%,var(--bg) 68%%);color:var(--txt);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;}\n"
        "main{width:min(100%%,460px);background:rgba(11,14,36,.92);border:1px solid var(--line);border-radius:14px;padding:26px 22px;box-shadow:0 18px 50px rgba(0,0,0,.65),inset 0 1px 0 rgba(120,160,255,.25);text-align:center;}\n"
        ".emblem{width:112px;height:52px;margin:0 auto 6px;display:block;}\n"
        "h1{margin:0;font-size:28px;letter-spacing:.14em;color:#fff;text-shadow:0 0 18px rgba(102,153,255,.55);}\n"
        ".sub{margin:4px 0 20px;font-size:12px;letter-spacing:.12em;text-transform:uppercase;color:var(--muted);}\n"
        ".btn{display:block;width:100%%;padding:14px 16px;margin:10px 0 4px;border-radius:10px;text-decoration:none;font-weight:700;letter-spacing:.03em;transition:transform .08s ease,filter .12s ease;}\n"
        ".btn:active{transform:scale(.985);}\n"
        ".btn-pri{background:linear-gradient(180deg,#2639b8,#172074);color:#fff;border:1px solid var(--hi);box-shadow:0 0 20px rgba(85,130,255,.28);}\n"
        ".btn-sec{background:linear-gradient(180deg,#122938,#0c1824);color:#dffaf0;border:1px solid #3c997a;}\n"
        ".btn:hover{filter:brightness(1.12);}\n"
        ".meta{display:block;font-size:12px;font-weight:500;opacity:.85;margin-top:2px;}\n"
        ".desc{margin:4px 0 14px;font-size:13px;color:var(--muted);}\n"
        ".hint{margin:12px 0 0;padding:10px 12px;border-radius:8px;background:rgba(255,255,255,.04);border:1px solid rgba(119,170,255,.2);font-size:12px;color:var(--muted);text-align:left;}\n"
        "code{color:var(--ok);font-family:ui-monospace,SFMono-Regular,Consolas,monospace;}\n"
        "footer{margin-top:16px;font-size:12px;color:#7886b8;}\n"
        "</style>\n"
        "</head>\n"
        "<body>\n"
        "<main>\n"
        "<svg class=\"emblem\" viewBox=\"0 0 132 62\" aria-hidden=\"true\"><g stroke-linejoin=\"miter\" stroke-width=\"1\">"
        "<polygon points=\"21,29 31,35 31,42 21,36\" fill=\"#a80f1e\"/><polygon points=\"41,29 31,35 31,42 41,36\" fill=\"#780a16\"/><polygon points=\"31,23 41,29 31,35 21,29\" fill=\"#ec1f32\" stroke=\"#ffd6dc\"/>"
        "<polygon points=\"35,36 45,42 45,49 35,43\" fill=\"#a80f1e\"/><polygon points=\"55,36 45,42 45,49 55,43\" fill=\"#780a16\"/><polygon points=\"45,30 55,36 45,42 35,36\" fill=\"#ec1f32\" stroke=\"#ffd6dc\"/>"
        "<polygon points=\"49,29 59,35 59,42 49,36\" fill=\"#a80f1e\"/><polygon points=\"69,29 59,35 59,42 69,36\" fill=\"#780a16\"/><polygon points=\"59,23 69,29 59,35 49,29\" fill=\"#ec1f32\" stroke=\"#ffd6dc\"/>"
        "<polygon points=\"63,22 73,28 73,35 63,29\" fill=\"#ba1224\"/><polygon points=\"83,22 73,28 73,35 83,29\" fill=\"#780a16\"/><polygon points=\"73,16 83,22 73,28 63,22\" fill=\"#ff384a\" stroke=\"#fff\"/>"
        "<polygon points=\"103,7 110,16 103,24 96,16\" fill=\"#66ffaa\" stroke=\"#e6fff0\"/></g></svg>\n"
        "<h1>SNAKES HD</h1>\n"
        "<p class=\"sub\">Offline LAN Send Game</p>\n"
        "<a class=\"btn btn-pri\" href=\"/%s\" download=\"%s\">Download Portable Game (%s)<span class=\"meta\">%s &bull; %s</span></a>\n"
        "<p class=\"desc\">%s</p>\n"
        "<a class=\"btn btn-sec\" href=\"/%s\" download=\"%s\">Download Game Assets Only<span class=\"meta\">%s &bull; %s</span></a>\n"
        "<p class=\"desc\">For another OS, Android, or the Web version &mdash; import directly inside Snakes HD.</p>\n"
        "%s\n"
        "<footer>Served directly over local Wi-Fi / LAN &mdash; no saves or settings shared.</footer>\n"
        "</main>\n"
        "</body>\n"
        "</html>\n",
        k_portable_zip, k_portable_zip, k_os_label, k_portable_zip, port_sz_str,
        sdl_note,
        k_assets_zip, k_assets_zip, k_assets_zip, asset_sz_str,
        mac_note);

    if (n <= 0 || (size_t)n >= cap) {
        free(html);
        return NULL;
    }
    *out_len = (size_t)n;
    return html;
}

static void http_prepare_simple_response(HttpClient *c, const char *status_line,
                                         const char *content_type,
                                         const char *body, size_t body_len,
                                         bool head_only) {
    char hdr[1024];
    int hlen = snprintf(
        hdr, sizeof(hdr),
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %llu\r\n"
        "Connection: close\r\n"
        "Cache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\n"
        "Referrer-Policy: no-referrer\r\n"
        "Cross-Origin-Resource-Policy: same-origin\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n"
        "\r\n",
        status_line, content_type, (unsigned long long)body_len);
    if (hlen <= 0) return;

    size_t send_body = head_only ? 0u : body_len;
    c->mem_buf = (char *)malloc((size_t)hlen + send_body);
    if (!c->mem_buf) return;
    memcpy(c->mem_buf, hdr, (size_t)hlen);
    if (send_body > 0 && body) {
        memcpy(c->mem_buf + hlen, body, send_body);
    }
    c->mem_len = (size_t)hlen + send_body;
    c->mem_sent = 0;
}

static void http_prepare_file_response(HttpClient *c, const char *host_path,
                                       const char *download_name, bool head_only) {
    SDL_PathInfo info;
    if (!host_path || !host_path[0] || !SDL_GetPathInfo(host_path, &info) ||
        info.type != SDL_PATHTYPE_FILE || info.size <= 0) {
        const char *nf = "Not found\n";
        http_prepare_simple_response(c, "404 Not Found", "text/plain; charset=utf-8", nf, strlen(nf), head_only);
        return;
    }

    FILE *f = NULL;
    if (!head_only) {
        f = open_file_utf8(host_path, "rb");
        if (!f) {
            const char *er = "File unavailable\n";
            http_prepare_simple_response(c, "500 Internal Server Error", "text/plain; charset=utf-8", er, strlen(er), head_only);
            return;
        }
    }

    char hdr[1024];
    int hlen = snprintf(
        hdr, sizeof(hdr),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/zip\r\n"
        "Content-Disposition: attachment; filename=\"%s\"\r\n"
        "Content-Length: %llu\r\n"
        "Connection: close\r\n"
        "Cache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\n"
        "Referrer-Policy: no-referrer\r\n"
        "Cross-Origin-Resource-Policy: same-origin\r\n"
        "\r\n",
        download_name, (unsigned long long)info.size);
    if (hlen <= 0) {
        if (f) fclose(f);
        return;
    }

    c->mem_buf = (char *)malloc((size_t)hlen);
    if (!c->mem_buf) {
        if (f) fclose(f);
        return;
    }
    memcpy(c->mem_buf, hdr, (size_t)hlen);
    c->mem_len = (size_t)hlen;
    c->mem_sent = 0;
    c->file = f;
    c->file_total = (uint64_t)info.size;
    c->file_sent = 0;
    c->is_download = !head_only;
    c->last_reported_pct = -1;

    if (c->is_download) {
        char msg[128];
        snprintf(msg, sizeof(msg), i18n_ui("send_pc_sending_fmt"), 0);
        set_status_mt(ANDROID_SEND_STATE_WORKING, 0, msg);
    }
}

static void http_handle_request(HttpClient *c) {
    char method[16], path[256];
    method[0] = '\0';
    path[0] = '\0';
    if (sscanf(c->req, "%15s %255s", method, path) != 2) {
        const char *bad = "Bad Request\n";
        http_prepare_simple_response(c, "400 Bad Request", "text/plain; charset=utf-8", bad, strlen(bad), false);
        return;
    }

    bool is_get  = (strcmp(method, "GET") == 0);
    bool is_head = (strcmp(method, "HEAD") == 0);
    if (!is_get && !is_head) {
        const char *na = "Method Not Allowed\n";
        http_prepare_simple_response(c, "405 Method Not Allowed", "text/plain; charset=utf-8", na, strlen(na), false);
        return;
    }

    /* Strip query string if present */
    char *q = strchr(path, '?');
    if (q) *q = '\0';

    char portable_route[128];
    snprintf(portable_route, sizeof(portable_route), "/%s", k_portable_zip);

    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        size_t html_len = 0;
        char *html = build_landing_html(&html_len);
        if (html) {
            http_prepare_simple_response(c, "200 OK", "text/html; charset=utf-8", html, html_len, is_head);
            free(html);
        } else {
            const char *er = "Out of memory\n";
            http_prepare_simple_response(c, "500 Internal Server Error", "text/plain; charset=utf-8", er, strlen(er), is_head);
        }
    } else if (strcmp(path, portable_route) == 0 || strcmp(path, "/portable.zip") == 0) {
        char ppath[1024];
        lock_state();
        snprintf(ppath, sizeof(ppath), "%s", s_portable_path);
        unlock_state();
        http_prepare_file_response(c, ppath, k_portable_zip, is_head);
    } else if (strcmp(path, "/6r45_1.zip") == 0) {
        char apath[1024];
        lock_state();
        snprintf(apath, sizeof(apath), "%s", s_assets_path);
        unlock_state();
        http_prepare_file_response(c, apath, k_assets_zip, is_head);
    } else if (strcmp(path, "/favicon.ico") == 0) {
        http_prepare_simple_response(c, "204 No Content", "image/x-icon", "", 0, true);
    } else {
        const char *nf = "Not Found\n";
        http_prepare_simple_response(c, "404 Not Found", "text/plain; charset=utf-8", nf, strlen(nf), is_head);
    }
}

static int SDLCALL lan_server_thread_fn(void *userdata) {
    (void)userdata;
    HttpClient clients[MAX_HTTP_CLIENTS];
    memset(clients, 0, sizeof(clients));
    for (int i = 0; i < MAX_HTTP_CLIENTS; i++) clients[i].fd = PC_SOCK_INVALID;

    while (!s_lan_stop) {
        pc_sock_t lfd = s_lan_listen_fd;
        if (lfd == PC_SOCK_INVALID) break;

        fd_set rfds, wfds;
        FD_ZERO(&rfds);
        FD_ZERO(&wfds);
        FD_SET(lfd, &rfds);
#ifndef _WIN32
        int max_fd = lfd;
#else
        int max_fd = 0;
#endif

        for (int i = 0; i < MAX_HTTP_CLIENTS; i++) {
            if (!clients[i].active || clients[i].fd == PC_SOCK_INVALID) continue;
            if (!clients[i].req_done) {
                FD_SET(clients[i].fd, &rfds);
            } else {
                FD_SET(clients[i].fd, &wfds);
            }
#ifndef _WIN32
            if (clients[i].fd > max_fd) max_fd = clients[i].fd;
#endif
        }

        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 50000; /* 50 ms responsive shutdown cadence */

        int rc = select(max_fd + 1, &rfds, &wfds, NULL, &tv);
        if (rc < 0) {
            if (pc_sock_would_block()) continue;
            break;
        }

        uint64_t now_us = rt_now_us();

        /* Accept new connections */
        if (rc > 0 && FD_ISSET(lfd, &rfds)) {
            for (;;) {
                struct sockaddr_in caddr;
                pc_socklen_t clen = (pc_socklen_t)sizeof(caddr);
                pc_sock_t cfd = accept(lfd, (struct sockaddr *)&caddr, &clen);
                if (cfd == PC_SOCK_INVALID) break;
                pc_sock_set_nonblock(cfd);
#ifdef SO_NOSIGPIPE
                {
                    int one = 1;
                    setsockopt(cfd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
                }
#endif
                int slot = -1;
                for (int i = 0; i < MAX_HTTP_CLIENTS; i++) {
                    if (!clients[i].active) { slot = i; break; }
                }
                if (slot < 0) {
                    pc_sock_close(&cfd);
                    break;
                }
                memset(&clients[slot], 0, sizeof(clients[slot]));
                clients[slot].active = true;
                clients[slot].fd = cfd;
                clients[slot].last_active_us = now_us;
            }
        }

        /* Pump active clients */
        for (int i = 0; i < MAX_HTTP_CLIENTS; i++) {
            HttpClient *c = &clients[i];
            if (!c->active) continue;

            if (!c->req_done) {
                if (rc > 0 && FD_ISSET(c->fd, &rfds)) {
                    int space = HTTP_REQ_MAX - 1 - c->req_len;
                    if (space <= 0) {
                        http_client_close(c);
                        continue;
                    }
                    int got = (int)recv(c->fd, c->req + c->req_len, (size_t)space, 0);
                    if (got <= 0) {
                        if (got < 0 && pc_sock_would_block()) continue;
                        http_client_close(c);
                        continue;
                    }
                    c->req_len += got;
                    c->req[c->req_len] = '\0';
                    c->last_active_us = now_us;

                    if (strstr(c->req, "\r\n\r\n") != NULL || strstr(c->req, "\n\n") != NULL) {
                        c->req_done = true;
                        http_handle_request(c);
                        if (!c->mem_buf) {
                            http_client_close(c);
                            continue;
                        }
                    }
                } else if (now_us - c->last_active_us > HTTP_IDLE_US) {
                    http_client_close(c);
                }
            } else if (rc > 0 && FD_ISSET(c->fd, &wfds)) {
                c->last_active_us = now_us;
                /* 1. Flush in-memory header/body */
                if (c->mem_sent < c->mem_len) {
                    int sent = pc_sock_send_nb(c->fd, c->mem_buf + c->mem_sent, c->mem_len - c->mem_sent);
                    if (sent <= 0) {
                        if (sent < 0 && pc_sock_would_block()) continue;
                        http_client_close(c);
                        continue;
                    }
                    c->mem_sent += (size_t)sent;
                    continue;
                }

                /* 2. Stream file body if any */
                if (c->file) {
                    if (c->chunk_pos >= c->chunk_len) {
                        size_t rd = fread(c->chunk, 1, sizeof(c->chunk), c->file);
                        if (rd == 0) {
                            bool completed = (c->is_download && c->file_sent >= c->file_total);
                            http_client_close(c);
                            if (completed) {
                                lock_state();
                                s_downloads++;
                                char msg[128];
                                snprintf(msg, sizeof(msg), i18n_ui("send_pc_sent_fmt"), s_downloads);
                                set_status_locked(ANDROID_SEND_STATE_READY, 100, msg);
                                unlock_state();
                            }
                            continue;
                        }
                        c->chunk_len = rd;
                        c->chunk_pos = 0;
                    }

                    int sent = pc_sock_send_nb(c->fd, c->chunk + c->chunk_pos, c->chunk_len - c->chunk_pos);
                    if (sent <= 0) {
                        if (sent < 0 && pc_sock_would_block()) continue;
                        http_client_close(c);
                        continue;
                    }
                    c->chunk_pos += (size_t)sent;
                    c->file_sent += (uint64_t)sent;

                    if (c->is_download && c->file_total > 0) {
                        int pct = (int)((c->file_sent * 100ull) / c->file_total);
                        if (pct > 100) pct = 100;
                        if (pct != c->last_reported_pct && (pct == 100 || pct - c->last_reported_pct >= 2)) {
                            c->last_reported_pct = pct;
                            char msg[128];
                            snprintf(msg, sizeof(msg), i18n_ui("send_pc_sending_fmt"), pct);
                            set_status_mt(ANDROID_SEND_STATE_WORKING, pct, msg);
                        }
                    }

                    if (c->file_sent >= c->file_total) {
                        bool was_dl = c->is_download;
                        http_client_close(c);
                        if (was_dl) {
                            lock_state();
                            s_downloads++;
                            char msg[128];
                            snprintf(msg, sizeof(msg), i18n_ui("send_pc_sent_fmt"), s_downloads);
                            set_status_locked(ANDROID_SEND_STATE_READY, 100, msg);
                            unlock_state();
                        }
                    }
                } else {
                    http_client_close(c);
                }
            }
        }
    }

    for (int i = 0; i < MAX_HTTP_CLIENTS; i++) {
        http_client_close(&clients[i]);
    }
    return 0;
}

static bool start_lan_server_main_thread(void) {
    if (s_lan_active) return true;

    /* Ensure Winsock is initialized & obtain primary LAN IPv4 */
    char ip[48];
    lan_comms_get_local_ip(ip, sizeof(ip));

    pc_sock_t lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd == PC_SOCK_INVALID) {
        set_status_mt(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_lan"));
        return false;
    }

#ifndef _WIN32
    {
        int one = 1;
        setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    }
#endif

    int base_port = (g_cfg.mp_port >= 1024 && g_cfg.mp_port <= 65500) ? (g_cfg.mp_port + 5) : 26455;
    bool bound = false;
    for (int off = 0; off <= 16; off++) {
        uint16_t try_port = (off < 16) ? (uint16_t)(base_port + off) : 0u;
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(try_port);
        if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            bound = true;
            break;
        }
    }

    if (!bound || listen(lfd, 8) != 0) {
        pc_sock_close(&lfd);
        set_status_mt(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_lan"));
        return false;
    }

    struct sockaddr_in actual;
    pc_socklen_t alen = (pc_socklen_t)sizeof(actual);
    uint16_t port = (uint16_t)base_port;
    if (getsockname(lfd, (struct sockaddr *)&actual, &alen) == 0) {
        port = ntohs(actual.sin_port);
    }
    pc_sock_set_nonblock(lfd);

    char url[96];
    snprintf(url, sizeof(url), "http://%s:%u", ip, (unsigned)port);

    SnakesQrCode qr;
    memset(&qr, 0, sizeof(qr));
    snakes_qr_encode_text(url, &qr);

    lock_state();
    s_lan_listen_fd = lfd;
    s_lan_stop = false;
    s_lan_active = true;
    snprintf(s_url, sizeof(s_url), "%s", url);
    s_qr = qr;
    unlock_state();

    s_lan_thread = SDL_CreateThread(lan_server_thread_fn, "SnakesLanShare", NULL);
    if (!s_lan_thread) {
        lock_state();
        s_lan_active = false;
        s_url[0] = '\0';
        s_qr.size = 0;
        pc_sock_close(&s_lan_listen_fd);
        set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_lan"));
        unlock_state();
        return false;
    }

    /* Auto-copy LAN URL to clipboard on start (main thread!) */
    bool copied = SDL_SetClipboardText(url);
    set_status_mt(ANDROID_SEND_STATE_READY, 100,
                  copied ? i18n_ui("send_pc_lan_copied") : i18n_ui("send_pc_lan_waiting"));
    fprintf(stderr, "[SEND] LAN Share active at %s\n", url);
    return true;
}

/* ================= Save ZIP Dialog & Open Share Folder ================= */

static bool copy_file_utf8(const char *src, const char *dst) {
    FILE *in = open_file_utf8(src, "rb");
    if (!in) return false;
    FILE *out = open_file_utf8(dst, "wb");
    if (!out) { fclose(in); return false; }

    uint8_t buf[32768];
    bool ok = true;
    for (;;) {
        size_t n = fread(buf, 1, sizeof(buf), in);
        if (n > 0) {
            if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
        }
        if (n < sizeof(buf)) {
            if (ferror(in)) ok = false;
            break;
        }
    }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

static void SDLCALL save_zip_dialog_cb(void *userdata, const char * const *filelist, int filter) {
    (void)userdata;
    (void)filter;

    lock_state();
    s_save_dialog_open = false;
    char src[1024];
    snprintf(src, sizeof(src), "%s", s_portable_path);
    unlock_state();

    if (!filelist) {
        set_status_mt(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_save"));
        return;
    }
    if (!filelist[0] || !filelist[0][0]) {
        /* User cancelled — leave current status intact */
        return;
    }

    char dst[1200];
    snprintf(dst, sizeof(dst), "%s", filelist[0]);
    size_t len = strlen(dst);
    if (len < 4u || SDL_strcasecmp(dst + len - 4u, ".zip") != 0) {
        if (len + 4u < sizeof(dst)) {
            strcat(dst, ".zip");
        }
    }

    if (copy_file_utf8(src, dst)) {
        set_status_mt(ANDROID_SEND_STATE_READY, 100, i18n_ui("send_pc_saved"));
        fprintf(stderr, "[SEND] Saved portable ZIP to %s\n", dst);
    } else {
        set_status_mt(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_save"));
    }
}

static void percent_encode_file_url(const char *abs_path, char *out, size_t cap) {
    size_t pos = 0;
    const char *pfx = "file://";
    while (*pfx && pos + 1u < cap) out[pos++] = *pfx++;
    if (abs_path[0] != '/' && pos + 1u < cap) out[pos++] = '/';

    for (const unsigned char *p = (const unsigned char *)abs_path; *p && pos + 4u < cap; p++) {
        unsigned char ch = *p;
        if (ch == '\\') ch = '/';
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '/' || ch == '-' ||
            ch == '_' || ch == '.' || ch == '~' || ch == ':') {
            out[pos++] = (char)ch;
        } else {
            static const char k_hex[] = "0123456789ABCDEF";
            out[pos++] = '%';
            out[pos++] = k_hex[(ch >> 4) & 0xFu];
            out[pos++] = k_hex[ch & 0xFu];
        }
    }
    out[pos] = '\0';
}

/* ================= Public Lifecycle & Actions ================= */

void pc_send_game_init(void) {
    if (!s_lock) {
        s_lock = SDL_CreateMutex();
    }
    lock_state();
    s_state = ANDROID_SEND_STATE_IDLE;
    s_pct = 0;
    s_status[0] = '\0';
    s_url[0] = '\0';
    s_dirty = false;
    s_page_visible = false;
    s_archives_ready = false;
    s_downloads = 0;
    s_pending_lan_after_build = false;
    s_pending_save_after_build = false;
    s_save_dialog_open = false;
    memset(&s_qr, 0, sizeof(s_qr));
    unlock_state();
}

void pc_send_game_set_window(SDL_Window *win) {
    s_window = win;
}

void pc_send_game_stop_lan(void) {
    SDL_Thread *th = NULL;
    lock_state();
    s_lan_stop = true;
    s_lan_active = false;
    s_url[0] = '\0';
    s_qr.size = 0;
    pc_sock_close(&s_lan_listen_fd);
    th = s_lan_thread;
    s_lan_thread = NULL;
    s_dirty = true;
    unlock_state();

    if (th) {
        SDL_WaitThread(th, NULL);
    }

    lock_state();
    if (s_archives_ready && !s_build_running) {
        char sz_str[32], msg[128];
        format_size_mb(s_portable_size, sz_str, sizeof(sz_str));
        snprintf(msg, sizeof(msg), i18n_ui("send_pc_ready_fmt"), sz_str);
        set_status_locked(ANDROID_SEND_STATE_READY, 100, msg);
    }
    unlock_state();
}

void pc_send_game_shutdown(void) {
    pc_send_game_stop_lan();

    SDL_Thread *bth = NULL;
    lock_state();
    s_build_cancel = true;
    bth = s_build_thread;
    s_build_thread = NULL;
    unlock_state();

    if (bth) {
        SDL_WaitThread(bth, NULL);
    }
    s_build_cancel = false;
    s_window = NULL;

    if (s_lock) {
        SDL_DestroyMutex(s_lock);
        s_lock = NULL;
    }
}

void pc_send_game_prepare(void) {
    SDL_Thread *old_th = NULL;
    lock_state();
    if (s_build_running) {
        unlock_state();
        return;
    }
    old_th = s_build_thread;
    s_build_thread = NULL;
    s_build_cancel = false;
    s_build_running = true;
    set_status_locked(ANDROID_SEND_STATE_WORKING, 5, i18n_ui("send_pc_checking"));
    unlock_state();

    if (old_th) {
        SDL_WaitThread(old_th, NULL);
    }

    SDL_Thread *th = SDL_CreateThread(build_worker_fn, "SnakesZipBuild", NULL);
    lock_state();
    if (th) {
        s_build_thread = th;
    } else {
        s_build_running = false;
        set_status_locked(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_write"));
    }
    unlock_state();
}

void pc_send_game_toggle_lan(void) {
    if (pc_send_game_is_lan_active()) {
        pc_send_game_stop_lan();
        return;
    }

    lock_state();
    bool ready = s_archives_ready;
    bool building = s_build_running;
    if (!ready) {
        s_pending_lan_after_build = true;
    }
    unlock_state();

    if (!ready) {
        if (!building) pc_send_game_prepare();
        return;
    }
    start_lan_server_main_thread();
}

void pc_send_game_copy_url(void) {
    char url[96];
    lock_state();
    bool active = s_lan_active;
    snprintf(url, sizeof(url), "%s", s_url);
    unlock_state();

    if (!active || url[0] == '\0') return;
    if (SDL_SetClipboardText(url)) {
        set_status_mt(ANDROID_SEND_STATE_READY, 100, i18n_ui("send_pc_lan_copied"));
    }
}

bool pc_send_game_is_lan_active(void) {
    lock_state();
    bool a = s_lan_active;
    unlock_state();
    return a;
}

void pc_send_game_save_zip_dialog(void) {
    lock_state();
    bool ready = s_archives_ready;
    bool building = s_build_running;
    bool dlg_open = s_save_dialog_open;
    if (!ready) {
        s_pending_save_after_build = true;
    } else if (!dlg_open) {
        s_save_dialog_open = true;
    }
    unlock_state();

    if (!ready) {
        if (!building) pc_send_game_prepare();
        return;
    }
    if (dlg_open) return;

    static const SDL_DialogFileFilter k_filters[2] = {
        { "ZIP Archive (*.zip)", "zip" },
        { "All Files", "*" }
    };

    char def_loc[1024];
    const char *dl = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
    if (dl && dl[0]) {
        snprintf(def_loc, sizeof(def_loc), "%s%s", dl, k_portable_zip);
    } else {
        snprintf(def_loc, sizeof(def_loc), "%s", k_portable_zip);
    }

    SDL_ShowSaveFileDialog(save_zip_dialog_cb, NULL, s_window, k_filters, 2, def_loc);
}

void pc_send_game_open_folder(void) {
    char dir[768], zip_path[1024];
    lock_state();
    bool ready = s_archives_ready;
    snprintf(dir, sizeof(dir), "%s", s_share_dir);
    snprintf(zip_path, sizeof(zip_path), "%s", s_portable_path);
    unlock_state();

    if (!ready || dir[0] == '\0') {
        pc_send_game_prepare();
        return;
    }

#ifdef _WIN32
    {
        char arg[1100];
        snprintf(arg, sizeof(arg), "/select,\"%s\"", zip_path);
        int wlen = MultiByteToWideChar(CP_UTF8, 0, arg, -1, NULL, 0);
        if (wlen > 0 && wlen <= 2048) {
            wchar_t warg[2048];
            MultiByteToWideChar(CP_UTF8, 0, arg, -1, warg, wlen);
            if ((INT_PTR)ShellExecuteW(NULL, L"open", L"explorer.exe", warg, NULL, SW_SHOWNORMAL) > 32) {
                set_status_mt(ANDROID_SEND_STATE_READY, 100, i18n_ui("send_pc_folder_opened"));
                return;
            }
        }
    }
#endif

    char url[1600];
    percent_encode_file_url(dir, url, sizeof(url));
    if (SDL_OpenURL(url)) {
        set_status_mt(ANDROID_SEND_STATE_READY, 100, i18n_ui("send_pc_folder_opened"));
    } else {
        set_status_mt(ANDROID_SEND_STATE_ERROR, 0, i18n_ui("send_pc_err_open"));
    }
}

void pc_send_game_get_status(int *out_state, int *out_pct,
                             char *out_status, size_t status_cap,
                             char *out_url, size_t url_cap,
                             bool *out_lan_active, int *out_downloads) {
    lock_state();
    if (out_state)      *out_state = s_state;
    if (out_pct)        *out_pct = s_pct;
    if (out_status && status_cap > 0) snprintf(out_status, status_cap, "%s", s_status);
    if (out_url && url_cap > 0)       snprintf(out_url, url_cap, "%s", s_url);
    if (out_lan_active) *out_lan_active = s_lan_active;
    if (out_downloads)  *out_downloads = s_downloads;
    unlock_state();
}

bool pc_send_game_poll_dirty(void) {
    bool dirty = false;
    bool run_lan = false;
    bool run_save = false;

    lock_state();
    dirty = s_dirty;
    s_dirty = false;
    if (s_archives_ready && !s_build_running) {
        if (s_pending_lan_after_build) {
            s_pending_lan_after_build = false;
            run_lan = true;
        }
        if (s_pending_save_after_build) {
            s_pending_save_after_build = false;
            run_save = true;
        }
    }
    unlock_state();

    if (run_lan) {
        start_lan_server_main_thread();
        dirty = true;
    }
    if (run_save) {
        pc_send_game_save_zip_dialog();
    }
    return dirty;
}

void pc_send_game_set_page_visible(bool visible) {
    bool was_visible = false;
    bool lan_on = false;
    lock_state();
    was_visible = s_page_visible;
    s_page_visible = visible;
    lan_on = s_lan_active;
    unlock_state();

    if (was_visible != visible) {
        g_rt.frame_dirty = true;
    }
    if (!visible && lan_on) {
        pc_send_game_stop_lan();
    }
}

/* ================= Crisp Native-Resolution QR Overlay ================= */

void pc_send_game_render_qr_overlay(int win_w, int win_h) {
    if (win_w <= 0 || win_h <= 0) return;

    SnakesQrCode qr;
    bool visible = false;
    bool lan_on = false;
    int pct = 100;
    int state = ANDROID_SEND_STATE_IDLE;
    char status_copy[128];
    status_copy[0] = '\0';

    lock_state();
    visible = s_page_visible;
    lan_on  = s_lan_active;
    pct     = s_pct;
    state   = s_state;
    snprintf(status_copy, sizeof(status_copy), "%s", s_status);
    if (visible && lan_on && s_qr.size > 0) {
        qr = s_qr;
    } else {
        qr.size = 0;
    }
    unlock_state();

    if (!visible || !lan_on || qr.size <= 0) return;

    /* Compute where the 176x208 menu column sits in screen pixels */
    const float orig_aspect = (float)SCREEN_W / (float)SCREEN_H;
    float win_aspect = (float)win_w / (float)win_h;
    float virt_scale = (win_aspect >= orig_aspect)
        ? ((float)win_h / (float)SCREEN_H)
        : ((float)win_w / (float)SCREEN_W);
    float menu_w_px = (float)SCREEN_W * virt_scale;
    float menu_h_px = (float)SCREEN_H * virt_scale;
    float menu_x0   = ((float)win_w - menu_w_px) * 0.5f;
    float menu_y0   = ((float)win_h - menu_h_px) * 0.5f;
    float menu_x1   = menu_x0 + menu_w_px;
    float menu_y1   = menu_y0 + menu_h_px;

    float right_margin  = (float)win_w - menu_x1;
    float bottom_margin = (float)win_h - menu_y1;

    /* Quiet zone = 3 modules on each side (total = qr.size + 6) */
    const int qz = 3;
    int total_mods = qr.size + qz * 2;

    bool inline_mode = false;
    float card_x0 = 0.0f, card_y0 = 0.0f, card_x1 = 0.0f, card_y1 = 0.0f;
    float card_w = 0.0f, card_h = 0.0f;
    float qr_x0 = 0.0f, qr_y0 = 0.0f;
    float pad_top = 0.0f, pad_bot = 0.0f, label_h = 0.0f;
    int mod_px = 2, qr_px = 0;

    if (right_margin >= 132.0f || bottom_margin >= 132.0f) {
        float box_cx, box_cy, max_qr_px;
        if (right_margin >= 132.0f) {
            /* Widescreen (HD or pillarboxed Vanilla): right side panel beside menu */
            box_cx = menu_x1 + right_margin * 0.5f;
            box_cy = (float)win_h * 0.5f;
            float max_w = right_margin - 28.0f;
            float max_h = (float)win_h * 0.56f;
            max_qr_px = (max_w < max_h) ? max_w : max_h;
            if (max_qr_px > 340.0f) max_qr_px = 340.0f;
            label_h = floorf(max_qr_px * 0.075f);
            if (label_h < 11.0f) label_h = 11.0f;
            if (label_h > 17.0f) label_h = 17.0f;
        } else {
            /* Tall portrait desktop window: bottom panel below menu */
            box_cx = (float)win_w * 0.5f;
            box_cy = menu_y1 + bottom_margin * 0.5f;
            float max_w = (float)win_w - 36.0f;
            float max_h = bottom_margin - 36.0f;
            max_qr_px = (max_w < max_h) ? max_w : max_h;
            if (max_qr_px > 260.0f) max_qr_px = 260.0f;
            label_h = 12.0f;
        }

        mod_px = (int)floorf(max_qr_px / (float)total_mods);
        if (mod_px < 2) mod_px = 2;
        qr_px = mod_px * total_mods;

        float pad_x = 12.0f;
        pad_top = label_h + 16.0f;
        pad_bot = label_h + 14.0f;

        card_w = (float)qr_px + pad_x * 2.0f;
        card_h = (float)qr_px + pad_top + pad_bot;
        card_x0 = floorf(box_cx - card_w * 0.5f);
        card_y0 = floorf(box_cy - card_h * 0.5f);
        card_x1 = card_x0 + card_w;
        card_y1 = card_y0 + card_h;
        qr_x0 = floorf(card_x0 + pad_x);
        qr_y0 = floorf(card_y0 + pad_top);
    } else {
        /* Narrow 4:5 window: full-width cyber banner covering the status/progress band
         * (y=44..99) with crisp QR on the right and status/scan prompt on the left. */
        if (state == ANDROID_SEND_STATE_WORKING && pct > 0 && pct < 100) {
            return; /* Let the progress bar shine during active transfer in narrow 4:5 mode */
        }
        inline_mode = true;
        card_x0 = floorf(menu_x0 + 8.0f * virt_scale);
        card_x1 = floorf(menu_x1 - 8.0f * virt_scale);
        card_y0 = floorf(menu_y0 + 44.0f * virt_scale);
        card_y1 = floorf(menu_y0 + 99.0f * virt_scale);
        card_w = card_x1 - card_x0;
        card_h = card_y1 - card_y0;

        float max_qr_px = card_h - 12.0f;
        if (max_qr_px > card_w * 0.45f) max_qr_px = card_w * 0.45f;
        mod_px = (int)floorf(max_qr_px / (float)total_mods);
        if (mod_px < 2) mod_px = 2;
        qr_px = mod_px * total_mods;

        float inner_pad = floorf((card_h - (float)qr_px) * 0.5f);
        if (inner_pad < 5.0f) inner_pad = 5.0f;
        qr_x0 = floorf(card_x1 - inner_pad - (float)qr_px);
        qr_y0 = floorf(card_y0 + (card_h - (float)qr_px) * 0.5f);
        label_h = floorf(card_h * 0.115f);
        if (label_h < 10.0f) label_h = 10.0f;
        if (label_h > 15.0f) label_h = 15.0f;
    }

    gl_ui_begin(win_w, win_h);

    /* Snakes cyber-panel backdrop with chamfered corners */
    float ch = inline_mode ? 7.0f : 9.0f;
    float poly[16] = {
        card_x0 + ch, card_y0,
        card_x1 - ch, card_y0,
        card_x1,      card_y0 + ch,
        card_x1,      card_y1 - ch,
        card_x1 - ch, card_y1,
        card_x0 + ch, card_y1,
        card_x0,      card_y1 - ch,
        card_x0,      card_y0 + ch
    };
    gl_ui_fill_poly(poly, 8, 0.03f, 0.04f, 0.14f, inline_mode ? 0.98f : 0.94f, true);
    gl_ui_stroke_poly(poly, 8, inline_mode ? 1.8f : 2.0f, 0.40f, 0.62f, 1.0f, 0.90f);

    /* Pure white quiet-zone square */
    gl_ui_fill_rect(qr_x0, qr_y0, qr_x0 + (float)qr_px, qr_y0 + (float)qr_px, 1.0f, 1.0f, 1.0f, 1.0f);

    /* Crisp dark QR modules (integer-aligned pixels) */
    for (int y = 0; y < qr.size; y++) {
        float py0 = qr_y0 + (float)((y + qz) * mod_px);
        float py1 = py0 + (float)mod_px;
        int x = 0;
        while (x < qr.size) {
            if (!snakes_qr_get(&qr, x, y)) {
                x++;
                continue;
            }
            /* Merge horizontal dark runs to cut quad count cleanly */
            int x_end = x + 1;
            while (x_end < qr.size && snakes_qr_get(&qr, x_end, y)) {
                x_end++;
            }
            float px0 = qr_x0 + (float)((x + qz) * mod_px);
            float px1 = qr_x0 + (float)((x_end + qz) * mod_px);
            gl_ui_fill_rect(px0, py0, px1, py1, 0.0f, 0.0f, 0.0f, 1.0f);
            x = x_end;
        }
    }

    if (!inline_mode) {
        gl_ui_text_centered(i18n_ui("send_pc_qr_top"),
                            card_x0 + card_w * 0.5f,
                            card_y0 + pad_top * 0.5f,
                            label_h,
                            0.45f, 1.0f, 0.72f, 0.98f);
        gl_ui_text_centered(i18n_ui("send_pc_qr_bot"),
                            card_x0 + card_w * 0.5f,
                            qr_y0 + (float)qr_px + pad_bot * 0.5f,
                            label_h * 0.85f,
                            0.67f, 0.72f, 1.0f, 0.95f);
    } else {
        float text_cx = card_x0 + (qr_x0 - card_x0) * 0.5f;
        gl_ui_text_centered(i18n_ui("send_pc_qr_top"),
                            text_cx,
                            card_y0 + card_h * 0.28f,
                            label_h,
                            0.45f, 1.0f, 0.72f, 0.98f);
        if (status_copy[0] != '\0') {
            gl_ui_text_centered(status_copy,
                                text_cx,
                                card_y0 + card_h * 0.52f,
                                label_h * 0.90f,
                                1.0f, 1.0f, 1.0f, 0.96f);
        }
        gl_ui_text_centered(i18n_ui("send_pc_qr_bot"),
                            text_cx,
                            card_y0 + card_h * 0.76f,
                            label_h * 0.82f,
                            0.67f, 0.72f, 1.0f, 0.92f);
    }

    gl_ui_end();
}

#endif /* !__ANDROID__ && !__EMSCRIPTEN__ */
