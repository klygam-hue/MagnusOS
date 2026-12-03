#include "i18n.h"
#include "kernel.h"
#include "location.h"
#include "process_manager.h"
#include "radio.h"
#include "radio_uart.h"
namespace {
constexpr RadioPort port = RadioPort::Modem;
bool attached, synchronized, invalid, received;
char response[256];
unsigned used;
uint64_t deadline, fix_time;
const char *expected;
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
bool starts(const char *text, const char *prefix) {
  while (*prefix) if (*text++ != *prefix++) return false;
  return true;
}

void spaces(const char *&text) {
  while (*text == ' ') ++text;
}

int number(const char *&text) {
  spaces(text);
  if (*text < '0' || *text > '9') return -1;
  int value = 0;
  do {
    value = value * 10 + *text++ - '0';
    if (value > 255) return -1;
  } while (*text >= '0' && *text <= '9');
  spaces(text);
  return value;
}

void print_rat(const char *text) {
  // +COPS: <mode>,<format>,"<operator>",<AcT>. The operator name may contain commas.
  if (number(text) < 0 || *text++ != ',' || number(text) < 0 || *text++ != ',') return;
  spaces(text);
  if (*text++ != '"') return;
  while (*text && *text != '"') ++text;
  if (!*text++) return;
  spaces(text);
  if (*text++ != ',') return;
  int act = number(text);
  if (*text) return;
  switch (act) {
  case 7: line("Radio: 4G LTE (E-UTRAN)"); break;
  case 9: line("Radio: NB-IoT (E-UTRAN)"); break;
  case 10: line("Radio: LTE connected to the 5G core"); break;
  case 11: line("Radio: 5G NR connected to the 5G core"); break;
  case 12: line("Radio: 5G radio access network (NG-RAN)"); break;
  case 13: line("Radio: LTE with NR dual-connectivity support (5G NSA)"); break;
  default: break;
  }
}

struct Query { const char *name, *command, *prefix; };
constexpr Query queries[] = {
  {"sim", "AT+CPIN?\r", "+CPIN:"},
  {"signal", "AT+CSQ\r", "+CSQ:"},
  {"registration", "AT+CREG?\r", "+CREG:"},
  {"lte", "AT+CEREG?\r", "+CEREG:"},
  {"4g", "AT+CEREG?\r", "+CEREG:"},
  {"5g", "AT+C5GREG?\r", "+C5GREG:"},
  {"operator", "AT+COPS?\r", "+COPS:"},
  {"attached", "AT+CGATT?\r", "+CGATT:"},
  {"ip", "AT+CGPADDR\r", "+CGPADDR:"},
  {"contexts", "AT+CGDCONT?\r", "+CGDCONT:"},
  {"data", "AT+CGACT?\r", "+CGACT:"},
};

void request(const char *command, const char *prefix, uint64_t timeout) {
  if (!attached || !synchronized) {
    line("modem: attach or reconnect COM2 first");
    return;
  }
  if (deadline) {
    line("modem: another AT request is pending");
    return;
  }
  if (!radio_uart_write(port, reinterpret_cast<const uint8_t *>(command), strlen(command))) {
    synchronized = false;
    line("modem: UART transmit failed. Reconnect COM2.");
    return;
  }
  expected = prefix;
  received = false;
  deadline = timer_ticks() + timeout;
  line("modem: AT request sent");
}

void process_response() {
  if (starts(response, "$GPRMC,") || starts(response, "$GNRMC,")) {
    location_parse_rmc(response, used, &fix);
    fix_time = timer_ticks();
    fix_source = "serial GNSS (untrusted)";
    return;
  }
  if (!deadline) return;
  if (!strcmp(response, "OK")) {
    line(!expected || received ? "\nmodem: OK" : "\nmodem: OK without query data");
    deadline = 0;
  } else if (!strcmp(response, "ERROR") || !strcmp(response, "NO CARRIER") ||
             starts(response, "+CME ERROR:") || starts(response, "+CMS ERROR:")) {
    console_message("\nmodem: ");
    console_write(response);
    console_putc('\n');
    deadline = 0;
  } else if (expected && starts(response, expected)) {
    received = true;
    console_message("\nmodem: ");
    console_write(response);
    console_putc('\n');
    if (starts(response, "+COPS:")) print_rat(response + 6);
  }
}

bool valid_cid(const char *text) {
  if (*text < '1' || *text > '9') return false;
  unsigned value = 0;
  for (; *text; ++text) {
    if (*text < '0' || *text > '9') return false;
    value = value * 10 + unsigned(*text - '0');
    if (value > 255) return false;
  }
  return true;
}

bool valid_apn(const char *text) {
  unsigned length = 0, label = 0;
  for (const char *p = text; *p; ++p) {
    if (++length > 100) return false;
    char c = *p;
    if (c == '.') {
      if (!label || p[-1] == '-') return false;
      label = 0;
      continue;
    }
    bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    if ((!alnum && (c != '-' || !label)) || ++label > 63) return false;
  }
  return label && text[length - 1] != '-';
}

void set_context(const char *cid, const char *apn, bool enable) {
  char command[128];
  const char *start = apn ? "AT+CGDCONT=" : enable ? "AT+CGACT=1," : "AT+CGACT=0,";
  unsigned offset = 0;
  for (; *start; ++start) command[offset++] = *start;
  for (; *cid; ++cid) command[offset++] = *cid;
  if (apn) {
    for (const char *p = ",\"IP\",\""; *p; ++p) command[offset++] = *p;
    for (; *apn; ++apn) command[offset++] = *apn;
    command[offset++] = '"';
  }
  command[offset++] = '\r';
  command[offset] = 0;
  request(command, nullptr, apn ? 300 : 3000);
}
} // namespace
extern "C" int mobile_service_active() { return attached; }
extern "C" void mobile_shutdown() {
  if (attached) radio_uart_close(port);
  attached = synchronized = false;
  fix = {};
  fix_source = "none";
  deadline = 0;
  used = 0;
  invalid = false;
}

extern "C" void mobile_poll() {
  if (!attached) return;
  for (unsigned n = 0; n < 512; ++n) {
    int byte = radio_uart_read(port);
    if (byte == radio_uart_empty) break;
    if (byte == radio_uart_fault) {
      invalid = true;
      if (synchronized) line("\nmodem: UART input lost. Reconnect COM2.");
      deadline = 0;
      synchronized = false;
      continue;
    }
    char c = char(byte);
    if (c == '\r' || c == '\n') {
      response[used] = 0;
      if (used && !invalid) process_response();
      used = 0;
      invalid = false;
    } else if (byte >= 32 && byte < 127 && used < sizeof(response) - 1)
      response[used++] = c;
    else invalid = true;
  }
  if (deadline && timer_ticks() >= deadline) {
    deadline = 0;
    // A late response must not complete a later request.
    synchronized = false;
    line("\nmodem: response timed out. Reconnect COM2 before the next request.");
  }
  if (fix.valid && timer_ticks() - fix_time > 1000)
    fix.valid = 0;
}
extern "C" void mobile_command(unsigned argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "attach") && !strcmp(argv[2], "com2")) {
    if (attached) line("modem: COM2 already attached");
    else if (!radio_uart_open(port, false)) line("modem: COM2 UART with working FIFO not found");
    else {
      attached = synchronized = true;
      line("modem: COM2 115200 8N1 attached");
    }
  } else if (argc == 2 && !strcmp(argv[1], "detach")) {
    mobile_shutdown();
    line("Serial modem detached");
  } else if (argc == 3 && !strcmp(argv[1], "query")) {
    for (const auto &query : queries) {
      if (!strcmp(argv[2], query.name)) {
        request(query.command, query.prefix, 300);
        return;
      }
    }
    line("modem query sim|signal|registration|lte|4g|5g|operator|attached|ip|contexts|data");
  } else if (argc == 4 && !strcmp(argv[1], "apn")) {
    if (valid_cid(argv[2]) && valid_apn(argv[3])) set_context(argv[2], argv[3], false);
    else line("usage: modem apn <CID 1..255> <APN>");
  } else if (argc == 4 && !strcmp(argv[1], "data")) {
    bool enable = !strcmp(argv[2], "on");
    if (valid_cid(argv[3]) && (enable || !strcmp(argv[2], "off"))) set_context(argv[3], nullptr, enable);
    else line("usage: modem data on|off <CID 1..255>");
  } else if (argc == 1 || (argc == 2 && !strcmp(argv[1], "status"))) {
    line(!attached ? "modem: COM2 detached" : synchronized ? "modem: COM2 attached"
                                                 : "modem: COM2 needs reconnection");
  } else {
    line("modem attach com2 | detach | status | query <name>");
    line("modem query sim|signal|registration|lte|4g|5g|operator|attached|ip|contexts|data");
    line("modem apn <CID> <APN> | data on|off <CID>");
  }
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
