#ifndef MAGNUS_NET_H
#define MAGNUS_NET_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* IPv4 хранится как число a<<24|b<<16|c<<8|d, независимо от endian CPU. */
typedef int (*NetSend)(void *, const uint8_t *, size_t);
typedef int (*NetUdpReceive)(void *, uint32_t, uint16_t, uint16_t, const uint8_t *, size_t);
typedef struct {
  uint32_t ip, mask, gateway, dns;
} NetConfig;
#define NET_NEIGHBOR_LIMIT 32u
typedef struct {
  uint32_t ip;
  uint8_t mac[6], changed;
  uint64_t seen;
} NetNeighbor;
typedef struct {
  uint8_t mac[6], peer_mac[6];
  uint32_t peer_ip;
  NetConfig config;
  NetSend send;
  void *transport;
  uint64_t rx, tx, dropped, ping_replies;
  uint64_t now, peer_until, dhcp_deadline, lease_until, next_echo,
      ping_deadline;
  uint32_t xid, offer, server, ping_target;
  uint16_t sequence, ping_sequence;
  uint8_t enabled, dhcp,
      ping_pending; /* DHCP: 0 static, 1 discover, 2 request, 3 bound. */
  NetNeighbor neighbors[NET_NEIGHBOR_LIMIT];
  uint32_t scan_next, scan_end, neighbor_evictions;
  uint64_t scan_tick;
  uint8_t scanning;
  NetUdpReceive udp_receive;
  void *udp_context;
} NetState;
typedef struct {
  NetConfig config;
  uint8_t mac[6], enabled, link, dhcp, scanning;
  uint64_t rx, tx, dropped, ping_replies, lease_seconds, ticks;
  NetNeighbor neighbors[NET_NEIGHBOR_LIMIT];
  uint32_t neighbor_count, neighbor_evictions, scan_remaining;
} NetworkView;
int net_parse_ip(const char *s, uint32_t *out);
uint16_t net_checksum(const uint8_t *p, size_t n);
int net_configure(NetState *s, NetConfig config);
void net_reset(NetState *s, const uint8_t mac[6], NetSend send,
               void *transport);
void net_receive(NetState *s, const uint8_t *frame, size_t len, uint64_t ticks);
int net_ping(NetState *s, uint32_t target, uint64_t ticks);
int net_dhcp_start(NetState *s, uint64_t ticks);
void net_tick(NetState *s, uint64_t ticks);
int net_scan_start(NetState *s, uint64_t ticks);
void net_scan_stop(NetState *s);
void net_forget_neighbors(NetState *s);
int net_udp_send_local(NetState *s, uint32_t target, uint16_t source, uint16_t dest,
                       const uint8_t *data, size_t bytes);
/* Драйверы вызываются только из основного цикла ядра; IRQ не используется. */
void network_init(void);
void network_poll(void);
void network_command(unsigned argc, char **argv);
int network_view(NetworkView *out);
int network_fetch_update_catalog(uint32_t server, uint8_t *data, size_t bytes);
void router_command(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
