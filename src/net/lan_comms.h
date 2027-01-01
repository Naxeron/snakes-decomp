#ifndef SNAKES_LAN_COMMS_H
#define SNAKES_LAN_COMMS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../runtime/cpu.h"

#define LAN_COMMS_DEFAULT_PORT 26450
#define LAN_COMMS_MAX_FRAME    4096

/* Configuration & identity (persisted via g_cfg / Android GamePrefs) */
void lan_comms_set_player_name(const char *name);
const char *lan_comms_get_player_name(void);

void lan_comms_set_direct_ip(const char *ip_str);
const char *lan_comms_get_direct_ip(void);

void lan_comms_set_port(int port);
int  lan_comms_get_port(void);

/* Formats primary LAN IPv4 address (e.g. "192.168.1.42"), falling back to "127.0.0.1". */
void lan_comms_get_local_ip(char *out_buf, size_t out_cap);

/* Lifecycle & main-loop pump */
void lan_comms_reset_guest(void);
void lan_comms_shutdown(void);
void lan_comms_poll(Cpu *cpu);

/* GameComms2 (CGameComms2) HLE backend */
void    lan_comms_gc2_create(uint32_t obs_va, uint32_t game_uid);
void    lan_comms_gc2_destroy(void);

int32_t lan_comms_bt_power_state(void);
void    lan_comms_set_bt_power_state(int32_t on);
int32_t lan_comms_connection_role(void);   /* 0=none, 1=client, 2=host */
int32_t lan_comms_connect_state(void);     /* 0=disconnected, 1=connecting, 2=connected */

int32_t lan_comms_start_host(void);
int32_t lan_comms_start_client(void);
void    lan_comms_set_host_accept_mode(int32_t accept);

void    lan_comms_get_local_device_name(char *out_buf, size_t out_cap);
void    lan_comms_set_local_device_name(const char *name);

int32_t lan_comms_declare_remote_device(const uint8_t *addr_bytes, uint32_t addr_len);
int32_t lan_comms_connect(void);
int32_t lan_comms_connect_client(uint32_t conn_id);
void    lan_comms_disconnect(void);
void    lan_comms_disconnect_client(uint32_t conn_id, int32_t hard);

int32_t lan_comms_send_data(const uint8_t *data, uint32_t len);
int32_t lan_comms_send_data_to(uint32_t conn_id, const uint8_t *data, uint32_t len);

/* GameComms Discovery (CGameCommsDiscovery) HLE backend */
void    lan_comms_disc_create(uint32_t disc_obs_va);
void    lan_comms_disc_start(void);
void    lan_comms_disc_cancel(void);
void    lan_comms_disc_destroy(void);

#endif /* SNAKES_LAN_COMMS_H */
