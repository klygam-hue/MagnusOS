#include "i18n.h"
#include "kernel.h"
#include "location.h"
#include "process_manager.h"
namespace {
uint16_t port;
char response[128];
unsigned used;
bool overflow;
uint64_t deadline, fix_time;
GeoFix fix{};
const char *fix_source = "none";
void line(const char *s) {
  console_message(s);
  console_putc('\n');
}
void degrees(int32_t n) {
  if (n < 0) {
    console_putc('-');
    n = -n;
  }
  console_uint(unsigned(n) / 1000000, 10);
  console_putc('.');
  unsigned f = unsigned(n) % 1000000;
  for (unsigned d = 100000; d; d /= 10)
    console_putc(char('0' + f / d % 10));
}
bool send(const char *s) {
  while (*s) {
    unsigned wait = 0;
    for (; wait < 10000; ++wait)
      if (inb(port + 5) & 0x20)
        break;
    if (wait == 10000)
      return false;
    outb(port, uint8_t(*s++));
  }
  return true;
}
} // namespace
extern "C" int mobile_service_active() { return port != 0; }
extern "C" void mobile_poll() {
  if (!port)
    return;
  for (unsigned n = 0; n < 64 && (inb(port + 5) & 1); ++n) {
    char c = char(inb(port));
    if (c == '\r' || c == '\n') {
      response[used] = 0;
      if (used && !overflow) {
        if (response[0] == '$') {
          location_parse_rmc(response, used, &fix);
          fix_time = timer_ticks();
          fix_source = "serial GNSS (untrusted)";
        } else { // Не отображаем произвольные терминальные
                 // escape-последовательности.
          console_message("\nmodem: ");
          console_write(response); console_putc('\n');
        }
      }
      used = 0;
      overflow = false;
    } else if (c >= 32 && c < 127) {
      if (used < sizeof(response) - 1)
        response[used++] = c;
      else
        overflow = true;
    }
  }
  if (deadline && timer_ticks() > deadline) {
    deadline = 0;
    line("\nmodem: query window expired; no data connection was established");
  }
  if (fix.valid && timer_ticks() - fix_time > 1000)
    fix.valid = 0;
}
extern "C" void mobile_command(unsigned argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "attach") && !strcmp(argv[2], "com2")) {
    // Только явное действие пользователя: не сканируем чужие порты при
    // загрузке.
    constexpr uint16_t p = 0x2f8;
    outb(p + 7, 0x5a);
    if (inb(p + 7) != 0x5a || inb(p + 5) == 0xff) {
      line("error: COM2 UART not found");
      return;
    }
    outb(p + 1, 0);
    outb(p + 3, 0x80);
    outb(p, 1);
    outb(p + 1, 0);
    outb(p + 3, 3);
    outb(p + 2, 0xc7);
    outb(p + 4, 3);
    port = p;
    used = 0;
    overflow = false;
    line("COM2 115200 8N1 attached; only serial AT/GNSS transport, no "
         "USB/MBIM/QMI/PPP driver");
  } else if (argc == 2 && !strcmp(argv[1], "detach")) {
    port = 0;
    fix = {};
    fix_source = "none";
    deadline = 0;
    line("Serial modem detached");
  } else if (argc == 3 && !strcmp(argv[1], "query")) {
    if (!port) {
      line("error: attach a serial modem first");
      return;
    }
    const char *cmd = !strcmp(argv[2], "sim")            ? "AT+CPIN?\r"
                      : !strcmp(argv[2], "signal")       ? "AT+CSQ\r"
                      : !strcmp(argv[2], "registration") ? "AT+CREG?\r"
                                                         : nullptr;
    if (!cmd) {
      line("usage: modem query sim|signal|registration");
      return;
    }
    if (send(cmd)) {
      deadline = timer_ticks() + 300;
      line("Read-only AT query sent; response is modem-reported, not verified");
    } else
      line("error: serial transmit timeout");
  } else if (argc == 1 || !strcmp(argv[1], "status"))
    line(port ? "Serial transport attached; cellular data unsupported"
              : "No serial transport. USB LTE/5G/SIM networking is not "
                "implemented.");
  else
    line("modem attach com2 | detach | status | query sim|signal|registration");
}
extern "C" void location_command(unsigned argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "clear")) {
    fix = {};
    fix_source = "none";
    line("Location cleared");
    return;
  }
  if (argc == 3 && !strcmp(argv[1], "feed")) {
    bool ok = location_parse_rmc(argv[2], strlen(argv[2]), &fix) != 0;
    fix_time = timer_ticks();
    fix_source = "manual test NMEA";
    line(ok ? "Test sentence accepted; this is not a measured current location"
            : "error: NMEA checksum, coordinates or fix invalid");
    return;
  }
  if (fix.valid && timer_ticks() - fix_time <= 1000) {
    console_message("Latitude: ");
    degrees(fix.latitude);
    console_message(" longitude: ");
    degrees(fix.longitude);
    console_message(" source: ");
    line(fix_source);
  } else
    line("Location unavailable; GNSS RMC source required. No IP geolocation or "
         "tracking service is contacted.");
}
