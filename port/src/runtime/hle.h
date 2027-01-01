#ifndef SNAKES_HLE_H
#define SNAKES_HLE_H

#include <stdint.h>
#include <stdbool.h>
#include "cpu.h"

/* Global runtime state shared across HLE modules and SDL host */
#define SCREEN_W 176
#define SCREEN_H 208

typedef struct ActiveObj {
    uint32_t obj_addr;     /* guest CActive* */
    int      priority;
    bool     is_timer;
    bool     is_periodic;
    uint64_t due_us;       /* monotonic host microseconds when due */
    uint64_t interval_us;  /* periodic interval */
    uint32_t cb_fn;        /* CPeriodic TCallBack::iFunction */
    uint32_t cb_ptr;       /* CPeriodic TCallBack::iPtr */
    bool     armed;
} ActiveObj;

#define MAX_ACTIVES 64

typedef struct HostAudioState {
    uint32_t stream_obj;
    uint32_t callback_obj; /* MMdaAudioOutputStreamCallback* */
    bool     opened;
    bool     pending_open_cb;
    uint32_t pending_buf_des; /* TDesC8* currently playing */
    bool     pending_buf_cb;
    int      sample_rate;
    int      channels;
    int      volume;
    uint64_t total_pcm_bytes;
    void    (*on_pcm)(const int16_t *samples, int num_bytes, int rate, int ch);
    bool    (*can_accept_pcm)(void);
} HostAudioState;

typedef struct RuntimeState {
    /* Screen framebuffer (ARGB8888 host view + guest 16-bit EColor4K/64K backing) */
    uint32_t screen_rgba[SCREEN_W * SCREEN_H];
    uint32_t screen_fb_guest;      /* guest RAM address of primary screen/DSA bitmap */
    int      screen_display_mode;  /* EColor4K (10) or EColor64K (7) */
    uint64_t frame_count;
    bool     frame_dirty;
    bool     gl_frame_ready;       /* true when HD OpenGL hook rendered the current frame */
    bool     quit_requested;

    /* Symbian singletons in guest memory */
    uint32_t coe_env_addr;
    uint32_t screen_dev_addr;
    uint32_t window_addr;
    uint32_t system_gc_addr;
    uint32_t dsa_addr;
    uint32_t app_addr;
    uint32_t doc_addr;
    uint32_t appui_addr;
    uint32_t main_control_addr;
    uint32_t sw_backbuf_bmp;
    uint32_t font_latin_bold12;
    uint32_t font_latin_bold19;
    uint32_t font_latin_plain12;

    /* Active scheduler */
    ActiveObj actives[MAX_ACTIVES];
    int       num_actives;

    /* Virtual time (for deterministic headless stepping or real time) */
    bool     use_virtual_time;
    uint64_t virtual_time_us;
    uint64_t pump_now_us;

    /* Audio */
    HostAudioState audio;

    /* Resource directory & save directory */
    char     app_dir[512];
    char     save_dir[512];
    int      trace_hle;
} RuntimeState;

extern RuntimeState g_rt;

void hle_init(const char *app_dir, const char *save_dir);
uint64_t rt_now_us(void);
void rt_pump_actives(Cpu *cpu);
void rt_pump_actives_at(Cpu *cpu, uint64_t now);
void rt_pump_audio_only(Cpu *cpu);
void rt_drain_ready_actives(Cpu *cpu);
void rt_send_key(Cpu *cpu, int scan_code, int key_code, int event_type); /* 1=EEventKey, 2=EEventKeyUp, 3=EEventKeyDown */
void rt_present_bitmap(uint32_t bitmap_guest_addr);
void rt_dump_ppm(const char *path);

/* Module dispatchers (return true if handled) */
bool hle_euser(Cpu *cpu, int ordinal, const char *name);
bool hle_fs(Cpu *cpu, const char *dll, int ordinal, const char *name);
bool hle_gfx(Cpu *cpu, const char *dll, int ordinal, const char *name);
bool hle_audio_net(Cpu *cpu, const char *dll, int ordinal, const char *name);

/* Shared helpers exported by modules */
void hle_euser_reset(void);
void hle_audio_net_reset(void);
void hle_gfx_init(void);
void hle_fs_init(void);
uint32_t hle_rsc_read_des16(int resource_id);
bool hle_rsc_read_u16_str(uint32_t res_id, uint16_t *out, uint32_t cap, uint32_t *out_len);
void hle_active_add(uint32_t cactive_addr);
ActiveObj *hle_active_find_or_add(uint32_t cactive_addr);

#endif /* SNAKES_HLE_H */
