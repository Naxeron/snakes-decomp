/*
 * Cross-Platform Local Wi-Fi / LAN GameComms Transport for Snakes HD
 *
 * Replaces Symbian's Bluetooth L2CAP GAMECOMMS.DLL with a zero-dependency
 * UDP broadcast discovery + framed TCP star transport that plugs 100% natively
 * into Snakes' built-in Multi Player menus, lobby, and 4-player lockstep engine.
 *
 * Works cross-platform across Android, Linux, macOS, and Windows:
 *   - UDP auto-discovery (255.255.255.255 + every active subnet broadcast +
 *     loopback + optional Direct IP unicast probe + TCP fallback entry)
 *   - Framed TCP star topology (TCP_NODELAY, 4-byte frame header, up to 4096 B)
 *   - Exact Symbian GameComms two-phase soft-park & silent reconnect protocol
 *   - Strict FIFO deferred observer dispatch (zero guest re-entrancy hazards)
 */
#ifndef _WIN32
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#endif

#include "lan_comms.h"
#include "../runtime/hle.h"
#include "../runtime/symbian.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__

static char    s_web_player_name[32] = "Snakes";
static char    s_web_direct_ip[64]   = "";
static int     s_web_port            = LAN_COMMS_DEFAULT_PORT;
static char    s_web_dev_name[128]   = "Snakes";
static int32_t s_web_bt_power        = 1;

void lan_comms_set_player_name(const char *name) {
    if (!name || !name[0]) {
        snprintf(s_web_player_name, sizeof(s_web_player_name), "Snakes");
    } else {
        snprintf(s_web_player_name, sizeof(s_web_player_name), "%s", name);
    }
    snprintf(s_web_dev_name, sizeof(s_web_dev_name), "%s", s_web_player_name);
}

const char *lan_comms_get_player_name(void) { return s_web_player_name; }

void lan_comms_set_direct_ip(const char *ip_str) {
    snprintf(s_web_direct_ip, sizeof(s_web_direct_ip), "%s", ip_str ? ip_str : "");
}

const char *lan_comms_get_direct_ip(void) { return s_web_direct_ip; }

void lan_comms_set_port(int port) {
    if (port >= 1024 && port <= 65535) s_web_port = port;
}

int lan_comms_get_port(void) { return s_web_port; }

void lan_comms_get_local_ip(char *out_buf, size_t out_cap) {
    if (out_buf && out_cap > 0) snprintf(out_buf, out_cap, "Web (Offline)");
}

void    lan_comms_reset_guest(void) {}
void    lan_comms_shutdown(void) {}
void    lan_comms_poll(Cpu *cpu) { (void)cpu; }
void    lan_comms_gc2_create(uint32_t obs_va, uint32_t game_uid) { (void)obs_va; (void)game_uid; }
void    lan_comms_gc2_destroy(void) {}
int32_t lan_comms_bt_power_state(void) { return s_web_bt_power; }
void    lan_comms_set_bt_power_state(int32_t on) { s_web_bt_power = on ? 1 : 0; }
int32_t lan_comms_connection_role(void) { return 0; }
int32_t lan_comms_connect_state(void) { return 0; }
int32_t lan_comms_start_host(void) { return KErrNotSupported; }
int32_t lan_comms_start_client(void) { return KErrNotSupported; }
void    lan_comms_set_host_accept_mode(int32_t accept) { (void)accept; }

void lan_comms_get_local_device_name(char *out_buf, size_t out_cap) {
    if (out_buf && out_cap > 0) snprintf(out_buf, out_cap, "%s", s_web_dev_name);
}

void lan_comms_set_local_device_name(const char *name) {
    if (name && name[0]) snprintf(s_web_dev_name, sizeof(s_web_dev_name), "%s", name);
}

int32_t lan_comms_declare_remote_device(const uint8_t *addr_bytes, uint32_t addr_len) {
    (void)addr_bytes; (void)addr_len;
    return KErrNotSupported;
}
int32_t lan_comms_connect(void) { return KErrNotSupported; }
int32_t lan_comms_connect_client(uint32_t conn_id) { (void)conn_id; return KErrNotSupported; }
void    lan_comms_disconnect(void) {}
void    lan_comms_disconnect_client(uint32_t conn_id, int32_t hard) { (void)conn_id; (void)hard; }
int32_t lan_comms_send_data(const uint8_t *data, uint32_t len) { (void)data; (void)len; return KErrNotSupported; }
int32_t lan_comms_send_data_to(uint32_t conn_id, const uint8_t *data, uint32_t len) {
    (void)conn_id; (void)data; (void)len;
    return KErrNotSupported;
}
void    lan_comms_disc_create(uint32_t disc_obs_va) { (void)disc_obs_va; }
void    lan_comms_disc_start(void) {}
void    lan_comms_disc_cancel(void) {}
void    lan_comms_disc_destroy(void) {}

#else

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define SOCK_INVALID INVALID_SOCKET
typedef int socklen_t_compat;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
typedef int sock_t;
#define SOCK_INVALID (-1)
typedef socklen_t socklen_t_compat;
#endif

/* ================= Constants & Wire Protocol ================= */

#define DISC_REQ_MAGIC        "SNKS_DISC_1"
#define DISC_RSP_MAGIC        "SNKS_HOST_1"
#define DISC_MAGIC_LEN        12u

#define DISC_DURATION_US      4000000ull
#define DISC_PROBE_INTERVAL_US 400000ull
#define DISC_DIRECT_FALLBACK_US 650000ull
#define CLIENT_CONNECT_TIMEOUT_US 10000000ull
#define HOST_WAKE_TIMEOUT_US   8000000ull

#define MAX_PENDING_PEERS     8
#define MAX_SLOTS             4   /* indices 1..3 used (0 = host) */
#define MAX_DISC_SEEN         24
#define MAX_EV_QUEUE          96
#define TCP_TX_CAP            32768u
#define TCP_RX_CAP            (4u + LAN_COMMS_MAX_FRAME)

#define KERR_TIMED_OUT        (-33)
#define KERR_DISCONNECTED     (-36)

enum {
    FRAME_HELLO      = 1,
    FRAME_ACCEPT     = 2,
    FRAME_PARK       = 3,
    FRAME_HARD_CLOSE = 4,
    FRAME_DATA       = 5
};

typedef enum PeerState {
    PEER_FREE = 0,
    PEER_DECLARED,
    PEER_CONNECTED,
    PEER_PARKED,
    PEER_PARKED_READY,
    PEER_PARKED_GONE
} PeerState;

typedef struct TcpStream {
    sock_t   fd;
    uint32_t peer_ip_be;
    uint8_t  rx_buf[TCP_RX_CAP];
    uint32_t rx_len;
    uint8_t  tx_buf[TCP_TX_CAP];
    uint32_t tx_len;
} TcpStream;

typedef struct PendingPeer {
    bool      in_use;
    bool      has_hello;
    uint64_t  accepted_us;
    uint32_t  client_uid;
    uint8_t   addr12[12];
    char      name[128];
    TcpStream stream;
} PendingPeer;

typedef struct HostPeer {
    bool      in_use;
    PeerState state;
    bool      wake_requested;
    uint64_t  wake_deadline_us;
    uint32_t  client_uid;
    uint8_t   addr12[12];
    char      name[128];
    TcpStream stream;
} HostPeer;

typedef enum EvType {
    EV_FOUND_DEVICE = 1,
    EV_ON_CLIENT_REQUEST,
    EV_ON_DECLARED,
    EV_ON_CLIENT_CONNECTED,
    EV_ON_DISCONNECT,
    EV_ON_RECEIVE_DATA
} EvType;

typedef struct QueuedEv {
    EvType   type;
    uint32_t gen;
    uint32_t conn_id;
    int32_t  err;
    uint8_t  addr12[12];
    uint32_t addr_len;
    char     name[128];
    uint32_t data_len;
    uint8_t  data[LAN_COMMS_MAX_FRAME];
} QueuedEv;

typedef struct DiscSeen {
    uint32_t ip_be;
    uint16_t port;
    uint32_t host_uid;
} DiscSeen;

/* ================= Static Module State ================= */

static bool     s_sock_inited = false;
static char     s_cfg_player_name[32] = "Snakes";
static char     s_cfg_direct_ip[64]   = "";
static int      s_cfg_port            = LAN_COMMS_DEFAULT_PORT;

/* GC2 session state */
static bool     s_gc2_alive        = false;
static uint32_t s_gc2_gen          = 1;
static uint32_t s_gc2_obs_va       = 0;
static uint32_t s_gc2_game_uid     = 0;
static int32_t  s_bt_power         = 1;    /* Always ON — no Bluetooth nag */
static int32_t  s_role             = 0;    /* 0=none, 1=client, 2=host */
static int32_t  s_connect_state    = 0;    /* 0=disc, 1=connecting, 2=connected */
static char     s_local_dev_name[128] = "Snakes";

/* Host sockets & peers */
static sock_t      s_host_tcp_fd     = SOCK_INVALID;
static sock_t      s_host_udp_fd     = SOCK_INVALID;
static uint16_t    s_host_tcp_port   = LAN_COMMS_DEFAULT_PORT;
static uint32_t    s_host_uid        = 0;
static bool        s_host_advertising = false;
static PendingPeer s_pending[MAX_PENDING_PEERS];
static HostPeer    s_peers[MAX_SLOTS];

/* Client socket & connection state */
static TcpStream s_client_stream;
static bool      s_client_tcp_ready        = false;
static bool      s_client_was_parked       = false;
static uint32_t  s_client_uid              = 0;
static uint32_t  s_client_target_ip_be     = 0;
static uint16_t  s_client_target_port      = LAN_COMMS_DEFAULT_PORT;
static uint64_t  s_client_connect_deadline = 0;

/* Discovery state */
static bool     s_disc_alive           = false;
static bool     s_disc_active          = false;
static uint32_t s_disc_gen             = 1;
static uint32_t s_disc_obs_va          = 0;
static sock_t   s_disc_udp_fd          = SOCK_INVALID;
static uint64_t s_disc_start_us        = 0;
static uint64_t s_disc_end_us          = 0;
static uint64_t s_disc_next_probe_us   = 0;
static bool     s_disc_direct_emitted  = false;
static DiscSeen s_disc_seen[MAX_DISC_SEEN];
static int      s_disc_seen_cnt        = 0;

/* FIFO callback queue */
static QueuedEv s_ev_q[MAX_EV_QUEUE];
static int      s_ev_head = 0;
static int      s_ev_tail = 0;
static int      s_ev_cnt  = 0;

/* Guest scratch allocations (reset on hle_init) */
static uint32_t s_scratch_dev_info = 0;
static uint32_t s_scratch_rx_des   = 0;
static uint32_t s_scratch_rx_buf   = 0;

/* ================= Platform Socket Helpers ================= */

static void net_init_once(void) {
    if (s_sock_inited) return;
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[LAN] WSAStartup failed\n");
    }
#endif
    s_client_stream.fd = SOCK_INVALID;
    for (int i = 0; i < MAX_PENDING_PEERS; i++) s_pending[i].stream.fd = SOCK_INVALID;
    for (int i = 0; i < MAX_SLOTS; i++)         s_peers[i].stream.fd   = SOCK_INVALID;
    s_sock_inited = true;
}

static void sock_close(sock_t *fd) {
    if (*fd == SOCK_INVALID) return;
#ifdef _WIN32
    closesocket(*fd);
#else
    close(*fd);
#endif
    *fd = SOCK_INVALID;
}

static bool sock_set_nonblock(sock_t fd) {
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(fd, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

static void sock_configure_tcp(sock_t fd) {
    int one = 1;
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
#ifdef TCP_QUICKACK
    (void)setsockopt(fd, IPPROTO_TCP, TCP_QUICKACK, (const char *)&one, sizeof(one));
#endif
#if defined(IP_TOS) && defined(IPTOS_LOWDELAY)
    int tos = IPTOS_LOWDELAY;
    (void)setsockopt(fd, IPPROTO_IP, IP_TOS, (const char *)&tos, sizeof(tos));
#endif
#ifdef SO_NOSIGPIPE
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, (const char *)&one, sizeof(one));
#endif
}

static bool sock_would_block(void) {
#ifdef _WIN32
    int e = WSAGetLastError();
    return (e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY);
#else
    return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR);
#endif
}

static int sock_send_raw(sock_t fd, const uint8_t *buf, uint32_t len) {
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif
    return (int)send(fd, (const char *)buf, (int)len, flags);
}

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static void wr_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)((v >> 8) & 0xFFu);
    p[1] = (uint8_t)(v & 0xFFu);
}

static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8)  & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static uint32_t make_unique_client_uid(void) {
    static uint32_t s_counter = 0x13579BDFu;
    s_counter += 0x9E3779B9u;
    uint64_t t = rt_now_us();
    uint32_t uid = (uint32_t)(t ^ (t >> 17) ^ ((uint64_t)s_counter * 0x45D9F3Bu));
#ifndef _WIN32
    uid ^= (uint32_t)getpid() * 0x01000193u;
#else
    uid ^= (uint32_t)GetCurrentProcessId() * 0x01000193u;
#endif
    if (uid == 0u) uid = 0x534E4B31u;
    return uid;
}

static bool parse_ipv4_and_port(const char *str, uint32_t *out_ip_be, uint16_t *out_port) {
    if (!str || !str[0]) return false;
    while (*str && isspace((unsigned char)*str)) str++;
    if (!*str) return false;

    char host[64];
    int port = s_cfg_port;
    const char *colon = strchr(str, ':');
    if (colon) {
        size_t hlen = (size_t)(colon - str);
        if (hlen == 0 || hlen >= sizeof(host)) return false;
        memcpy(host, str, hlen);
        host[hlen] = '\0';
        int p = atoi(colon + 1);
        if (p >= 1024 && p <= 65535) port = p;
    } else {
        size_t hlen = strlen(str);
        while (hlen > 0 && isspace((unsigned char)str[hlen - 1])) hlen--;
        if (hlen == 0 || hlen >= sizeof(host)) return false;
        memcpy(host, str, hlen);
        host[hlen] = '\0';
    }

    struct in_addr ina;
    if (inet_pton(AF_INET, host, &ina) != 1) return false;
    *out_ip_be = ina.s_addr;
    *out_port  = (uint16_t)port;
    return true;
}

/* ================= TCP Stream Framing ================= */

static void tcp_stream_reset(TcpStream *s) {
    sock_close(&s->fd);
    s->peer_ip_be = 0;
    s->rx_len = 0;
    s->tx_len = 0;
}

static bool tcp_stream_flush(TcpStream *s) {
    if (s->fd == SOCK_INVALID) return false;
    while (s->tx_len > 0) {
        int n = sock_send_raw(s->fd, s->tx_buf, s->tx_len);
        if (n > 0) {
            uint32_t un = (uint32_t)n;
            if (un < s->tx_len) {
                memmove(s->tx_buf, s->tx_buf + un, s->tx_len - un);
            }
            s->tx_len -= un;
        } else if (n < 0 && sock_would_block()) {
            return true;
        } else {
            return false;
        }
    }
    return true;
}

static bool tcp_stream_send_frame(TcpStream *s, uint8_t type, uint8_t flags,
                                  const uint8_t *payload, uint16_t len) {
    if (s->fd == SOCK_INVALID) return false;
    if (len > LAN_COMMS_MAX_FRAME) return false;
    uint32_t need = 4u + (uint32_t)len;
    if (s->tx_len + need > TCP_TX_CAP) {
        if (!tcp_stream_flush(s) || s->tx_len + need > TCP_TX_CAP) {
            fprintf(stderr, "[LAN] TX buffer overflow (%u + %u > %u)\n", s->tx_len, need, TCP_TX_CAP);
            return false;
        }
    }
    uint8_t *dst = s->tx_buf + s->tx_len;
    dst[0] = type;
    dst[1] = flags;
    wr_be16(dst + 2, len);
    if (len > 0 && payload) {
        memcpy(dst + 4, payload, len);
    }
    s->tx_len += need;
    return tcp_stream_flush(s);
}

/* Returns: 1 = frame extracted, 0 = need more bytes, -1 = closed / protocol error */
static int tcp_stream_poll_frame(TcpStream *s, uint8_t *out_type, uint8_t *out_flags,
                                 uint8_t *out_payload, uint16_t *out_len) {
    if (s->fd == SOCK_INVALID) return -1;

    /* Read more bytes from socket if we don't already have a full frame buffered */
    bool have_frame = false;
    if (s->rx_len >= 4u) {
        uint16_t flen = rd_be16(s->rx_buf + 2);
        if (flen > LAN_COMMS_MAX_FRAME) return -1;
        if (s->rx_len >= 4u + (uint32_t)flen) have_frame = true;
    }

    if (!have_frame && s->rx_len < TCP_RX_CAP) {
        int n = (int)recv(s->fd, (char *)(s->rx_buf + s->rx_len),
                          (int)(TCP_RX_CAP - s->rx_len), 0);
        if (n > 0) {
            s->rx_len += (uint32_t)n;
#ifdef TCP_QUICKACK
            int one = 1;
            (void)setsockopt(s->fd, IPPROTO_TCP, TCP_QUICKACK, (const char *)&one, sizeof(one));
#endif
        } else if (n == 0) {
            /* Peer closed connection cleanly */
            if (s->rx_len < 4u) return -1;
        } else {
            if (!sock_would_block()) return -1;
        }
    }

    if (s->rx_len >= 4u) {
        uint16_t flen = rd_be16(s->rx_buf + 2);
        if (flen > LAN_COMMS_MAX_FRAME) return -1;
        if (s->rx_len >= 4u + (uint32_t)flen) {
            *out_type  = s->rx_buf[0];
            *out_flags = s->rx_buf[1];
            *out_len   = flen;
            if (flen > 0 && out_payload) {
                memcpy(out_payload, s->rx_buf + 4, flen);
            }
            uint32_t consumed = 4u + (uint32_t)flen;
            if (s->rx_len > consumed) {
                memmove(s->rx_buf, s->rx_buf + consumed, s->rx_len - consumed);
            }
            s->rx_len -= consumed;
            return 1;
        }
    }
    return 0;
}

/* ================= Event Queue ================= */

static QueuedEv *ev_push_alloc(EvType type, uint32_t gen) {
    if (s_ev_cnt >= MAX_EV_QUEUE) {
        fprintf(stderr, "[LAN] Event queue full — dropping event %d\n", (int)type);
        return NULL;
    }
    QueuedEv *ev = &s_ev_q[s_ev_tail];
    memset(ev, 0, sizeof(*ev));
    ev->type = type;
    ev->gen  = gen;
    s_ev_tail = (s_ev_tail + 1) % MAX_EV_QUEUE;
    s_ev_cnt++;
    return ev;
}

static void queue_found_device(const uint8_t addr12[12], const char *name, int32_t err) {
    QueuedEv *ev = ev_push_alloc(EV_FOUND_DEVICE, s_disc_gen);
    if (!ev) return;
    ev->err = err;
    if (addr12) {
        memcpy(ev->addr12, addr12, 12);
        ev->addr_len = 12;
    }
    if (name) {
        snprintf(ev->name, sizeof(ev->name), "%s", name);
    }
}

static void queue_client_request(const uint8_t addr12[12], const char *name) {
    QueuedEv *ev = ev_push_alloc(EV_ON_CLIENT_REQUEST, s_gc2_gen);
    if (!ev) return;
    memcpy(ev->addr12, addr12, 12);
    ev->addr_len = 12;
    snprintf(ev->name, sizeof(ev->name), "%s", name ? name : "Player");
}

static void queue_declared(uint32_t conn_id, const uint8_t addr12[12], uint32_t addr_len,
                           const char *name, int32_t err) {
    QueuedEv *ev = ev_push_alloc(EV_ON_DECLARED, s_gc2_gen);
    if (!ev) return;
    ev->conn_id = conn_id;
    ev->err = err;
    if (addr12 && addr_len > 0) {
        uint32_t n = addr_len > 12u ? 12u : addr_len;
        memcpy(ev->addr12, addr12, n);
        ev->addr_len = n;
    }
    if (name) {
        snprintf(ev->name, sizeof(ev->name), "%s", name);
    }
}

static void queue_client_connected(uint32_t conn_id, int32_t err) {
    QueuedEv *ev = ev_push_alloc(EV_ON_CLIENT_CONNECTED, s_gc2_gen);
    if (!ev) return;
    ev->conn_id = conn_id;
    ev->err = err;
}

static void queue_disconnect(uint32_t conn_id, int32_t err) {
    QueuedEv *ev = ev_push_alloc(EV_ON_DISCONNECT, s_gc2_gen);
    if (!ev) return;
    ev->conn_id = conn_id;
    ev->err = err;
}

static void queue_receive_data(uint32_t conn_id, const uint8_t *data, uint16_t len) {
    QueuedEv *ev = ev_push_alloc(EV_ON_RECEIVE_DATA, s_gc2_gen);
    if (!ev) return;
    ev->conn_id  = conn_id;
    ev->data_len = len;
    if (len > 0 && data) {
        memcpy(ev->data, data, len);
    }
}

/* ================= Guest Scratch Writers ================= */

static void ensure_guest_scratch(void) {
    if (!s_scratch_dev_info) s_scratch_dev_info = guest_static_alloc(0x240);
    if (!s_scratch_rx_des)   s_scratch_rx_des   = guest_static_alloc(16);
    if (!s_scratch_rx_buf)   s_scratch_rx_buf   = guest_static_alloc(LAN_COMMS_MAX_FRAME + 16);
}

static void write_guest_dev_info(uint32_t va, const uint8_t *addr, uint32_t addr_len, const char *name) {
    /* +0x00: TBTSockAddr = TBuf8<32> (DES_BUF = 3, maxlen = 32) */
    uint32_t alen = (addr && addr_len > 0) ? (addr_len > 32u ? 32u : addr_len) : 0u;
    mem_w32(va + 0x00u, ((uint32_t)DES_BUF << 28) | alen);
    mem_w32(va + 0x04u, 32u);
    for (uint32_t i = 0; i < 32u; i++) {
        mem_w8(va + 0x08u + i, (i < alen) ? addr[i] : 0u);
    }

    /* +0x28: TName = TBuf16<256> (DES_BUF = 3, maxlen = 256) */
    uint32_t nlen = 0;
    if (name) {
        while (name[nlen] && nlen < 255u) {
            uint8_t ch = (uint8_t)name[nlen];
            mem_w16(va + 0x30u + nlen * 2u, (uint16_t)ch);
            nlen++;
        }
    }
    mem_w16(va + 0x30u + nlen * 2u, 0u);
    mem_w32(va + 0x28u, ((uint32_t)DES_BUF << 28) | nlen);
    mem_w32(va + 0x2Cu, 256u);
}

/* ================= Public Config & Local IP ================= */

static void sanitize_name(const char *in, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return;
    size_t j = 0;
    if (in) {
        for (size_t i = 0; in[i] && j + 1 < out_cap; i++) {
            unsigned char c = (unsigned char)in[i];
            if (c >= 32 && c < 127) {
                out[j++] = (char)c;
            }
        }
    }
    while (j > 0 && out[j - 1] == ' ') j--;
    out[j] = '\0';
    if (j == 0) {
        snprintf(out, out_cap, "Snakes");
    }
}

void lan_comms_set_player_name(const char *name) {
    sanitize_name(name, s_cfg_player_name, sizeof(s_cfg_player_name));
    if (strncmp(s_local_dev_name, "6R45", 4) == 0 && s_role == 2 && s_host_advertising) {
        snprintf(s_local_dev_name, sizeof(s_local_dev_name), "6R45%s", s_cfg_player_name);
    } else {
        snprintf(s_local_dev_name, sizeof(s_local_dev_name), "%s", s_cfg_player_name);
    }
}

const char *lan_comms_get_player_name(void) {
    return s_cfg_player_name;
}

void lan_comms_set_direct_ip(const char *ip_str) {
    if (!ip_str) {
        s_cfg_direct_ip[0] = '\0';
        return;
    }
    while (*ip_str && isspace((unsigned char)*ip_str)) ip_str++;
    snprintf(s_cfg_direct_ip, sizeof(s_cfg_direct_ip), "%s", ip_str);
    size_t n = strlen(s_cfg_direct_ip);
    while (n > 0 && isspace((unsigned char)s_cfg_direct_ip[n - 1])) {
        s_cfg_direct_ip[--n] = '\0';
    }
}

const char *lan_comms_get_direct_ip(void) {
    return s_cfg_direct_ip;
}

void lan_comms_set_port(int port) {
    if (port >= 1024 && port <= 65535) {
        s_cfg_port = port;
    }
}

int lan_comms_get_port(void) {
    return s_cfg_port;
}

static int ipv4_lan_rank(uint32_t ip_host_order) {
    uint8_t a = (uint8_t)((ip_host_order >> 24) & 0xFFu);
    uint8_t b = (uint8_t)((ip_host_order >> 16) & 0xFFu);
    if (a == 127) return 0;                   /* loopback */
    if (a == 169 && b == 254) return 1;       /* link-local */
    if (a == 192 && b == 168) return 5;       /* home Wi-Fi / hotspot */
    if (a == 10)              return 4;       /* private 10/8 */
    if (a == 172 && b >= 16 && b <= 31) return 3; /* private 172.16/12 */
    return 2;                                 /* other routable */
}

void lan_comms_get_local_ip(char *out_buf, size_t out_cap) {
    if (!out_buf || out_cap == 0) return;
    net_init_once();

    uint32_t best_ip_be = 0;
    int best_rank = -1;

#ifdef _WIN32
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s != SOCK_INVALID) {
        INTERFACE_INFO ifaces[32];
        DWORD bytes_ret = 0;
        if (WSAIoctl(s, SIO_GET_INTERFACE_LIST, NULL, 0,
                     ifaces, sizeof(ifaces), &bytes_ret, NULL, NULL) == 0) {
            int cnt = (int)(bytes_ret / sizeof(INTERFACE_INFO));
            for (int i = 0; i < cnt; i++) {
                if (!(ifaces[i].iiFlags & IFF_UP)) continue;
                if (ifaces[i].iiAddress.Address.sa_family != AF_INET) continue;
                uint32_t ip_be = ifaces[i].iiAddress.AddressIn.sin_addr.s_addr;
                int rk = ipv4_lan_rank(ntohl(ip_be));
                if (rk > best_rank) {
                    best_rank = rk;
                    best_ip_be = ip_be;
                }
            }
        }
        sock_close(&s);
    }
#else
    struct ifaddrs *iflist = NULL;
    if (getifaddrs(&iflist) == 0 && iflist) {
        for (struct ifaddrs *ifa = iflist; ifa; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if (!(ifa->ifa_flags & IFF_UP)) continue;
            const struct sockaddr_in *sin = (const struct sockaddr_in *)ifa->ifa_addr;
            uint32_t ip_be = sin->sin_addr.s_addr;
            int rk = ipv4_lan_rank(ntohl(ip_be));
            if (rk > best_rank) {
                best_rank = rk;
                best_ip_be = ip_be;
            }
        }
        freeifaddrs(iflist);
    }
#endif

    if (best_rank > 0 && best_ip_be != 0) {
        struct in_addr ina;
        ina.s_addr = best_ip_be;
        char tmp[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &ina, tmp, sizeof(tmp))) {
            snprintf(out_buf, out_cap, "%s", tmp);
            return;
        }
    }
    snprintf(out_buf, out_cap, "127.0.0.1");
}

/* ================= Host Socket Cleanup ================= */

static void close_host_sockets(void) {
    sock_close(&s_host_tcp_fd);
    sock_close(&s_host_udp_fd);
    s_host_advertising = false;
    for (int i = 0; i < MAX_PENDING_PEERS; i++) {
        tcp_stream_reset(&s_pending[i].stream);
        s_pending[i].in_use = false;
        s_pending[i].has_hello = false;
    }
    for (int i = 0; i < MAX_SLOTS; i++) {
        tcp_stream_reset(&s_peers[i].stream);
        s_peers[i].in_use = false;
        s_peers[i].state = PEER_FREE;
        s_peers[i].wake_requested = false;
    }
}

static void close_client_socket(void) {
    tcp_stream_reset(&s_client_stream);
    s_client_tcp_ready = false;
    s_connect_state = 0;
}

static void close_disc_socket(void) {
    sock_close(&s_disc_udp_fd);
    s_disc_active = false;
    s_disc_seen_cnt = 0;
    s_disc_direct_emitted = false;
}

/* ================= Lifecycle ================= */

void lan_comms_reset_guest(void) {
    lan_comms_shutdown();
    s_scratch_dev_info = 0;
    s_scratch_rx_des   = 0;
    s_scratch_rx_buf   = 0;
}

void lan_comms_shutdown(void) {
    net_init_once();
    close_disc_socket();
    close_host_sockets();
    close_client_socket();
    s_gc2_alive = false;
    s_disc_alive = false;
    s_gc2_obs_va = 0;
    s_disc_obs_va = 0;
    s_role = 0;
    s_connect_state = 0;
    s_client_was_parked = false;
    s_ev_head = s_ev_tail = s_ev_cnt = 0;
    s_gc2_gen++;
    s_disc_gen++;
}

/* ================= Discovery Backend ================= */

static void send_udp_probe_to(sock_t fd, uint32_t ip_be, uint16_t port) {
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = ip_be;
    dst.sin_port = htons(port);
    (void)sendto(fd, DISC_REQ_MAGIC, (int)DISC_MAGIC_LEN, 0,
                 (const struct sockaddr *)&dst, (socklen_t_compat)sizeof(dst));
}

static void disc_send_probes(void) {
    if (s_disc_udp_fd == SOCK_INVALID) return;
    uint16_t port = (uint16_t)s_cfg_port;

    /* 1. Limited broadcast 255.255.255.255 */
    send_udp_probe_to(s_disc_udp_fd, htonl(INADDR_BROADCAST), port);

    /* 2. Directed subnet broadcast on every active IPv4 interface */
#ifdef _WIN32
    INTERFACE_INFO ifaces[32];
    DWORD bytes_ret = 0;
    if (WSAIoctl(s_disc_udp_fd, SIO_GET_INTERFACE_LIST, NULL, 0,
                 ifaces, sizeof(ifaces), &bytes_ret, NULL, NULL) == 0) {
        int cnt = (int)(bytes_ret / sizeof(INTERFACE_INFO));
        for (int i = 0; i < cnt; i++) {
            if (!(ifaces[i].iiFlags & IFF_UP)) continue;
            if (ifaces[i].iiFlags & IFF_LOOPBACK) continue;
            if (ifaces[i].iiAddress.Address.sa_family != AF_INET) continue;
            uint32_t ip   = ifaces[i].iiAddress.AddressIn.sin_addr.s_addr;
            uint32_t mask = ifaces[i].iiNetmask.AddressIn.sin_addr.s_addr;
            uint32_t bcast = ip | (~mask);
            if (bcast != 0 && bcast != htonl(INADDR_BROADCAST)) {
                send_udp_probe_to(s_disc_udp_fd, bcast, port);
            }
        }
    }
#else
    struct ifaddrs *iflist = NULL;
    if (getifaddrs(&iflist) == 0 && iflist) {
        for (struct ifaddrs *ifa = iflist; ifa; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if (!(ifa->ifa_flags & IFF_UP)) continue;
            if (ifa->ifa_flags & IFF_LOOPBACK) continue;
            if ((ifa->ifa_flags & IFF_BROADCAST) && ifa->ifa_broadaddr &&
                ifa->ifa_broadaddr->sa_family == AF_INET) {
                const struct sockaddr_in *bsin = (const struct sockaddr_in *)ifa->ifa_broadaddr;
                uint32_t bcast = bsin->sin_addr.s_addr;
                if (bcast != 0 && bcast != htonl(INADDR_BROADCAST)) {
                    send_udp_probe_to(s_disc_udp_fd, bcast, port);
                }
            }
        }
        freeifaddrs(iflist);
    }
#endif

    /* 3. Local loopback (enables two local instances / desktop testing) */
    send_udp_probe_to(s_disc_udp_fd, htonl(INADDR_LOOPBACK), port);

    /* 4. Configured Direct IP unicast probe */
    uint32_t dip_be = 0;
    uint16_t dport  = port;
    if (parse_ipv4_and_port(s_cfg_direct_ip, &dip_be, &dport)) {
        send_udp_probe_to(s_disc_udp_fd, dip_be, dport);
    }
}

static bool disc_already_seen(uint32_t ip_be, uint16_t port, uint32_t host_uid) {
    for (int i = 0; i < s_disc_seen_cnt; i++) {
        if (host_uid != 0u && s_disc_seen[i].host_uid == host_uid) return true;
        if (s_disc_seen[i].ip_be == ip_be && s_disc_seen[i].port == port) return true;
    }
    return false;
}

static void disc_mark_seen(uint32_t ip_be, uint16_t port, uint32_t host_uid) {
    if (s_disc_seen_cnt < MAX_DISC_SEEN) {
        s_disc_seen[s_disc_seen_cnt].ip_be    = ip_be;
        s_disc_seen[s_disc_seen_cnt].port     = port;
        s_disc_seen[s_disc_seen_cnt].host_uid = host_uid;
        s_disc_seen_cnt++;
    }
}

static void disc_emit_host(uint32_t ip_be, uint16_t port, uint32_t host_uid, const char *name) {
    if (disc_already_seen(ip_be, port, host_uid)) return;
    disc_mark_seen(ip_be, port, host_uid);

    uint8_t addr12[12];
    memset(addr12, 0, sizeof(addr12));
    memcpy(addr12 + 0, &ip_be, 4);
    wr_be16(addr12 + 4, port);
    addr12[6] = 'S';
    addr12[7] = 'K';

    struct in_addr ina;
    ina.s_addr = ip_be;
    char ip_str[INET_ADDRSTRLEN] = "0.0.0.0";
    (void)inet_ntop(AF_INET, &ina, ip_str, sizeof(ip_str));
    fprintf(stderr, "[LAN] Discovered host '%s' at %s:%u\n", name, ip_str, (unsigned)port);
    queue_found_device(addr12, name, 0);
}

void lan_comms_disc_create(uint32_t disc_obs_va) {
    net_init_once();
    close_disc_socket();
    s_disc_gen++;
    s_disc_alive  = true;
    s_disc_active = false;
    s_disc_obs_va = disc_obs_va;
}

void lan_comms_disc_start(void) {
    net_init_once();
    close_disc_socket();

    s_disc_udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (s_disc_udp_fd == SOCK_INVALID) {
        fprintf(stderr, "[LAN] Discovery socket() failed\n");
        queue_found_device(NULL, "", KErrEof);
        return;
    }

    int one = 1;
    (void)setsockopt(s_disc_udp_fd, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one));
    sock_set_nonblock(s_disc_udp_fd);

    struct sockaddr_in loc;
    memset(&loc, 0, sizeof(loc));
    loc.sin_family = AF_INET;
    loc.sin_addr.s_addr = htonl(INADDR_ANY);
    loc.sin_port = 0; /* ephemeral port — zero conflict with local Host! */
    if (bind(s_disc_udp_fd, (const struct sockaddr *)&loc, (socklen_t_compat)sizeof(loc)) != 0) {
        fprintf(stderr, "[LAN] Discovery bind() failed\n");
        close_disc_socket();
        queue_found_device(NULL, "", KErrEof);
        return;
    }

    uint64_t now = rt_now_us();
    s_disc_active         = true;
    s_disc_start_us       = now;
    s_disc_end_us         = now + DISC_DURATION_US;
    s_disc_next_probe_us  = now + DISC_PROBE_INTERVAL_US;
    s_disc_seen_cnt       = 0;
    s_disc_direct_emitted = false;

    fprintf(stderr, "[LAN] Discovery started (UDP port %d, direct='%s')\n",
            s_cfg_port, s_cfg_direct_ip);
    disc_send_probes();
}

void lan_comms_disc_cancel(void) {
    if (s_disc_active) {
        fprintf(stderr, "[LAN] Discovery cancelled\n");
    }
    close_disc_socket();
    s_disc_gen++;
}

void lan_comms_disc_destroy(void) {
    close_disc_socket();
    s_disc_alive  = false;
    s_disc_obs_va = 0;
    s_disc_gen++;
}

/* ================= GC2 Lifecycle & Control ================= */

void lan_comms_gc2_create(uint32_t obs_va, uint32_t game_uid) {
    net_init_once();
    close_host_sockets();
    close_client_socket();
    s_gc2_gen++;
    s_gc2_alive        = true;
    s_gc2_obs_va       = obs_va;
    s_gc2_game_uid     = game_uid;
    s_role             = 0;
    s_connect_state    = 0;
    s_client_was_parked = false;
    snprintf(s_local_dev_name, sizeof(s_local_dev_name), "%s", s_cfg_player_name);
    fprintf(stderr, "[LAN] GC2 created (obs=0x%08X uid=0x%08X name='%s')\n",
            obs_va, game_uid, s_local_dev_name);
}

void lan_comms_gc2_destroy(void) {
    close_host_sockets();
    close_client_socket();
    s_gc2_alive        = false;
    s_gc2_obs_va       = 0;
    s_role             = 0;
    s_connect_state    = 0;
    s_client_was_parked = false;
    s_gc2_gen++;
    fprintf(stderr, "[LAN] GC2 destroyed\n");
}

int32_t lan_comms_bt_power_state(void) {
    return s_bt_power;
}

void lan_comms_set_bt_power_state(int32_t on) {
    s_bt_power = on ? 1 : 0;
}

int32_t lan_comms_connection_role(void) {
    return s_role;
}

int32_t lan_comms_connect_state(void) {
    return s_connect_state;
}

void lan_comms_get_local_device_name(char *out_buf, size_t out_cap) {
    if (!out_buf || out_cap == 0) return;
    snprintf(out_buf, out_cap, "%s", s_local_dev_name[0] ? s_local_dev_name : s_cfg_player_name);
}

void lan_comms_set_local_device_name(const char *name) {
    if (!name || !name[0]) return;
    snprintf(s_local_dev_name, sizeof(s_local_dev_name), "%s", name);
    if (s_role == 2) {
        if (strncmp(s_local_dev_name, "6R45", 4) == 0) {
            s_host_advertising = true;
        } else {
            /* mp_bt_restore_saved_name strips "6R45" right as match launches */
            s_host_advertising = false;
        }
    }
    fprintf(stderr, "[LAN] SetLocalDeviceName('%s') advertising=%d\n",
            s_local_dev_name, s_host_advertising ? 1 : 0);
}

int32_t lan_comms_start_host(void) {
    net_init_once();
    close_host_sockets();
    close_client_socket();

    /* 1. Bind TCP listener (tries base port, then up to +7 if running multiple local hosts) */
    s_host_tcp_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (s_host_tcp_fd == SOCK_INVALID) {
        fprintf(stderr, "[LAN] Host TCP socket() failed\n");
        return KErrGeneral;
    }
    int one = 1;
    (void)setsockopt(s_host_tcp_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));
    sock_set_nonblock(s_host_tcp_fd);

    bool tcp_bound = false;
    uint16_t chosen_port = (uint16_t)s_cfg_port;
    for (int off = 0; off < 8; off++) {
        uint16_t try_port = (uint16_t)(s_cfg_port + off);
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(try_port);
        if (bind(s_host_tcp_fd, (const struct sockaddr *)&addr, (socklen_t_compat)sizeof(addr)) == 0) {
            chosen_port = try_port;
            tcp_bound = true;
            break;
        }
    }
    if (!tcp_bound || listen(s_host_tcp_fd, 8) != 0) {
        fprintf(stderr, "[LAN] Host TCP bind/listen failed on port %d\n", s_cfg_port);
        close_host_sockets();
        return KErrInUse;
    }
    s_host_tcp_port = chosen_port;

    /* 2. Bind UDP discovery responder on s_cfg_port (non-fatal if another local host owns it) */
    s_host_udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (s_host_udp_fd != SOCK_INVALID) {
        (void)setsockopt(s_host_udp_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));
#ifdef SO_REUSEPORT
        (void)setsockopt(s_host_udp_fd, SOL_SOCKET, SO_REUSEPORT, (const char *)&one, sizeof(one));
#endif
        (void)setsockopt(s_host_udp_fd, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one));
        sock_set_nonblock(s_host_udp_fd);

        struct sockaddr_in uaddr;
        memset(&uaddr, 0, sizeof(uaddr));
        uaddr.sin_family = AF_INET;
        uaddr.sin_addr.s_addr = htonl(INADDR_ANY);
        uaddr.sin_port = htons((uint16_t)s_cfg_port);
        if (bind(s_host_udp_fd, (const struct sockaddr *)&uaddr, (socklen_t_compat)sizeof(uaddr)) != 0) {
            fprintf(stderr, "[LAN] Host UDP bind(%d) failed (Direct IP still works)\n", s_cfg_port);
            sock_close(&s_host_udp_fd);
        }
    }

    s_role = 2;
    s_connect_state = 2;
    s_host_uid = make_unique_client_uid();
    s_host_advertising = true;

    char lip[64];
    lan_comms_get_local_ip(lip, sizeof(lip));
    fprintf(stderr, "[LAN] Hosting started on %s:%u (UDP disc %d)\n",
            lip, (unsigned)s_host_tcp_port, s_cfg_port);
    return KErrNone;
}

int32_t lan_comms_start_client(void) {
    net_init_once();
    close_host_sockets();
    close_client_socket();
    s_role = 1;
    s_connect_state = 0;
    s_client_was_parked = false;
    s_client_uid = make_unique_client_uid();
    fprintf(stderr, "[LAN] Client mode started (uid=0x%08X name='%s')\n",
            s_client_uid, s_local_dev_name);
    return KErrNone;
}

void lan_comms_set_host_accept_mode(int32_t accept) {
    if (s_role != 2) return;
    s_host_advertising = (accept != 0);
    fprintf(stderr, "[LAN] SetHostAcceptMode(%d)\n", accept);
}

int32_t lan_comms_declare_remote_device(const uint8_t *addr_bytes, uint32_t addr_len) {
    if (!addr_bytes || addr_len < 12u) {
        fprintf(stderr, "[LAN] DeclareRemoteDevice: invalid addr len=%u\n", addr_len);
        return KErrArgument;
    }

    if (s_role == 1) {
        /* Client declaring target Host */
        memcpy(&s_client_target_ip_be, addr_bytes + 0, 4);
        s_client_target_port = rd_be16(addr_bytes + 4);
        if (s_client_target_port == 0) s_client_target_port = (uint16_t)s_cfg_port;
        s_client_was_parked = false;

        struct in_addr ina;
        ina.s_addr = s_client_target_ip_be;
        char ip_str[INET_ADDRSTRLEN] = "0.0.0.0";
        (void)inet_ntop(AF_INET, &ina, ip_str, sizeof(ip_str));
        fprintf(stderr, "[LAN] Client declared host %s:%u\n", ip_str, (unsigned)s_client_target_port);

        queue_declared(0u, addr_bytes, 12u, "", KErrNone);
        return KErrNone;
    }

    if (s_role == 2) {
        /* Host declaring an incoming Client from pending list */
        uint32_t uid = rd_be32(addr_bytes + 8);
        int found_p = -1;
        for (int p = 0; p < MAX_PENDING_PEERS; p++) {
            if (s_pending[p].in_use && s_pending[p].has_hello && s_pending[p].client_uid == uid) {
                found_p = p;
                break;
            }
        }

        /* Also check if already declared in peers[1..3] */
        for (uint32_t cid = 1; cid < MAX_SLOTS; cid++) {
            if (s_peers[cid].in_use && s_peers[cid].client_uid == uid) {
                if (found_p >= 0) {
                    tcp_stream_reset(&s_peers[cid].stream);
                    s_peers[cid].stream = s_pending[found_p].stream;
                    s_pending[found_p].stream.fd = SOCK_INVALID;
                    s_pending[found_p].in_use = false;
                    s_pending[found_p].has_hello = false;
                }
                s_peers[cid].state = PEER_DECLARED;
                queue_declared(cid, s_peers[cid].addr12, 12u, s_peers[cid].name, KErrNone);
                return KErrNone;
            }
        }

        if (found_p < 0) {
            fprintf(stderr, "[LAN] Host DeclareRemoteDevice: uid=0x%08X not in pending\n", uid);
            queue_declared(0xFFFFFFFFu, addr_bytes, 12u, "", KErrNotFound);
            return KErrNone;
        }

        /* Allocate lowest free conn_id in 1..3 so conn_id == Snakes slot index! */
        uint32_t cid = 0;
        for (uint32_t i = 1; i < MAX_SLOTS; i++) {
            if (!s_peers[i].in_use) {
                cid = i;
                break;
            }
        }
        if (cid == 0) {
            fprintf(stderr, "[LAN] Host DeclareRemoteDevice: no free slots\n");
            queue_declared(0xFFFFFFFFu, addr_bytes, 12u, "", KErrInUse);
            return KErrNone;
        }

        HostPeer *hp = &s_peers[cid];
        memset(hp, 0, sizeof(*hp));
        hp->in_use     = true;
        hp->state      = PEER_DECLARED;
        hp->client_uid = s_pending[found_p].client_uid;
        memcpy(hp->addr12, s_pending[found_p].addr12, 12);
        snprintf(hp->name, sizeof(hp->name), "%s", s_pending[found_p].name);
        hp->stream     = s_pending[found_p].stream;
        s_pending[found_p].stream.fd = SOCK_INVALID;
        s_pending[found_p].in_use = false;
        s_pending[found_p].has_hello = false;

        fprintf(stderr, "[LAN] Host declared cid=%u ('%s' uid=0x%08X)\n",
                cid, hp->name, hp->client_uid);
        queue_declared(cid, hp->addr12, 12u, hp->name, KErrNone);
        return KErrNone;
    }

    return KErrNotReady;
}

int32_t lan_comms_connect(void) {
    if (s_role != 1 || s_client_target_ip_be == 0) return KErrNotReady;

    close_client_socket();
    s_client_stream.fd = socket(AF_INET, SOCK_STREAM, 0);
    if (s_client_stream.fd == SOCK_INVALID) {
        fprintf(stderr, "[LAN] Client socket() failed\n");
        return KErrGeneral;
    }
    sock_set_nonblock(s_client_stream.fd);
    sock_configure_tcp(s_client_stream.fd);

    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = s_client_target_ip_be;
    dst.sin_port = htons(s_client_target_port);

    int rc = connect(s_client_stream.fd, (const struct sockaddr *)&dst, (socklen_t_compat)sizeof(dst));
    if (rc != 0 && !sock_would_block()) {
        fprintf(stderr, "[LAN] Client connect() immediate failure\n");
        close_client_socket();
        queue_client_connected(0u, KERR_DISCONNECTED);
        return KErrNone;
    }

    s_connect_state = 1; /* connecting */
    s_client_tcp_ready = false;
    s_client_connect_deadline = rt_now_us() + CLIENT_CONNECT_TIMEOUT_US;
    fprintf(stderr, "[LAN] Client connecting TCP (reconnect=%d)\n", s_client_was_parked ? 1 : 0);
    return KErrNone;
}

int32_t lan_comms_connect_client(uint32_t conn_id) {
    if (s_role != 2 || conn_id < 1u || conn_id >= MAX_SLOTS || !s_peers[conn_id].in_use) {
        fprintf(stderr, "[LAN] Host ConnectClient(cid=%u): invalid peer\n", conn_id);
        return KErrNotFound;
    }

    HostPeer *hp = &s_peers[conn_id];
    fprintf(stderr, "[LAN] Host ConnectClient(cid=%u, state=%d)\n", conn_id, (int)hp->state);

    if (hp->state == PEER_DECLARED || hp->state == PEER_PARKED_READY) {
        if (!tcp_stream_send_frame(&hp->stream, FRAME_ACCEPT, 0, NULL, 0)) {
            tcp_stream_reset(&hp->stream);
            hp->state = PEER_PARKED_GONE;
            queue_client_connected(conn_id, KERR_DISCONNECTED);
            return KErrNone;
        }
        hp->state = PEER_CONNECTED;
        hp->wake_requested = false;
        queue_client_connected(conn_id, KErrNone);
        return KErrNone;
    }

    if (hp->state == PEER_PARKED) {
        /* Client's 10-tick soft-park reconnect hasn't landed yet; arm immediate wake */
        hp->wake_requested   = true;
        hp->wake_deadline_us = rt_now_us() + HOST_WAKE_TIMEOUT_US;
        return KErrNone;
    }

    if (hp->state == PEER_CONNECTED) {
        queue_client_connected(conn_id, KErrNone);
        return KErrNone;
    }

    /* PEER_PARKED_GONE */
    queue_client_connected(conn_id, KERR_DISCONNECTED);
    return KErrNone;
}

void lan_comms_disconnect(void) {
    fprintf(stderr, "[LAN] Disconnect(role=%d)\n", s_role);
    if (s_role == 1) {
        if (s_client_stream.fd != SOCK_INVALID) {
            (void)tcp_stream_send_frame(&s_client_stream, FRAME_HARD_CLOSE, 0, NULL, 0);
            (void)tcp_stream_flush(&s_client_stream);
        }
        close_client_socket();
        s_client_was_parked = false;
    } else if (s_role == 2) {
        for (uint32_t cid = 1; cid < MAX_SLOTS; cid++) {
            if (s_peers[cid].in_use && s_peers[cid].stream.fd != SOCK_INVALID) {
                (void)tcp_stream_send_frame(&s_peers[cid].stream, FRAME_HARD_CLOSE, 0, NULL, 0);
                (void)tcp_stream_flush(&s_peers[cid].stream);
            }
        }
        close_host_sockets();
    }
    s_connect_state = 0;
}

void lan_comms_disconnect_client(uint32_t conn_id, int32_t hard) {
    if (s_role != 2 || conn_id < 1u || conn_id >= MAX_SLOTS || !s_peers[conn_id].in_use) return;
    HostPeer *hp = &s_peers[conn_id];
    fprintf(stderr, "[LAN] Host DisconnectClient(cid=%u, hard=%d)\n", conn_id, hard);

    if (hard == 0) {
        /* Soft park: send FRAME_PARK, close socket, keep slot identity for silent reconnect */
        if (hp->stream.fd != SOCK_INVALID) {
            (void)tcp_stream_send_frame(&hp->stream, FRAME_PARK, 0, NULL, 0);
            (void)tcp_stream_flush(&hp->stream);
        }
        tcp_stream_reset(&hp->stream);
        hp->state = PEER_PARKED;
        hp->wake_requested = false;
        queue_disconnect(conn_id, KErrNone);
    } else {
        /* Hard disconnect (reject, kick, timeout, exit) */
        if (hp->stream.fd != SOCK_INVALID) {
            (void)tcp_stream_send_frame(&hp->stream, FRAME_HARD_CLOSE, 0, NULL, 0);
            (void)tcp_stream_flush(&hp->stream);
        }
        tcp_stream_reset(&hp->stream);
        hp->in_use = false;
        hp->state = PEER_FREE;
        hp->wake_requested = false;
    }
}

int32_t lan_comms_send_data(const uint8_t *data, uint32_t len) {
    if (s_role != 1 || s_connect_state != 2 || s_client_stream.fd == SOCK_INVALID) {
        return KERR_DISCONNECTED;
    }
    if (len > LAN_COMMS_MAX_FRAME) return KErrArgument;
    if (!tcp_stream_send_frame(&s_client_stream, FRAME_DATA, 0, data, (uint16_t)len)) {
        close_client_socket();
        queue_disconnect(0u, KERR_DISCONNECTED);
        return KERR_DISCONNECTED;
    }
    return KErrNone;
}

int32_t lan_comms_send_data_to(uint32_t conn_id, const uint8_t *data, uint32_t len) {
    if (s_role != 2 || conn_id < 1u || conn_id >= MAX_SLOTS || !s_peers[conn_id].in_use) {
        return KErrNotFound;
    }
    HostPeer *hp = &s_peers[conn_id];
    if (hp->state != PEER_CONNECTED || hp->stream.fd == SOCK_INVALID) {
        return KERR_DISCONNECTED;
    }
    if (len > LAN_COMMS_MAX_FRAME) return KErrArgument;
    if (!tcp_stream_send_frame(&hp->stream, FRAME_DATA, 0, data, (uint16_t)len)) {
        tcp_stream_reset(&hp->stream);
        hp->state = PEER_PARKED_GONE;
        queue_disconnect(conn_id, KERR_DISCONNECTED);
        return KERR_DISCONNECTED;
    }
    return KErrNone;
}

/* ================= Poll Helpers ================= */

static void poll_discovery(uint64_t now) {
    if (!s_disc_active || s_disc_udp_fd == SOCK_INVALID) return;

    /* 1. Drain any incoming UDP SNKS_HOST_1 replies */
    for (int iter = 0; iter < 16; iter++) {
        uint8_t pkt[256];
        struct sockaddr_in from;
        socklen_t_compat flen = (socklen_t_compat)sizeof(from);
        int n = (int)recvfrom(s_disc_udp_fd, (char *)pkt, (int)sizeof(pkt), 0,
                              (struct sockaddr *)&from, &flen);
        if (n <= 0) break;
        if (n < (int)(DISC_MAGIC_LEN + 4u)) continue;
        if (memcmp(pkt, DISC_RSP_MAGIC, DISC_MAGIC_LEN) != 0) continue;

        uint16_t tcp_port = rd_be16(pkt + 12);
        uint16_t name_len = rd_be16(pkt + 14);
        if (tcp_port == 0 || (int)(16u + name_len) > n) continue;

        char name[128];
        uint16_t copy_n = name_len < (sizeof(name) - 1u) ? name_len : (uint16_t)(sizeof(name) - 1u);
        memcpy(name, pkt + 16, copy_n);
        name[copy_n] = '\0';

        uint32_t host_uid = 0u;
        if (n >= (int)(16u + name_len + 4u)) {
            host_uid = rd_be32(pkt + 16u + name_len);
        }

        disc_emit_host(from.sin_addr.s_addr, tcp_port, host_uid, name);
    }

    /* 2. Direct IP TCP fallback entry if UDP was filtered */
    if (!s_disc_direct_emitted && now >= s_disc_start_us + DISC_DIRECT_FALLBACK_US) {
        s_disc_direct_emitted = true;
        uint32_t dip_be = 0;
        uint16_t dport  = (uint16_t)s_cfg_port;
        if (parse_ipv4_and_port(s_cfg_direct_ip, &dip_be, &dport) &&
            !disc_already_seen(dip_be, dport, 0u)) {
            char label[128];
            snprintf(label, sizeof(label), "6R45Direct (%s)", s_cfg_direct_ip);
            disc_emit_host(dip_be, dport, 0u, label);
        }
    }

    /* 3. Periodic re-broadcast probes */
    if (now >= s_disc_next_probe_us && now < s_disc_end_us) {
        s_disc_next_probe_us = now + DISC_PROBE_INTERVAL_US;
        disc_send_probes();
    }

    /* 4. Finish discovery window -> KErrEof (-25) */
    if (now >= s_disc_end_us) {
        fprintf(stderr, "[LAN] Discovery finished (%d host(s) found)\n", s_disc_seen_cnt);
        close_disc_socket();
        queue_found_device(NULL, "", KErrEof);
    }
}

static void host_handle_hello(int p_idx, uint8_t flags, const uint8_t *payload, uint16_t len) {
    if (len < 6u) {
        tcp_stream_reset(&s_pending[p_idx].stream);
        s_pending[p_idx].in_use = false;
        return;
    }

    uint32_t uid      = rd_be32(payload + 0);
    uint16_t name_len = rd_be16(payload + 4);
    if ((uint32_t)len < 6u + (uint32_t)name_len) name_len = (uint16_t)(len - 6u);

    char name[128];
    uint16_t copy_n = name_len < (sizeof(name) - 1u) ? name_len : (uint16_t)(sizeof(name) - 1u);
    memcpy(name, payload + 6, copy_n);
    name[copy_n] = '\0';
    if (!name[0]) snprintf(name, sizeof(name), "Player");

    bool is_reconnect = (flags & 1u) != 0;

    /* Check if this client_uid belongs to an already-parked HostPeer slot */
    for (uint32_t cid = 1; cid < MAX_SLOTS; cid++) {
        HostPeer *hp = &s_peers[cid];
        if (!hp->in_use || hp->client_uid != uid) continue;

        if (is_reconnect || hp->state == PEER_PARKED || hp->state == PEER_PARKED_READY) {
            fprintf(stderr, "[LAN] Host silently re-attached parked cid=%u ('%s', wake=%d)\n",
                    cid, hp->name, hp->wake_requested ? 1 : 0);
            tcp_stream_reset(&hp->stream);
            hp->stream = s_pending[p_idx].stream;
            s_pending[p_idx].stream.fd = SOCK_INVALID;
            s_pending[p_idx].in_use = false;
            s_pending[p_idx].has_hello = false;

            if (hp->wake_requested) {
                hp->wake_requested = false;
                if (tcp_stream_send_frame(&hp->stream, FRAME_ACCEPT, 0, NULL, 0)) {
                    hp->state = PEER_CONNECTED;
                    queue_client_connected(cid, KErrNone);
                } else {
                    tcp_stream_reset(&hp->stream);
                    hp->state = PEER_PARKED_GONE;
                    queue_client_connected(cid, KERR_DISCONNECTED);
                }
            } else {
                hp->state = PEER_PARKED_READY;
            }
            return;
        }
    }

    if (is_reconnect) {
        /* Stale reconnect for an already-kicked/cleared slot: reject cleanly */
        fprintf(stderr, "[LAN] Host rejecting unknown reconnect uid=0x%08X\n", uid);
        (void)tcp_stream_send_frame(&s_pending[p_idx].stream, FRAME_HARD_CLOSE, 0, NULL, 0);
        (void)tcp_stream_flush(&s_pending[p_idx].stream);
        tcp_stream_reset(&s_pending[p_idx].stream);
        s_pending[p_idx].in_use = false;
        return;
    }

    /* Fresh join request -> build invariant 12-byte TBTSockAddr and fire OnClientRequest */
    PendingPeer *pp = &s_pending[p_idx];
    pp->has_hello  = true;
    pp->client_uid = uid;
    memset(pp->addr12, 0, sizeof(pp->addr12));
    memcpy(pp->addr12 + 0, &pp->stream.peer_ip_be, 4);
    pp->addr12[4] = 0;
    pp->addr12[5] = 0;
    pp->addr12[6] = 'S';
    pp->addr12[7] = 'K';
    wr_be32(pp->addr12 + 8, uid);
    snprintf(pp->name, sizeof(pp->name), "%s", name);

    fprintf(stderr, "[LAN] Host received join request from '%s' (uid=0x%08X)\n",
            pp->name, pp->client_uid);
    queue_client_request(pp->addr12, pp->name);
}

static void poll_host(uint64_t now) {
    /* 1. Answer UDP discovery probes when advertising in lobby */
    if (s_host_udp_fd != SOCK_INVALID) {
        for (int iter = 0; iter < 16; iter++) {
            uint8_t req[64];
            struct sockaddr_in from;
            socklen_t_compat flen = (socklen_t_compat)sizeof(from);
            int n = (int)recvfrom(s_host_udp_fd, (char *)req, (int)sizeof(req), 0,
                                  (struct sockaddr *)&from, &flen);
            if (n <= 0) break;
            if (!s_host_advertising) continue;
            if (n < (int)DISC_MAGIC_LEN) continue;
            if (memcmp(req, DISC_REQ_MAGIC, DISC_MAGIC_LEN) != 0) continue;

            char adv_name[128];
            if (strncmp(s_local_dev_name, "6R45", 4) == 0) {
                snprintf(adv_name, sizeof(adv_name), "%.112s", s_local_dev_name);
            } else {
                snprintf(adv_name, sizeof(adv_name), "6R45%.112s",
                         s_local_dev_name[0] ? s_local_dev_name : s_cfg_player_name);
            }
            uint16_t nlen = (uint16_t)strlen(adv_name);
            if (nlen > 112u) nlen = 112u;

            uint8_t rsp[160];
            memcpy(rsp, DISC_RSP_MAGIC, DISC_MAGIC_LEN);
            wr_be16(rsp + 12, s_host_tcp_port);
            wr_be16(rsp + 14, nlen);
            memcpy(rsp + 16, adv_name, nlen);
            wr_be32(rsp + 16u + nlen, s_host_uid);

            (void)sendto(s_host_udp_fd, (const char *)rsp, (int)(20u + nlen), 0,
                         (const struct sockaddr *)&from, flen);
        }
    }

    /* 2. Accept incoming TCP connections into pending slots */
    if (s_host_tcp_fd != SOCK_INVALID) {
        for (int iter = 0; iter < 8; iter++) {
            struct sockaddr_in peer_addr;
            socklen_t_compat plen = (socklen_t_compat)sizeof(peer_addr);
            sock_t cfd = accept(s_host_tcp_fd, (struct sockaddr *)&peer_addr, &plen);
            if (cfd == SOCK_INVALID) break;

            sock_set_nonblock(cfd);
            sock_configure_tcp(cfd);

            int slot = -1;
            for (int p = 0; p < MAX_PENDING_PEERS; p++) {
                if (!s_pending[p].in_use) { slot = p; break; }
            }
            if (slot < 0) {
                sock_close(&cfd);
                continue;
            }
            memset(&s_pending[slot], 0, sizeof(s_pending[slot]));
            s_pending[slot].in_use            = true;
            s_pending[slot].accepted_us       = now;
            s_pending[slot].stream.fd         = cfd;
            s_pending[slot].stream.peer_ip_be = peer_addr.sin_addr.s_addr;
        }
    }

    /* 3. Poll pending peers waiting for FRAME_HELLO (or Host acceptance) */
    uint8_t fbuf[LAN_COMMS_MAX_FRAME];
    for (int p = 0; p < MAX_PENDING_PEERS; p++) {
        PendingPeer *pp = &s_pending[p];
        if (!pp->in_use) continue;

        if (!pp->has_hello) {
            uint8_t ftype = 0, fflags = 0;
            uint16_t flen = 0;
            int rc = tcp_stream_poll_frame(&pp->stream, &ftype, &fflags, fbuf, &flen);
            if (rc == 1) {
                if (ftype == FRAME_HELLO) {
                    host_handle_hello(p, fflags, fbuf, flen);
                } else {
                    tcp_stream_reset(&pp->stream);
                    pp->in_use = false;
                }
            } else if (rc < 0 || (now > pp->accepted_us + 15000000ull)) {
                tcp_stream_reset(&pp->stream);
                pp->in_use = false;
            }
        } else {
            /* Waiting for Host to tap Accept/Reject; detect if Client cancelled early */
            uint8_t ftype = 0, fflags = 0;
            uint16_t flen = 0;
            int rc = tcp_stream_poll_frame(&pp->stream, &ftype, &fflags, fbuf, &flen);
            if (rc < 0 || (rc == 1 && ftype == FRAME_HARD_CLOSE)) {
                tcp_stream_reset(&pp->stream);
                pp->in_use = false;
                pp->has_hello = false;
            }
        }
    }

    /* 4. Poll active & parked HostPeer slots (1..3) */
    for (uint32_t cid = 1; cid < MAX_SLOTS; cid++) {
        HostPeer *hp = &s_peers[cid];
        if (!hp->in_use) continue;

        if (hp->state == PEER_PARKED && hp->wake_requested && now >= hp->wake_deadline_us) {
            fprintf(stderr, "[LAN] Host wake timeout for parked cid=%u\n", cid);
            hp->wake_requested = false;
            hp->state = PEER_PARKED_GONE;
            queue_client_connected(cid, KERR_TIMED_OUT);
            continue;
        }

        if (hp->stream.fd == SOCK_INVALID) continue;

        if (!tcp_stream_flush(&hp->stream)) {
            tcp_stream_reset(&hp->stream);
            if (hp->state == PEER_CONNECTED) {
                hp->state = PEER_PARKED_GONE;
                queue_disconnect(cid, KERR_DISCONNECTED);
            } else if (hp->state == PEER_PARKED_READY) {
                hp->state = PEER_PARKED_GONE;
            }
            continue;
        }

        for (int iter = 0; iter < 32; iter++) {
            uint8_t ftype = 0, fflags = 0;
            uint16_t flen = 0;
            int rc = tcp_stream_poll_frame(&hp->stream, &ftype, &fflags, fbuf, &flen);
            if (rc == 0) break;
            if (rc < 0 || ftype == FRAME_HARD_CLOSE) {
                fprintf(stderr, "[LAN] Host peer cid=%u disconnected (state=%d)\n", cid, (int)hp->state);
                tcp_stream_reset(&hp->stream);
                PeerState prev = hp->state;
                hp->state = PEER_PARKED_GONE;
                if (prev == PEER_CONNECTED || prev == PEER_PARKED_READY) {
                    queue_disconnect(cid, KERR_DISCONNECTED);
                }
                break;
            }
            if (ftype == FRAME_DATA && hp->state == PEER_CONNECTED) {
                queue_receive_data(cid, fbuf, flen);
            }
        }
    }
}

static void poll_client(uint64_t now) {
    if (s_client_stream.fd == SOCK_INVALID) return;

    /* 1. Complete non-blocking TCP connect handshake */
    if (!s_client_tcp_ready) {
        fd_set wfds, efds;
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(s_client_stream.fd, &wfds);
        FD_SET(s_client_stream.fd, &efds);
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 0;
        int sel = select((int)s_client_stream.fd + 1, NULL, &wfds, &efds, &tv);
        if (sel > 0) {
            int so_err = 0;
            socklen_t_compat elen = (socklen_t_compat)sizeof(so_err);
            (void)getsockopt(s_client_stream.fd, SOL_SOCKET, SO_ERROR, (char *)&so_err, &elen);
            if (so_err != 0 || FD_ISSET(s_client_stream.fd, &efds)) {
                fprintf(stderr, "[LAN] Client TCP connect failed (so_err=%d)\n", so_err);
                close_client_socket();
                queue_client_connected(0u, KERR_DISCONNECTED);
                return;
            }

            /* TCP connected! Send FRAME_HELLO immediately */
            s_client_tcp_ready = true;
            sock_configure_tcp(s_client_stream.fd);

            const char *nm = s_local_dev_name[0] ? s_local_dev_name : s_cfg_player_name;
            uint16_t nlen = (uint16_t)strlen(nm);
            if (nlen > 112u) nlen = 112u;
            uint8_t hello[128];
            wr_be32(hello + 0, s_client_uid);
            wr_be16(hello + 4, nlen);
            memcpy(hello + 6, nm, nlen);

            uint8_t hflags = s_client_was_parked ? 1u : 0u;
            if (!tcp_stream_send_frame(&s_client_stream, FRAME_HELLO, hflags,
                                       hello, (uint16_t)(6u + nlen))) {
                close_client_socket();
                queue_client_connected(0u, KERR_DISCONNECTED);
                return;
            }
            fprintf(stderr, "[LAN] Client TCP connected, sent HELLO(reconnect=%u name='%s')\n",
                    (unsigned)hflags, nm);
        } else if (now >= s_client_connect_deadline) {
            fprintf(stderr, "[LAN] Client TCP connect timed out\n");
            close_client_socket();
            queue_client_connected(0u, KERR_TIMED_OUT);
            return;
        } else {
            return;
        }
    }

    /* 2. Flush pending TX */
    if (!tcp_stream_flush(&s_client_stream)) {
        bool was_conn = (s_connect_state == 2);
        close_client_socket();
        if (was_conn) queue_disconnect(0u, KERR_DISCONNECTED);
        else          queue_client_connected(0u, KERR_DISCONNECTED);
        return;
    }

    /* 3. Drain incoming frames */
    uint8_t fbuf[LAN_COMMS_MAX_FRAME];
    for (int iter = 0; iter < 32; iter++) {
        uint8_t ftype = 0, fflags = 0;
        uint16_t flen = 0;
        int rc = tcp_stream_poll_frame(&s_client_stream, &ftype, &fflags, fbuf, &flen);
        if (rc == 0) break;
        if (rc < 0) {
            bool was_conn = (s_connect_state == 2);
            fprintf(stderr, "[LAN] Client TCP closed by host (was_conn=%d)\n", was_conn ? 1 : 0);
            close_client_socket();
            if (was_conn) queue_disconnect(0u, KERR_DISCONNECTED);
            else          queue_client_connected(0u, KERR_DISCONNECTED);
            break;
        }

        if (ftype == FRAME_ACCEPT) {
            fprintf(stderr, "[LAN] Client received ACCEPT\n");
            s_connect_state = 2;
            s_client_was_parked = false;
            queue_client_connected(0u, KErrNone);
        } else if (ftype == FRAME_PARK) {
            fprintf(stderr, "[LAN] Client received PARK -> soft-park reconnect cycle\n");
            close_client_socket();
            s_client_was_parked = true;
            queue_disconnect(0u, KERR_DISCONNECTED);
            break;
        } else if (ftype == FRAME_HARD_CLOSE) {
            bool was_conn = (s_connect_state == 2);
            fprintf(stderr, "[LAN] Client received HARD_CLOSE\n");
            close_client_socket();
            s_client_was_parked = false;
            if (was_conn) queue_disconnect(0u, KERR_DISCONNECTED);
            else          queue_client_connected(0u, KERR_DISCONNECTED);
            break;
        } else if (ftype == FRAME_DATA) {
            queue_receive_data(0u, fbuf, flen);
        }
    }
}

/* ================= Main Poll & Guest Callback Dispatch ================= */

void lan_comms_poll(Cpu *cpu) {
    if (!cpu) return;
    if (!s_disc_active && !s_gc2_alive && s_ev_cnt == 0) return;

    net_init_once();
    uint64_t now = rt_now_us();

    if (s_disc_active) {
        poll_discovery(now);
    }
    if (s_gc2_alive) {
        if (s_role == 2)      poll_host(now);
        else if (s_role == 1) poll_client(now);
    }

    /* Deliver queued observer callbacks in strict FIFO order */
    int dispatched = 0;
    while (s_ev_cnt > 0 && dispatched < 32) {
        QueuedEv ev = s_ev_q[s_ev_head];
        s_ev_head = (s_ev_head + 1) % MAX_EV_QUEUE;
        s_ev_cnt--;

        ensure_guest_scratch();

        if (ev.type == EV_FOUND_DEVICE) {
            if (!s_disc_alive || ev.gen != s_disc_gen || !s_disc_obs_va) continue;
            write_guest_dev_info(s_scratch_dev_info, ev.addr12, ev.addr_len, ev.name);
            /* MGameCommsDiscoveryObserver::FoundDevice(dev_info, err) at vtable +0x08 */
            guest_vcall(cpu, s_disc_obs_va, 0x08, s_scratch_dev_info, (uint32_t)ev.err, 0);
            g_rt.frame_dirty = true;
            dispatched++;
            continue;
        }

        if (!s_gc2_alive || ev.gen != s_gc2_gen || !s_gc2_obs_va) continue;

        switch (ev.type) {
            case EV_ON_CLIENT_REQUEST:
                write_guest_dev_info(s_scratch_dev_info, ev.addr12, ev.addr_len, ev.name);
                /* MGameCommsObserver::OnClientRequest(dev_info) at vtable +0x08 */
                guest_vcall(cpu, s_gc2_obs_va, 0x08, s_scratch_dev_info, 0, 0);
                g_rt.frame_dirty = true;
                break;

            case EV_ON_DECLARED:
                write_guest_dev_info(s_scratch_dev_info, ev.addr12, ev.addr_len, ev.name);
                /* MGameCommsObserver::OnDeclared(conn_id, dev_info, err) at vtable +0x0C */
                guest_vcall(cpu, s_gc2_obs_va, 0x0C, ev.conn_id, s_scratch_dev_info, (uint32_t)ev.err);
                g_rt.frame_dirty = true;
                break;

            case EV_ON_CLIENT_CONNECTED:
                /* MGameCommsObserver::OnClientConnected(conn_id, err) at vtable +0x10 */
                guest_vcall(cpu, s_gc2_obs_va, 0x10, ev.conn_id, (uint32_t)ev.err, 0);
                g_rt.frame_dirty = true;
                break;

            case EV_ON_DISCONNECT:
                /* MGameCommsObserver::OnDisconnect(conn_id, err) at vtable +0x14 */
                guest_vcall(cpu, s_gc2_obs_va, 0x14, ev.conn_id, (uint32_t)ev.err, 0);
                g_rt.frame_dirty = true;
                break;

            case EV_ON_RECEIVE_DATA: {
                if (ev.data_len > 0) {
                    memcpy(mem_ptr(s_scratch_rx_buf), ev.data, ev.data_len);
                }
                /* TPtrC8: [len | (DES_PTRC << 28)][ptr] */
                mem_w32(s_scratch_rx_des + 0, ((uint32_t)DES_PTRC << 28) | ev.data_len);
                mem_w32(s_scratch_rx_des + 4, s_scratch_rx_buf);
                /* MGameCommsObserver::OnReceiveData(conn_id, des8) at vtable +0x18 */
                guest_vcall(cpu, s_gc2_obs_va, 0x18, ev.conn_id, s_scratch_rx_des, 0);
                g_rt.frame_dirty = true;
                break;
            }
            default:
                break;
        }
        dispatched++;
    }
}

#endif /* __EMSCRIPTEN__ */
