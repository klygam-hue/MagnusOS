#include "kernel.h"
#include "net.h"
/* Ограниченный стек Ethernet/ARP/IPv4/ICMP/DHCP. TCP, TLS, IPv6 и сокетов пока
   нет. Не доверяем размерам из сети; фрагменты, IP options, VLAN и чужие пакеты
   отбрасываем. */
static uint16_t r16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t r32(const uint8_t *p) {
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 |
         p[3];
}
static void w16(uint8_t *p, uint16_t n) {
  p[0] = (uint8_t)(n >> 8);
  p[1] = (uint8_t)n;
}
static void w32(uint8_t *p, uint32_t n) {
  p[0] = (uint8_t)(n >> 24);
  p[1] = (uint8_t)(n >> 16);
  p[2] = (uint8_t)(n >> 8);
  p[3] = (uint8_t)n;
}
static const uint8_t broadcast[6] = {255, 255, 255, 255, 255, 255};
static int unicast(uint32_t ip) {
  return ip && ip != 0xffffffff && (ip >> 24) != 127 && (ip >> 24) < 224 &&
         (ip >> 24) != 0;
}
void net_scan_stop(NetState *s) {
  if (s) {
    s->scanning = 0;
    s->scan_next = s->scan_end = 0;
  }
}
void net_forget_neighbors(NetState *s) {
  if (!s)
    return;
  memset(s->neighbors, 0, sizeof(s->neighbors));
  s->neighbor_evictions = 0;
  net_scan_stop(s);
}
static int learn_neighbor(NetState *s, uint32_t ip, const uint8_t mac[6],
                          uint64_t ticks) {
  uint32_t host = ~s->config.mask;
  unsigned any = 0;
  for (unsigned i = 0; i < 6; ++i)
    any |= mac[i];
  if (!s->config.ip || !unicast(ip) || ip == s->config.ip ||
      (ip & s->config.mask) != (s->config.ip & s->config.mask) ||
      !(ip & host) || (ip & host) == host || !any || (mac[0] & 1) ||
      !memcmp(mac, s->mac, 6))
    return 0;
  unsigned chosen = 0;
  int empty = -1;
  uint64_t oldest = UINT64_MAX;
  for (unsigned i = 0; i < NET_NEIGHBOR_LIMIT; ++i) {
    NetNeighbor *entry = &s->neighbors[i];
    if (entry->ip == ip) {
      entry->changed |= memcmp(entry->mac, mac, 6) != 0;
      memcpy(entry->mac, mac, 6);
      entry->seen = ticks;
      return 1;
    }
    if (!entry->ip && empty < 0)
      empty = (int)i;
    if (entry->seen < oldest) {
      oldest = entry->seen;
      chosen = i;
    }
  }
  if (empty >= 0)
    chosen = (unsigned)empty;
  else
    ++s->neighbor_evictions;
  NetNeighbor *entry = &s->neighbors[chosen];
  *entry = (NetNeighbor){0};
  entry->ip = ip;
  entry->seen = ticks;
  memcpy(entry->mac, mac, 6);
  return 1;
}
int net_parse_ip(const char *s, uint32_t *out) {
  if (!s || !out)
    return 0;
  uint32_t value = 0;
  for (unsigned part = 0; part < 4; ++part) {
    unsigned n = 0, digits = 0;
    while (*s >= '0' && *s <= '9') {
      if (++digits > 3)
        return 0;
      n = n * 10 + (unsigned)(*s++ - '0');
    }
    if (!digits || n > 255)
      return 0;
    value = value << 8 | n;
    if (part < 3) {
      if (*s++ != '.')
        return 0;
    } else if (*s)
      return 0;
  }
  *out = value;
  return 1;
}
uint16_t net_checksum(const uint8_t *p, size_t n) {
  uint32_t sum = 0;
  while (n > 1) {
    sum += r16(p);
    p += 2;
    n -= 2;
  }
  if (n)
    sum += (uint32_t)*p << 8;
  while (sum >> 16)
    sum = (sum & 65535) + (sum >> 16);
  return (uint16_t)~sum;
}
int net_configure(NetState *s, NetConfig c) {
  uint32_t host = ~c.mask;
  if (!s || !unicast(c.ip) || !host || host == 0xffffffff ||
      (host & (host + 1)) || !(c.ip & host) || (c.ip & host) == host ||
      (c.gateway &&
       (!unicast(c.gateway) || (c.gateway & c.mask) != (c.ip & c.mask) ||
        !(c.gateway & host) || (c.gateway & host) == host ||
        c.gateway == c.ip)) ||
      (c.dns && !unicast(c.dns)))
    return 0;
  s->config = c;
  net_forget_neighbors(s);
  s->peer_ip = 0;
  s->ping_pending = 0;
  s->dhcp = 0;
  s->lease_until = 0;
  return 1;
}
void net_reset(NetState *s, const uint8_t mac[6], NetSend send,
               void *transport) {
  memset(s, 0, sizeof(*s));
  memcpy(s->mac, mac, 6);
  s->send = send;
  s->transport = transport;
  s->enabled = 1;
}
static int emit(NetState *s, uint8_t *frame, size_t n) {
  if (!s->enabled || !s->send)
    return 0;
  if (n < 60) {
    memset(frame + n, 0, 60 - n);
    n = 60;
  }
  if (s->send(s->transport, frame, n)) {
    ++s->tx;
    return 1;
  }
  return 0;
}
static void ether(NetState *s, uint8_t *p, const uint8_t dest[6],
                  uint16_t type) {
  memcpy(p, dest, 6);
  memcpy(p + 6, s->mac, 6);
  w16(p + 12, type);
}
static void arp(NetState *s, const uint8_t dest[6], uint16_t op,
                uint32_t target) {
  uint8_t p[60] = {0};
  ether(s, p, dest, 0x806);
  w16(p + 14, 1);
  w16(p + 16, 0x800);
  p[18] = 6;
  p[19] = 4;
  w16(p + 20, op);
  memcpy(p + 22, s->mac, 6);
  w32(p + 28, s->config.ip);
  if (op == 2)
    memcpy(p + 32, dest, 6);
  w32(p + 38, target);
  emit(s, p, 42);
}
int net_scan_start(NetState *s, uint64_t ticks) {
  if (!s || !s->enabled || !s->send || !s->config.ip || s->scanning)
    return 0;
  uint32_t address = s->config.ip, host = ~s->config.mask;
  int local = (address >> 24) == 10 || (address >> 20) == 0xac1 ||
              (address >> 16) == 0xc0a8;
  if (!local || host < 3 || host > 255 || (host & (host + 1)))
    return 0;
  s->scan_next = (address & s->config.mask) + 1;
  s->scan_end = (address | host) - 1;
  s->scan_tick = ticks;
  s->scanning = 1;
  return 1;
}
static void ip_header(NetState *s, uint8_t *p, size_t n, uint8_t protocol,
                      uint32_t dst) {
  memset(p, 0, 20);
  p[0] = 0x45;
  w16(p + 2, (uint16_t)n);
  w16(p + 6, 0x4000);
  p[8] = 64;
  p[9] = protocol;
  w32(p + 12, s->config.ip);
  w32(p + 16, dst);
  w16(p + 10, net_checksum(p, 20));
}
static int send_ping(NetState *s) {
  uint8_t p[60] = {0};
  ether(s, p, s->peer_mac, 0x800);
  ip_header(s, p + 14, 36, 1, s->ping_target);
  p[34] = 8;
  w16(p + 38, 0x4d47);
  w16(p + 40, s->ping_sequence);
  memcpy(p + 42, "MagnusOS", 8);
  w16(p + 36, net_checksum(p + 34, 16));
  if (!emit(s, p, 50)) {
    s->ping_pending = 0;
    return 0;
  }
  s->ping_pending = 2;
  s->ping_deadline = s->now + 500;
  return 1;
}
int net_ping(NetState *s, uint32_t target, uint64_t ticks) {
  if (!s || !s->enabled || !s->config.ip || !unicast(target) ||
      target == s->config.ip)
    return 0;
  uint32_t hop = (target & s->config.mask) == (s->config.ip & s->config.mask)
                     ? target
                     : s->config.gateway;
  if (!hop || ticks < s->next_echo)
    return 0;
  s->next_echo = ticks + 100;
  s->now = ticks;
  s->ping_target = target;
  s->ping_sequence = ++s->sequence;
  if (s->peer_ip == hop && s->peer_until > ticks) {
    s->ping_pending = 0;
    return send_ping(s);
  }
  s->peer_ip = hop;
  s->peer_until = 0;
  s->ping_pending = 1;
  s->ping_deadline = ticks + 500;
  arp(s, broadcast, 1, hop);
  return 1;
}
static int dhcp_send(NetState *s, uint8_t type) {
  uint8_t p[350] = {0};
  ether(s, p, broadcast, 0x800);
  ip_header(s, p + 14, 336, 17, 0xffffffff);
  w32(p + 26, 0);
  w16(p + 24, 0);
  w16(p + 24, net_checksum(p + 14, 20));
  w16(p + 34, 68);
  w16(p + 36, 67);
  w16(p + 38, 316); // UDP checksum 0 разрешён IPv4.
  uint8_t *b = p + 42;
  b[0] = 1;
  b[1] = 1;
  b[2] = 6;
  w32(b + 4, s->xid);
  w16(b + 10, 0x8000);
  memcpy(b + 28, s->mac, 6);
  w32(b + 236, 0x63825363);
  unsigned o = 240;
  b[o++] = 53;
  b[o++] = 1;
  b[o++] = type;
  b[o++] = 55;
  b[o++] = 4;
  b[o++] = 1;
  b[o++] = 3;
  b[o++] = 6;
  b[o++] = 51;
  if (type == 3) {
    b[o++] = 50;
    b[o++] = 4;
    w32(b + o, s->offer);
    o += 4;
    b[o++] = 54;
    b[o++] = 4;
    w32(b + o, s->server);
    o += 4;
  }
  b[o] = 255;
  return emit(s, p, sizeof(p));
}
int net_dhcp_start(NetState *s, uint64_t ticks) {
  if (!s || !s->enabled)
    return 0;
  s->config = (NetConfig){0};
  net_forget_neighbors(s);
  s->peer_ip = 0;
  s->ping_pending = 0;
  s->lease_until = 0;
  s->xid = 0x4d470000u ^ (uint32_t)ticks ^ r32(s->mac + 2);
  s->dhcp = 1;
  s->dhcp_deadline = ticks + 500;
  return dhcp_send(s, 1);
}
static int udp_valid(const uint8_t *ip, const uint8_t *udp, size_t n) {
  if (!r16(udp + 6))
    return 1;
  uint32_t sum = 17 + (uint32_t)n;
  for (unsigned i = 12; i < 20; i += 2)
    sum += r16(ip + i);
  for (size_t i = 0; i + 1 < n; i += 2)
    sum += r16(udp + i);
  if (n & 1)
    sum += (uint32_t)udp[n - 1] << 8;
  while (sum >> 16)
    sum = (sum & 65535) + (sum >> 16);
  return sum == 65535;
}
int net_udp_send_local(NetState *s, uint32_t target, uint16_t source, uint16_t dest,
                       const uint8_t *data, size_t bytes) {
  uint32_t host;
  if (!s || !s->enabled || !s->config.ip || !unicast(target) || !source || !dest ||
      !data || bytes > 1472 || target == s->config.ip ||
      (target & s->config.mask) != (s->config.ip & s->config.mask)) return 0;
  host = ~s->config.mask;
  if (!(target & host) || (target & host) == host) return 0;
  for (unsigned i = 0; i < NET_NEIGHBOR_LIMIT; ++i) {
    const NetNeighbor *peer = &s->neighbors[i];
    if (peer->ip != target || s->now - peer->seen >= 6000) continue;
    uint8_t frame[1514] = {0};
    ether(s, frame, peer->mac, 0x800);
    ip_header(s, frame + 14, (uint16_t)(bytes + 28), 17, target);
    w16(frame + 34, source);
    w16(frame + 36, dest);
    w16(frame + 38, (uint16_t)(bytes + 8));
    memcpy(frame + 42, data, bytes);
    return emit(s, frame, bytes + 42);
  }
  arp(s, broadcast, 1, target);
  return 0;
}
static int dhcp_receive(NetState *s, const uint8_t *b, size_t n) {
  if (s->dhcp < 1 || s->dhcp > 2 || n < 241 || b[0] != 2 || b[1] != 1 ||
      b[2] != 6 || r32(b + 4) != s->xid || memcmp(b + 28, s->mac, 6) ||
      r32(b + 236) != 0x63825363)
    return 0;
  NetConfig c = {r32(b + 16), 0, 0, 0};
  uint32_t server = 0, lease = 0;
  unsigned type = 0, seen = 0;
  int end = 0;
  for (size_t o = 240; o < n;) {
    unsigned option = b[o++];
    if (option == 255) {
      end = 1;
      break;
    }
    if (!option)
      continue;
    if (o == n)
      return 0;
    unsigned len = b[o++];
    if (len > n - o)
      return 0;
    unsigned flag = option == 53   ? 1
                    : option == 54 ? 2
                    : option == 1  ? 4
                    : option == 3  ? 8
                    : option == 6  ? 16
                    : option == 51 ? 32
                                   : 0;
    if (flag && (seen & flag))
      return 0;
    seen |= flag;
    switch (option) {
    case 53:
      if (len != 1)
        return 0;
      type = b[o];
      break;
    case 54:
      if (len != 4)
        return 0;
      server = r32(b + o);
      break;
    case 1:
      if (len != 4)
        return 0;
      c.mask = r32(b + o);
      break;
    case 3:
      if (len < 4 || len % 4)
        return 0;
      c.gateway = r32(b + o);
      break;
    case 6:
      if (len < 4 || len % 4)
        return 0;
      c.dns = r32(b + o);
      break;
    case 51:
      if (len != 4)
        return 0;
      lease = r32(b + o);
      break;
    default:
      break;
    }
    o += len;
  }
  if (!end || !unicast(server))
    return 0;
  if (type == 2 && s->dhcp == 1 && unicast(c.ip)) {
    s->offer = c.ip;
    s->server = server;
    s->dhcp = 2;
    s->dhcp_deadline = s->now + 500;
    dhcp_send(s, 3);
    return 1;
  }
  if (type == 6 && s->dhcp == 2 && server == s->server) {
    net_forget_neighbors(s);
    s->dhcp = 0;
    s->config = (NetConfig){0};
    return 1;
  }
  if (type != 5 || s->dhcp != 2 || server != s->server || c.ip != s->offer ||
      lease < 10)
    return 0;
  if (!net_configure(s, c))
    return 0;
  s->dhcp = 3;
  s->lease_until = s->now + (uint64_t)lease * 100;
  return 1;
}
void net_receive(NetState *s, const uint8_t *p, size_t n, uint64_t ticks) {
  if (!s || !p || !s->enabled)
    return;
  ++s->rx;
  s->now = ticks;
  if (n < 14 || n > 1514 || (memcmp(p, s->mac, 6) && memcmp(p, broadcast, 6)))
    goto drop;
  if (r16(p + 12) == 0x806) {
    if (n < 42 || r16(p + 14) != 1 || r16(p + 16) != 0x800 || p[18] != 6 ||
        p[19] != 4 || memcmp(p + 6, p + 22, 6) || (p[22] & 1) ||
        !unicast(r32(p + 28)))
      goto drop;
    uint16_t op = r16(p + 20);
    uint32_t sender = r32(p + 28);
    unsigned sender_mac = 0;
    for (unsigned i = 22; i < 28; ++i)
      sender_mac |= p[i];
    if (!sender_mac)
      goto drop;
    int observed = 0;
    /* Наблюдения не изменяют кэш next-hop и не считаются доверенной
     * идентичностью. */
    if (op == 1 ||
        (op == 2 && r32(p + 38) == s->config.ip && !memcmp(p + 32, s->mac, 6)))
      observed = learn_neighbor(s, sender, p + 22, ticks);
    if (op == 1 && s->config.ip && r32(p + 38) == s->config.ip) {
      arp(s, p + 22, 2, sender);
      return;
    }
    if (op == 2 && s->ping_pending == 1 && sender == s->peer_ip &&
        r32(p + 38) == s->config.ip && !memcmp(p + 32, s->mac, 6)) {
      memcpy(s->peer_mac, p + 22, 6);
      s->peer_until = ticks + 3000;
      s->ping_pending = 0;
      send_ping(s);
      return;
    }
    if (observed)
      return;
    goto drop;
  }
  if (r16(p + 12) != 0x800 || n < 34)
    goto drop;
  const uint8_t *ip = p + 14;
  size_t total = r16(ip + 2);
  if (ip[0] != 0x45 || total < 20 || total > n - 14 || (r16(ip + 6) & 0xbfff) ||
      !ip[8] || net_checksum(ip, 20))
    goto drop;
  uint32_t destination = r32(ip + 16);
  const uint8_t *payload = ip + 20;
  size_t length = total - 20;
  if (ip[9] == 17 && length >= 8 && r16(payload) == 67 &&
      r16(payload + 2) == 68 &&
      (destination == 0xffffffff || destination == s->offer ||
       destination == s->config.ip)) {
    size_t udp_len = r16(payload + 4);
    if (udp_len != length || !udp_valid(ip, payload, udp_len) ||
        !dhcp_receive(s, payload + 8, udp_len - 8))
      goto drop;
    return;
  }
  if (s->udp_receive && s->config.ip && destination == s->config.ip &&
      !memcmp(p, s->mac, 6) && ip[9] == 17 && length >= 8 &&
      r16(payload + 4) == length && udp_valid(ip, payload, length) &&
      s->udp_receive(s->udp_context, r32(ip + 12), r16(payload), r16(payload + 2),
                     payload + 8, length - 8)) return;
  if (!s->config.ip || destination != s->config.ip || ip[9] != 1 ||
      length < 8 || net_checksum(payload, length))
    goto drop;
  /* По умолчанию не отвечаем на входящие echo: никакого открытого сервиса. */
  if (s->ping_pending == 2 && ticks < s->ping_deadline && length == 16 &&
      !memcmp(payload + 8, "MagnusOS", 8) && payload[0] == 0 &&
      payload[1] == 0 && r32(ip + 12) == s->ping_target &&
      r16(payload + 4) == 0x4d47 && r16(payload + 6) == s->ping_sequence) {
    s->ping_pending = 0;
    ++s->ping_replies;
    return;
  }
drop:
  ++s->dropped;
}
void net_tick(NetState *s, uint64_t ticks) {
  s->now = ticks;
  for (unsigned i = 0; i < NET_NEIGHBOR_LIMIT; ++i) {
    NetNeighbor *entry = &s->neighbors[i];
    if (entry->ip && ticks >= entry->seen && ticks - entry->seen >= 6000)
      memset(entry, 0, sizeof(*entry));
  }
  if (s->ping_pending && ticks >= s->ping_deadline) {
    s->ping_pending = 0;
    s->peer_ip = 0;
  }
  if (s->dhcp >= 1 && s->dhcp <= 2 && ticks >= s->dhcp_deadline) {
    net_forget_neighbors(s);
    s->dhcp = 0;
    s->config = (NetConfig){0};
  }
  /* До реализации renew прекращаем использовать адрес по окончании аренды. */
  if (s->dhcp == 3 && ticks >= s->lease_until) {
    net_forget_neighbors(s);
    s->config = (NetConfig){0};
    s->dhcp = 0;
    s->peer_ip = 0;
    s->ping_pending = 0;
  }
  if (s->scanning && s->enabled && ticks >= s->scan_tick) {
    if (s->scan_next == s->config.ip)
      ++s->scan_next;
    if (s->scan_next <= s->scan_end) {
      arp(s, broadcast, 1, s->scan_next++);
      s->scan_tick = ticks + 10;
    }
    if (s->scan_next > s->scan_end)
      s->scanning = 0;
  }
}
