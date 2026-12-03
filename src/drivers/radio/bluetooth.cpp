#include "i18n.h"
#include "kernel.h"
#include "process_manager.h"
#include "radio.h"
#include "radio_uart.h"

namespace {
constexpr RadioPort port = RadioPort::Bluetooth;
constexpr uint16_t reset = 0x0c03, event_mask = 0x0c01, le_mask = 0x2001;
constexpr uint16_t scan_parameters = 0x200b, scan_enable = 0x200c;
struct Device {
    uint8_t address[6], type;
    int8_t rssi;
};
Device devices[16];
unsigned device_count;
bool attached, scanning, link_fault;
uint64_t scan_deadline;
uint16_t awaiting;
int completion;
struct Event {
    unsigned used, size;
    uint8_t code, payload[255];
} event;

void line(const char *text) {
    console_message(text);
    console_putc('\n');
}

void report_devices(const uint8_t *data, unsigned size) {
    if (size < 2 || data[0] != 2 || !data[1]) return;
    // Validate every report before updating the table.
    unsigned offset = 2;
    for (unsigned i = 0; i < data[1]; ++i) {
        if (size - offset < 10 || data[offset + 8] > 31) return;
        offset += 10 + data[offset + 8];
        if (offset > size) return;
    }
    if (offset != size) return;
    offset = 2;
    for (unsigned i = 0; i < data[1]; ++i) {
        const uint8_t *record = data + offset;
        unsigned length = record[8];
        offset += 10 + length;
        if (record[0] > 4 || record[1] > 1) continue;
        unsigned slot = 0;
        while (slot < device_count &&
               (devices[slot].type != record[1] || memcmp(devices[slot].address, record + 2, 6)))
            ++slot;
        if (slot == sizeof(devices) / sizeof(devices[0])) continue;
        if (slot == device_count) ++device_count;
        memcpy(devices[slot].address, record + 2, 6);
        devices[slot].type = record[1];
        devices[slot].rssi = static_cast<int8_t>(record[9 + length]);
    }
}

void handle_event() {
    const uint8_t *p = event.payload;
    if (event.code == 0x10) link_fault = true; // HCI Hardware Error
    if (event.code == 0x0e && event.size == 4 && awaiting == (p[1] | (p[2] << 8)))
        completion = p[3];
    if (event.code == 0x0f && event.size == 4 && p[0] && awaiting == (p[2] | (p[3] << 8)))
        completion = p[0];
    if (scanning && event.code == 0x3e) report_devices(p, event.size);
}

void receive() {
    for (unsigned i = 0; i < 512 && !link_fault && completion < 0; ++i) {
        int byte = radio_uart_read(port);
        if (byte == radio_uart_empty) return;
        if (byte == radio_uart_fault || (!event.used && byte != 4)) {
            link_fault = true;
            return;
        }
        if (event.used == 1) event.code = uint8_t(byte);
        if (event.used == 2) event.size = unsigned(byte);
        if (event.used >= 3) event.payload[event.used - 3] = uint8_t(byte);
        ++event.used;
        if (event.used >= 3 && event.used == event.size + 3) {
            handle_event();
            event.used = 0;
        }
    }
}

bool hci_command(uint16_t opcode, const uint8_t *parameters = nullptr, uint8_t length = 0) {
    uint8_t packet[12] = {1, uint8_t(opcode), uint8_t(opcode >> 8), length};
    if (length) memcpy(packet + 4, parameters, length);
    awaiting = opcode;
    completion = -1;
    uint64_t start = timer_ticks();
    if (radio_uart_write(port, packet, unsigned(length) + 4)) {
        while (!link_fault && completion < 0 && timer_ticks() - start < 100) {
            receive();
            __asm__ volatile("pause");
        }
    }
    awaiting = 0;
    bool ok = !link_fault && completion == 0;
    completion = -1;
    return ok;
}

void close_controller() {
    radio_uart_close(port);
    attached = scanning = link_fault = false;
    event.used = device_count = 0;
}

bool end_scan(bool try_disable = true) {
    constexpr uint8_t off[] = {0, 0};
    scanning = false;
    if (try_disable && !link_fault && hci_command(scan_enable, off, sizeof(off))) return true;
    if (!link_fault && hci_command(reset)) {
        close_controller();
        return true;
    }
    // Ask the controller to stop scanning even after losing the receive stream.
    // Report the unconfirmed result and close the port.
    constexpr uint8_t reset_packet[] = {1, uint8_t(reset), uint8_t(reset >> 8), 0};
    radio_uart_write(port, reset_packet, sizeof(reset_packet));
    close_controller();
    return false;
}

bool attach(bool flow) {
    if (!radio_uart_open(port, flow)) {
        line("Bluetooth: COM3 UART with working FIFO not found.");
        return false;
    }
    // Command Complete, Command Status, Hardware Error and LE Meta Event.
    constexpr uint8_t mask[] = {0, 0xe0, 0, 0, 0, 0, 0, 0x20};
    constexpr uint8_t le_events[] = {2, 0, 0, 0, 0, 0, 0, 0};
    if (hci_command(reset) && hci_command(event_mask, mask, sizeof(mask)) &&
        hci_command(le_mask, le_events, sizeof(le_events))) return attached = true;
    close_controller();
    line("Bluetooth: HCI initialization failed. Check controller, firmware and UART wiring.");
    return false;
}

// The scan deadline uses PIT ticks. Accept decimal seconds only.
unsigned duration(const char *arg) {
    unsigned seconds = 0;
    for (; *arg; ++arg) {
        if (*arg < '0' || *arg > '9') return 0;
        seconds = seconds * 10 + unsigned(*arg - '0');
        if (seconds > 15) return 0;
    }
    return seconds;
}

void show_devices() {
    if (!device_count) line("Bluetooth: no BLE devices observed.");
    constexpr char digits[] = "0123456789ABCDEF";
    for (unsigned i = 0; i < device_count; ++i) {
        const auto &device = devices[i];
        for (unsigned j = 6; j > 0; --j) {
            uint8_t byte = device.address[j - 1];
            console_putc(digits[byte >> 4]);
            console_putc(digits[byte & 15]);
            if (j > 1) console_putc(':');
        }
        console_message(device.type ? " random" : " public");
        console_message(" RSSI: ");
        int rssi = device.rssi;
        if (rssi >= -127 && rssi <= 20) {
            if (rssi < 0) console_putc('-');
            console_uint(unsigned(rssi < 0 ? -rssi : rssi), 10);
            console_write(" dBm");
        } else console_message("unavailable");
        console_putc('\n');
    }
}

}

extern "C" void bluetooth_poll() {
    if (!attached) return;
    receive();
    if (link_fault || (scanning && timer_ticks() >= scan_deadline)) {
        if (!end_scan()) line("\nBluetooth: link lost. The controller may need a power cycle.");
    }
}

extern "C" void bluetooth_shutdown() {
    if (attached && scanning) end_scan();
    if (attached) close_controller();
}

extern "C" int bluetooth_service_state() { return scanning ? 2 : attached ? 1 : 0; }

extern "C" void bluetooth_command(unsigned argc, char **argv) {
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "status"))) {
        line(scanning ? "Bluetooth: passive BLE scan in progress."
                      : attached ? "Bluetooth: HCI UART controller ready."
                                 : "Bluetooth: no HCI UART controller attached.");
    } else if (argc >= 3 && argc <= 4 && !strcmp(argv[1], "attach") && !strcmp(argv[2], "com3") &&
               (argc == 3 || !strcmp(argv[3], "no-flow"))) {
        if (attached) line("Bluetooth: controller already attached.");
        else if (attach(argc == 3)) line("Bluetooth: COM3 HCI UART attached.");
    } else if (argc == 2 && !strcmp(argv[1], "detach")) {
        bool ok = !scanning || end_scan();
        bluetooth_shutdown();
        line(ok ? "Bluetooth: controller detached." : "Bluetooth: scan stop could not be confirmed.");
    } else if (argc == 2 && !strcmp(argv[1], "devices")) {
        show_devices();
    } else if (argc == 2 && !strcmp(argv[1], "stop")) {
        if (!scanning) line("Bluetooth: no scan running.");
        else line(end_scan() ? "Bluetooth: scan stopped." : "Bluetooth: scan stop could not be confirmed.");
    } else if ((argc == 2 || argc == 3) && !strcmp(argv[1], "scan")) {
        unsigned seconds = argc == 3 ? duration(argv[2]) : 5;
        if (!seconds) line("usage: bluetooth scan [1..15]");
        else if (!attached) line("Bluetooth: attach a controller first.");
        else if (scanning) line("Bluetooth: passive BLE scan in progress.");
        else {
            // Listen for advertisements without sending scan requests.
            constexpr uint8_t parameters[] = {0, 0x10, 0, 0x10, 0, 0, 0};
            constexpr uint8_t on[] = {1, 1};
            if (!hci_command(scan_parameters, parameters, sizeof(parameters)) ||
                !hci_command(scan_enable, on, sizeof(on))) {
                if (!end_scan(false)) line("Bluetooth: scan stop could not be confirmed.");
                line("Bluetooth: controller did not confirm scan start.");
                return;
            }
            scanning = true;
            device_count = 0;
            scan_deadline = timer_ticks() + 100 * seconds;
            line("Bluetooth: passive BLE scan started. Use bluetooth devices.");
        }
    } else {
        line("bluetooth attach com3 [no-flow] | detach | status | scan [1..15] | devices | stop");
    }
}
