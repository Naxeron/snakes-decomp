#include "hle.h"
#include "symbian.h"
#include "hooks.h"
#include "../audio/audio_hq.h"
#include "../net/lan_comms.h"

/* ================= MEDIACLIENTAUDIOSTREAM (CMdaAudioOutputStream) ================= */
static uint32_t s_audio_vtbl = 0;

static void thunk_audio_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    g_rt.audio.opened = false;
    g_rt.audio.pending_open_cb = false;
    g_rt.audio.pending_buf_cb = false;
    if (cpu->r[1] & 1) guest_free(cpu->r[0]);
}
static void thunk_audio_set_props(Cpu *cpu, void *ctx) {
    (void)ctx;
    /* SetAudioPropertiesL(TInt aSampleRate, TInt aChannels)
       Exact Symbian 6.1 mda/common/audio.h TMdaAudioDataSettings flags:
       8000=0x10, 11025=0x40, 16000=0x100, 22050=0x400, 32000=0x1000, 44100=0x4000, 48000=0x10000 */
    int sr_enum = (int)cpu->r[1];
    int ch_enum = (int)cpu->r[2];
    int rate = 8000;
    if (sr_enum & 0x00000010)      rate = 8000;
    else if (sr_enum & 0x00000040) rate = 11025;
    else if (sr_enum & 0x00000100) rate = 16000;
    else if (sr_enum & 0x00000400) rate = 22050;
    else if (sr_enum & 0x00001000) rate = 32000;
    else if (sr_enum & 0x00004000) rate = 44100;
    else if (sr_enum & 0x00010000) rate = 48000;
    else if (sr_enum >= 8000)      rate = sr_enum;
    g_rt.audio.sample_rate = rate;
    g_rt.audio.channels = (ch_enum & 0x04000000) ? 2 : 1;
    fprintf(stderr, "[AUDIO] SetAudioPropertiesL(sr_flag=0x%X -> rate=%d, ch=%d)\n",
            sr_enum, g_rt.audio.sample_rate, g_rt.audio.channels);
}
static void thunk_audio_open(Cpu *cpu, void *ctx) {
    (void)cpu; (void)ctx;
    g_rt.audio.pending_open_cb = true;
    fprintf(stderr, "[AUDIO] CMdaAudioOutputStream::Open()\n");
}
static void thunk_audio_max_vol(Cpu *cpu, void *ctx) { (void)ctx; cpu->r[0] = 10; }
static void thunk_audio_vol(Cpu *cpu, void *ctx)     { (void)ctx; cpu->r[0] = (uint32_t)g_rt.audio.volume; }
static void thunk_audio_set_vol(Cpu *cpu, void *ctx) {
    (void)ctx;
    int v = (int)cpu->r[1];
    if (v < 0) v = 0;
    if (v > 10) v = 10;
    if (v != g_rt.audio.volume) {
        fprintf(stderr, "[AUDIO] SetVolume(%d/10)\n", v);
    }
    g_rt.audio.volume = v;
}
static void thunk_audio_set_prio(Cpu *cpu, void *ctx){ (void)cpu; (void)ctx; }
static void thunk_audio_write(Cpu *cpu, void *ctx) {
    (void)ctx;
    uint32_t des = cpu->r[1];
    uint32_t len = des_len(des);
    uint32_t data = des_data_addr(des);
    g_rt.audio.total_pcm_bytes += len;
    if (g_rt.audio.on_pcm && len > 0) {
        const int16_t *hq_pcm = NULL;
        int hq_frames = 0;
        if (g_cfg.hq_audio && audio_hq_consume_rendered(&hq_pcm, &hq_frames)) {
            g_rt.audio.on_pcm(hq_pcm, hq_frames * AUDIO_HQ_CH * 2, AUDIO_HQ_RATE, AUDIO_HQ_CH);
        } else {
            const int16_t *src = (const int16_t *)mem_ptr(data);
            int vol = g_rt.audio.volume;
            if (vol >= 10) {
                g_rt.audio.on_pcm(src, (int)len, g_rt.audio.sample_rate, g_rt.audio.channels);
            } else {
                /* Scale signed 16-bit PCM by Symbian volume (0..10) */
                static int16_t scaled[4096];
                int nsamp = (int)(len / 2);
                int pos = 0;
                while (pos < nsamp) {
                    int chunk = nsamp - pos;
                    if (chunk > 4096) chunk = 4096;
                    for (int i = 0; i < chunk; i++) {
                        scaled[i] = (int16_t)(((int32_t)src[pos + i] * vol) / 10);
                    }
                    g_rt.audio.on_pcm(scaled, chunk * 2, g_rt.audio.sample_rate, g_rt.audio.channels);
                    pos += chunk;
                }
            }
        }
    }
    g_rt.audio.pending_buf_des = des;
    g_rt.audio.pending_buf_cb = true;
}
static void thunk_audio_stop(Cpu *cpu, void *ctx) {
    (void)cpu; (void)ctx;
    g_rt.audio.pending_buf_cb = false;
}
static uint32_t s_pos_box = 0;
static void thunk_audio_pos(Cpu *cpu, void *ctx) {
    (void)ctx;
    if (!s_pos_box) s_pos_box = guest_static_alloc(8);
    cpu->r[0] = s_pos_box;
}

static uint32_t get_audio_vtbl(void) {
    if (!s_audio_vtbl) {
        s_audio_vtbl = guest_static_alloc(64);
        mem_w32(s_audio_vtbl + 8,  hle_register_thunk("CMdaAudioOutputStream::~", thunk_audio_dtor, NULL));
        mem_w32(s_audio_vtbl + 12, hle_register_thunk("CMdaAudioOutputStream::SetAudioPropertiesL", thunk_audio_set_props, NULL));
        mem_w32(s_audio_vtbl + 16, hle_register_thunk("CMdaAudioOutputStream::Open", thunk_audio_open, NULL));
        mem_w32(s_audio_vtbl + 20, hle_register_thunk("CMdaAudioOutputStream::MaxVolume", thunk_audio_max_vol, NULL));
        mem_w32(s_audio_vtbl + 24, hle_register_thunk("CMdaAudioOutputStream::Volume", thunk_audio_vol, NULL));
        mem_w32(s_audio_vtbl + 28, hle_register_thunk("CMdaAudioOutputStream::SetVolume", thunk_audio_set_vol, NULL));
        mem_w32(s_audio_vtbl + 32, hle_register_thunk("CMdaAudioOutputStream::SetPriority", thunk_audio_set_prio, NULL));
        mem_w32(s_audio_vtbl + 36, hle_register_thunk("CMdaAudioOutputStream::WriteL", thunk_audio_write, NULL));
        mem_w32(s_audio_vtbl + 40, hle_register_thunk("CMdaAudioOutputStream::Stop", thunk_audio_stop, NULL));
        mem_w32(s_audio_vtbl + 44, hle_register_thunk("CMdaAudioOutputStream::Position", thunk_audio_pos, NULL));
    }
    return s_audio_vtbl;
}

/* Generic dummy CBase object for stubbed network/arena/BT classes */
static uint32_t s_dummy_vtbl = 0;
static void thunk_dummy_dtor(Cpu *cpu, void *ctx) { (void)ctx; if (cpu->r[1] & 1) guest_free(cpu->r[0]); }
static void thunk_dummy_ret0(Cpu *cpu, void *ctx) { (void)ctx; cpu->r[0] = 0; }
static uint32_t make_dummy_obj(uint32_t sz) {
    if (!s_dummy_vtbl) {
        s_dummy_vtbl = guest_static_alloc(128);
        uint32_t r0 = hle_register_thunk("Dummy::ret0", thunk_dummy_ret0, NULL);
        for (uint32_t o = 8; o < 120; o += 4) mem_w32(s_dummy_vtbl + o, r0);
        mem_w32(s_dummy_vtbl + 8, hle_register_thunk("Dummy::~", thunk_dummy_dtor, NULL));
    }
    uint32_t obj = guest_alloc_zero(sz);
    mem_w32(obj, s_dummy_vtbl);
    return obj;
}

static uint32_t s_gc2_vtbl = 0;
static uint32_t s_disc_vtbl = 0;

static void thunk_gc2_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    lan_comms_gc2_destroy();
    if (cpu->r[1] & 1) guest_free(cpu->r[0]);
}

static void thunk_disc_dtor(Cpu *cpu, void *ctx) {
    (void)ctx;
    lan_comms_disc_destroy();
    if (cpu->r[1] & 1) guest_free(cpu->r[0]);
}

static uint32_t make_gc2_obj(void) {
    if (!s_gc2_vtbl) {
        s_gc2_vtbl = guest_static_alloc(64);
        uint32_t r0 = hle_register_thunk("GC2::ret0", thunk_dummy_ret0, NULL);
        for (uint32_t o = 8; o < 60; o += 4) mem_w32(s_gc2_vtbl + o, r0);
        mem_w32(s_gc2_vtbl + 8, hle_register_thunk("GC2::~", thunk_gc2_dtor, NULL));
    }
    uint32_t obj = guest_alloc_zero(64);
    mem_w32(obj, s_gc2_vtbl);
    return obj;
}

static uint32_t make_disc_obj(void) {
    if (!s_disc_vtbl) {
        s_disc_vtbl = guest_static_alloc(64);
        uint32_t r0 = hle_register_thunk("GCXDisc::ret0", thunk_dummy_ret0, NULL);
        for (uint32_t o = 8; o < 60; o += 4) mem_w32(s_disc_vtbl + o, r0);
        mem_w32(s_disc_vtbl + 8, hle_register_thunk("GCXDisc::~", thunk_disc_dtor, NULL));
    }
    uint32_t obj = guest_alloc_zero(64);
    mem_w32(obj, s_disc_vtbl);
    return obj;
}

static void init_sock_addr_buf(uint32_t addr) {
    if (!addr) return;
    mem_w32(addr + 0, ((uint32_t)DES_BUF << 28) | 0u);
    mem_w32(addr + 4, 32u);
    for (uint32_t i = 0; i < 32u; i++) mem_w8(addr + 8u + i, 0u);
}

void hle_audio_net_reset(void) {
    s_audio_vtbl = 0;
    s_dummy_vtbl = 0;
    s_gc2_vtbl   = 0;
    s_disc_vtbl  = 0;
    s_pos_box    = 0;
    lan_comms_reset_guest();
}

bool hle_audio_net(Cpu *cpu, const char *dll, int ord, const char *name) {
    (void)name;
    uint32_t *r = cpu->r;

    if (strcmp(dll, "MEDIACLIENTAUDIOSTREAM") == 0) {
        if (ord == 1) { /* CMdaAudioOutputStream::NewL(MMdaAudioOutputStreamCallback&, CMdaServer*) */
            uint32_t obj = guest_alloc_zero(32);
            mem_w32(obj + 0, get_audio_vtbl());
            g_rt.audio.stream_obj = obj;
            g_rt.audio.callback_obj = r[0];
            r[0] = obj;
            fprintf(stderr, "[AUDIO] CMdaAudioOutputStream::NewL(cb=0x%08X) -> 0x%08X\n", r[0], obj);
            return true;
        }
    }

    if (strcmp(dll, "GAMEUTILS") == 0) {
        if (ord == 16) {
            /* Device check: writes a 4-char code into TBuf<5> at r[0].
               Must NOT have [0]=='N', [2]=='T', [3]=='G' (which is "NOTG" = Not N-Gage!).
               Writing "QD  " (or "OKAY") passes all 3 DRM checks cleanly! */
            des16_copy_cstr(r[0], "QD  ");
            r[0] = 0; /* KErrNone */
            return true;
        }
    }

    if (strcmp(dll, "PLPVARIANT") == 0) {
        if (ord == 6) { /* PlpVariant::GetMachineIdL(TBuf<128>&) */
            des16_copy_cstr(r[0], "123456789012345");
            return true;
        }
    }

    if (strcmp(dll, "SYSAGT") == 0) {
        switch (ord) {
            case 18: /* RSystemAgent::RSystemAgent() */
            case 21: /* TSysAgentEvent::TSysAgentEvent() */
            case 4:  /* NotifyEventCancel */
                return true;
            case 20: /* Connect */
                r[0] = 0;
                return true;
            case 2:  /* GetState(TUid) -> 0 (idle / no active call) */
            case 14: /* TSysAgentEvent::State() */
                r[0] = 0;
                return true;
            case 12: /* TSysAgentEvent::SetRequestStatus(TRequestStatus&) */
                mem_w32(r[0] + 4, r[1]);
                return true;
            case 13: /* TSysAgentEvent::SetUid(TUid) */
                mem_w32(r[0] + 0, r[1]);
                return true;
            case 8: { /* RSystemAgent::NotifyOnEvent(TSysAgentEvent&) -> leave pending */
                uint32_t st = mem_r32(r[1] + 4);
                if (st) mem_w32(st, K_REQUEST_PENDING);
                return true;
            }
        }
    }

    if (strcmp(dll, "GAMECOMMS") == 0) {
        switch (ord) {
            case 27: { /* gc2_NewL(MGameCommsObserver& obs, TUint32 uid) */
                uint32_t obs_va = r[0];
                uint32_t uid    = r[1];
                uint32_t obj    = make_gc2_obj();
                lan_comms_gc2_create(obs_va, uid);
                r[0] = obj;
                return true;
            }
            case 28: { /* gcx_Disc_NewL(MGameCommsDiscoveryObserver& obs, TInt flags) */
                uint32_t obs_va = r[0];
                uint32_t obj    = make_disc_obj();
                lan_comms_disc_create(obs_va);
                r[0] = obj;
                return true;
            }
            case 2:  /* gc2_BluetoothPowerState(self, TBool& out) */
                if (r[1]) mem_w32(r[1], (uint32_t)lan_comms_bt_power_state());
                r[0] = 0;
                return true;
            case 34: /* gc2_SetBluetoothPowerState(self, TBool on) */
                lan_comms_set_bt_power_state((int32_t)r[1]);
                r[0] = 0;
                return true;
            case 3:  /* gcx_Disc_Cancel(disc) */
                lan_comms_disc_cancel();
                r[0] = 0;
                return true;
            case 57: /* gcx_Disc_StartL(disc) */
                lan_comms_disc_start();
                r[0] = 0;
                return true;
            case 6:  /* gc2_ConnectState(self) */
                r[0] = (uint32_t)lan_comms_connect_state();
                return true;
            case 7:  /* gc2_Connect(self) */
                r[0] = (uint32_t)lan_comms_connect();
                return true;
            case 8:  /* gc2_ConnectClient(self, TUint cid) */
                r[0] = (uint32_t)lan_comms_connect_client(r[1]);
                return true;
            case 9:  /* gc2_ConnectionRole(self) */
                r[0] = (uint32_t)lan_comms_connection_role();
                return true;
            case 11: { /* gc2_DeclareRemoteDevice(self, const TDesC8& addr) */
                uint32_t len  = des_len(r[1]);
                uint32_t data = des_data_addr(r[1]);
                r[0] = (uint32_t)lan_comms_declare_remote_device(
                    (const uint8_t *)mem_ptr(data), len);
                return true;
            }
            case 14: /* gc2_Disconnect(self) */
                lan_comms_disconnect();
                r[0] = 0;
                return true;
            case 15: /* gc2_DisconnectClient(self, TUint cid, TBool hard) */
                lan_comms_disconnect_client(r[1], (int32_t)r[2]);
                r[0] = 0;
                return true;
            case 20: { /* gc2_GetLocalDeviceName(self, TDes16& out) */
                char buf[128];
                lan_comms_get_local_device_name(buf, sizeof(buf));
                des16_copy_cstr(r[1], buf);
                r[0] = 0;
                return true;
            }
            case 56: { /* gc2_SetLocalDeviceName(self, const TDesC16& name) */
                char buf[128];
                des16_to_cstr(r[1], buf, sizeof(buf));
                lan_comms_set_local_device_name(buf);
                r[0] = 0;
                return true;
            }
            case 32: { /* gc2_SendData(self, const TDesC8& des) */
                uint32_t len  = des_len(r[1]);
                uint32_t data = des_data_addr(r[1]);
                r[0] = (uint32_t)lan_comms_send_data((const uint8_t *)mem_ptr(data), len);
                return true;
            }
            case 33: { /* gc2_SendDataTo(self, TUint cid, const TDesC8& des) */
                uint32_t cid  = r[1];
                uint32_t len  = des_len(r[2]);
                uint32_t data = des_data_addr(r[2]);
                r[0] = (uint32_t)lan_comms_send_data_to(cid, (const uint8_t *)mem_ptr(data), len);
                return true;
            }
            case 36: /* gc2_SetHostAcceptMode(self, TBool accept) */
                lan_comms_set_host_accept_mode((int32_t)r[1]);
                r[0] = 0;
                return true;
            case 39: { /* gc2_StartClientL(self, TInt flags) */
                int32_t err = lan_comms_start_client();
                if (err != 0) hle_leave(cpu, err);
                r[0] = 0;
                return true;
            }
            case 40: { /* gc2_StartHostL(self, TInt flags) */
                int32_t err = lan_comms_start_host();
                if (err != 0) hle_leave(cpu, err);
                r[0] = 0;
                return true;
            }
            default:
                r[0] = 0;
                return true;
        }
    }

    if (strcmp(dll, "ARENAFOUNDATION") == 0) {
        /* Stubbed offline */
        if (ord == 4 || ord == 5 || ord == 6 || ord == 20 || ord == 21) {
            r[0] = make_dummy_obj(64);
        } else {
            r[0] = (uint32_t)KErrNotSupported;
        }
        return true;
    }

    if (strcmp(dll, "BLUETOOTH") == 0) {
        if (ord == 9 || ord == 13) { /* TBTSockAddr / TRfcommSockAddr ctor */
            init_sock_addr_buf(r[0]);
            return true; /* returns this in r[0] */
        }
        r[0] = 0;
        return true;
    }

    if (strcmp(dll, "ESOCK") == 0) {
        if (ord == 62) { /* RSocketServ::FindProtocol("L2CAP") -> KErrNone */
            r[0] = 0;
            return true;
        }
        if (ord == 87) { /* RSocket::GetOpt(opt, level, TDes8& pckg) -> 0 active BT links */
            if (r[3] && des_maxlen(r[3]) >= 4u) {
                mem_w32(des_data_addr(r[3]), 0u);
                des_set_len(r[3], 4u);
            }
            r[0] = 0;
            return true;
        }
        if (ord == 218) { /* TSockAddr::TSockAddr() */
            init_sock_addr_buf(r[0]);
            return true;
        }
        r[0] = 0;
        return true;
    }

    if (strcmp(dll, "INSOCK") == 0 ||
        strcmp(dll, "BTEXTNOTIFIERS") == 0 ||
        strcmp(dll, "SDPAGENT") == 0 || strcmp(dll, "SDPDATABASE") == 0 ||
        strcmp(dll, "IROBEX") == 0 || strcmp(dll, "INSTENG") == 0 ||
        strcmp(dll, "MSGS") == 0) {
        /* Offline stubs */
        if (strcmp(dll, "MSGS") == 0 && ord == 143) {
            r[0] = make_dummy_obj(64);
            return true;
        }
        r[0] = 0;
        return true;
    }

    return false;
}
