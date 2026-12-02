#include "i18n.h"
#include "kernel.h"
#include "net.h"
#include "nic.h"
#include "process_manager.h"
namespace {
NetState state{};
NicInfo device{};
bool detected;
void line(const char *s) {
  console_message(s);
  console_putc('\n');
}
void ip(uint32_t n) {
  for (unsigned i = 0; i < 4; ++i) {
    if (i)
      console_putc('.');
    console_uint((n >> (24 - i * 8)) & 255, 10);
  }
}
void receive(const uint8_t *p, size_t n) {
  net_receive(&state, p, n, timer_ticks());
}
constexpr uint16_t updates_port = 43191;
struct CatalogRequest {
  uint32_t server;
  uint16_t port;
  uint8_t header[8];
  uint8_t *dest;
  size_t bytes;
  bool received;
};
int catalog_chunk(void *context, uint32_t ip, uint16_t from, uint16_t to,
                 const uint8_t *data, size_t bytes) {
  auto &request = *static_cast<CatalogRequest *>(context);
  if (request.received || ip != request.server || from != updates_port || to != request.port ||
      bytes != request.bytes + sizeof(request.header) || memcmp(data, request.header, sizeof(request.header)))
    return 0;
  memcpy(request.dest, data + sizeof(request.header), request.bytes);
  request.received = true;
  return 1;
}
} // namespace
extern "C" void network_init() { detected = nic_probe(&device) != 0; }
extern "C" unsigned network_service_state() {
  unsigned result = 0;
  if (detected) result |= NETWORK_FOUND;
  if (state.enabled) result |= NETWORK_UP;
  if (state.scanning) result |= NETWORK_DISCOVERY;
  return result;
}
extern "C" void network_poll() {
  if (state.enabled) {
    nic_poll(receive);
    net_tick(&state, timer_ticks());
  }
}
extern "C" int network_fetch_update_catalog(uint32_t server, uint8_t *data, size_t bytes) {
  uint32_t hosts = ~state.config.mask;
  if (!state.enabled || !state.config.ip || !nic_link() || !data || !bytes ||
      (server & state.config.mask) != (state.config.ip & state.config.mask) ||
      server == state.config.ip || !(server & hosts) || (server & hosts) == hosts || state.udp_receive)
    return 0;
  CatalogRequest request{server, uint16_t(49152 + (timer_ticks() & 16383)), {}, nullptr, 0, false};
  memcpy(request.header, "MUC1", 4);
  state.udp_receive = catalog_chunk;
  state.udp_context = &request;
  size_t offset = 0;
  bool cancelled = false;
  while (offset < bytes && !cancelled) {
    request.dest = data + offset;
    request.bytes = bytes - offset < 1024 ? bytes - offset : 1024;
    request.received = false;
    for (unsigned i = 0; i < 4; ++i)
      request.header[4 + i] = uint8_t(offset >> (24 - 8 * i));
    for (unsigned attempt = 0; attempt < 6 && !request.received && !cancelled; ++attempt) {
      net_udp_send_local(&state, server, request.port, updates_port, request.header, sizeof(request.header));
      uint64_t start = timer_ticks();
      while (!request.received && timer_ticks() - start < 35) {
        network_poll();
        int key = keyboard_read(), serial = serial_read();
        if (key == 3 || key == 27 || serial == 3 || serial == 27) {
          cancelled = true;
          break;
        }
        __asm__ volatile("pause");
      }
    }
    if (!request.received) break;
    offset += request.bytes;
  }
  state.udp_receive = nullptr;
  state.udp_context = nullptr;
  return !cancelled && offset == bytes;
}
extern "C" void network_command(unsigned argc, char **argv) {
  const char *op = argc > 1 ? argv[1] : "status";
  if (!strcmp(op, "status") || !strcmp(op, "stats")) {
    line(detected ? (device.kind == 1 ? "Ethernet: Intel 82540/82545 (driver "
                                        "unverified on hardware)"
                                      : "Ethernet: RTL8168/8111 (experimental; "
                                        "PHY quirks/firmware not implemented)")
                  : "Ethernet: no supported PCI controller with I/O BAR found");
    line(state.enabled ? (nic_link() ? "Interface: up, cable link detected"
                                     : "Interface: up, no cable link")
                       : "Interface: down (no automatic traffic)");
    console_message("IPv4: ");
    ip(state.config.ip);
    console_message(" mask: ");
    ip(state.config.mask);
    console_message("\nGateway: ");
    ip(state.config.gateway);
    console_message(" DNS setting: ");
    ip(state.config.dns);
    console_message(
        "\nDHCP state (0 static/off, 1 discover, 2 request, 3 lease): ");
    console_uint(state.dhcp, 10);
    console_message("\nRX/TX/dropped/echo replies: ");
    console_uint(state.rx, 10);
    console_putc('/');
    console_uint(state.tx, 10);
    console_putc('/');
    console_uint(state.dropped, 10);
    console_putc('/');
    console_uint(state.ping_replies, 10);
    console_putc('\n');
  } else if (!strcmp(op, "up")) {
    if (state.enabled) {
      line("error: interface already up");
      return;
    }
    bool experimental = argc == 3 && !strcmp(argv[2], "experimental");
    if (argc != 2 && !experimental) {
      line("usage: net up [experimental]");
      return;
    }
    if (!detected) {
      line("error: supported NIC not found");
      return;
    }
    if (device.kind == 2 && !experimental) {
      line("RTL8168 requires: net up experimental; physical hardware support "
           "is unverified");
      return;
    }
    uint8_t mac[6];
    if (!nic_start(experimental, mac)) {
      line("error: NIC initialization failed; interface remains down");
      return;
    }
    net_reset(&state, mac, nic_send, nullptr);
    line("Interface up; configure IPv4 or request DHCP. No TCP/TLS/IPv6 "
         "support yet.");
  } else if (!strcmp(op, "down")) {
    nic_stop();
    state.enabled = 0;
    state.config = {};
    state.dhcp = 0;
    state.ping_pending = 0;
    state.lease_until = 0;
    net_forget_neighbors(&state);
    line("Interface down");
  } else if (!strcmp(op, "set")) {
    if (argc != 6) {
      line("usage: net set <ip> <mask> <gateway|0.0.0.0> <dns|0.0.0.0>");
      return;
    }
    NetConfig c{};
    if (!state.enabled) {
      line("error: interface is down");
      return;
    }
    if (!net_parse_ip(argv[2], &c.ip) || !net_parse_ip(argv[3], &c.mask) ||
        !net_parse_ip(argv[4], &c.gateway) || !net_parse_ip(argv[5], &c.dns) ||
        !net_configure(&state, c))
      line("error: invalid IP, subnet mask, gateway or DNS");
    else
      line("Static IPv4 configured (RAM only). DNS address stored; resolver "
           "not implemented.");
  } else if (!strcmp(op, "dhcp")) {
    if (!net_dhcp_start(&state, timer_ticks()))
      line("error: DHCP not sent; check interface and TX queue");
    else
      line("DHCP discovery sent; use net status. Timeout 5 s; no automatic "
           "renew yet.");
  } else if (!strcmp(op, "ping")) {
    uint32_t target;
    if (argc != 3 || !net_parse_ip(argv[2], &target) ||
        !net_ping(&state, target, timer_ticks()))
      line("error: check IPv4, route, interface, target and rate limit (1/s)");
    else
      line("ARP/echo queued; net stats shows received echo replies.");
  } else
    line("net status | up [experimental] | down | set <ip> <mask> <gateway> "
         "<dns> | dhcp | ping <ip> | stats");
}
extern "C" int network_view(NetworkView *out) {
  if (!out)
    return 0;
  memset(out, 0, sizeof(*out));
  out->ticks = timer_ticks();
  out->enabled = state.enabled;
  out->link = state.enabled && nic_link();
  out->config = state.config;
  memcpy(out->mac, state.mac, 6);
  out->dhcp = state.dhcp;
  out->scanning = state.scanning;
  out->rx = state.rx;
  out->tx = state.tx;
  out->dropped = state.dropped;
  out->ping_replies = state.ping_replies;
  out->neighbor_evictions = state.neighbor_evictions;
  if (state.enabled && state.dhcp == 3 && state.lease_until > out->ticks)
    out->lease_seconds = (state.lease_until - out->ticks + 99) / 100;
  if (state.scanning && state.scan_next <= state.scan_end)
    out->scan_remaining = state.scan_end - state.scan_next + 1;
  if (state.enabled)
    for (unsigned i = 0; i < NET_NEIGHBOR_LIMIT; ++i) {
      const NetNeighbor *entry = &state.neighbors[i];
      if (entry->ip && out->ticks >= entry->seen &&
          out->ticks - entry->seen < 6000)
        out->neighbors[out->neighbor_count++] = *entry;
    }
  return 1;
}
extern "C" void router_command(unsigned argc, char **argv) {
  if (!argc || !argv)
    return;
  const char *op = argc > 1 ? argv[1] : "status";
  NetworkView view{};
  network_view(&view);
  auto mac = [](const uint8_t *m) {
    for (unsigned i = 0; i < 6; ++i) {
      if (i)
        console_putc(':');
      console_putc("0123456789abcdef"[m[i] >> 4]);
      console_putc("0123456789abcdef"[m[i] & 15]);
    }
  };
  if ((!strcmp(op, "status") || !strcmp(op, "gateway")) && argc <= 2) {
    console_message("Local default gateway: ");
    ip(view.config.gateway);
    console_message("\nLocal IPv4: ");
    ip(view.config.ip);
    console_message(" mask: ");
    ip(view.config.mask);
    console_message("\nDNS setting: ");
    ip(view.config.dns);
    console_putc('\n');
    line(view.enabled ? (view.link ? "Ethernet interface up, link detected"
                                   : "Ethernet interface up, no link")
                      : "Ethernet interface down");
    console_message("Observed LAN devices (unverified, <=60 s old): ");
    console_uint(view.neighbor_count, 10);
    console_putc('\n');
    if (view.dhcp == 3) {
      console_message("DHCP lease remaining: ");
      console_uint(view.lease_seconds, 10);
      line(" s");
    }
    if (view.scanning) {
      console_message("ARP discovery active, remaining addresses: ");
      console_uint(view.scan_remaining, 10);
      console_putc('\n');
    }
    for (unsigned i = 0; i < view.neighbor_count; ++i)
      if (view.neighbors[i].ip == view.config.gateway) {
        console_message("Gateway MAC reported by ARP: ");
        mac(view.neighbors[i].mac);
        console_putc('\n');
      }
    line("This is local gateway information, not an authenticated router admin "
         "session");
  } else if ((!strcmp(op, "devices") || !strcmp(op, "neighbors")) &&
             argc == 2) {
    line("Observed LAN IP / MAC / age (ARP data is unauthenticated):");
    for (unsigned i = 0; i < view.neighbor_count; ++i) {
      const NetNeighbor *entry = &view.neighbors[i];
      ip(entry->ip);
      console_message("  ");
      mac(entry->mac);
      console_message("  ");
      console_uint((view.ticks - entry->seen) / 100, 10);
      console_message(" s");
      if (entry->changed)
        console_message("  MAC changed");
      console_putc('\n');
    }
    if (!view.neighbor_count)
      line("No recent observations; this does not mean the router has no "
           "clients");
    if (view.neighbor_evictions)
      line("Observation table reached capacity; some entries were replaced");
    line("Max 32 entries. Wi-Fi client lists, hostnames and router inventory "
         "are not available");
  } else if (!strcmp(op, "scan") && argc == 2) {
    if (!view.link || !net_scan_start(&state, view.ticks))
      line("error: require link, configured private IPv4 /24../30 subnet, and "
           "no scan already active");
    else
      line("Explicit LAN ARP discovery started (<=254 addresses, <=10 "
           "requests/s); router devices shows observations");
  } else if (!strcmp(op, "stop") && argc == 2) {
    net_scan_stop(&state);
    line("ARP discovery stopped; interface unchanged");
  } else if (!strcmp(op, "forget") && argc == 2) {
    net_forget_neighbors(&state);
    line("LAN observations cleared and discovery stopped");
  } else if (!strcmp(op, "ping") && argc == 2) {
    if (!view.config.gateway || !view.link ||
        !net_ping(&state, view.config.gateway, view.ticks))
      line("error: gateway/link unavailable or echo rate limit");
    else
      line("Gateway ARP/echo queued; inspect net stats for echo replies");
  } else if (!strcmp(op, "gateway") && argc == 3) {
    uint32_t gateway;
    if (!view.enabled || state.dhcp || !net_parse_ip(argv[2], &gateway)) {
      line("error: require static IPv4 mode and a valid local gateway IP");
      return;
    }
    NetConfig c = state.config;
    c.gateway = gateway;
    if (net_configure(&state, c))
      line("Local default gateway updated in RAM; router settings unchanged");
    else
      line("error: gateway must be a usable host in the configured subnet, or "
           "0.0.0.0");
  } else {
    line(
        "router status | devices | scan | stop | forget | ping | gateway [ip]");
    line("Router Wi-Fi, passwords, DHCP server settings, firmware and reboot "
         "are not managed");
    line("OpenWrt Wi-Fi/DHCP admin: router-admin.ps1 on the host, HTTPS "
         "required");
  }
}
