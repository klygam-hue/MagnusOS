#include "kernel.h"
#include "accounts.h"
#include "serial_transfer.h"

namespace {
int read_serial(uint64_t start, uint64_t timeout) {
    while (timer_ticks() - start < timeout) {
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
        int key = keyboard_read();
        if (key == 3 || key == 27)
            break;
#endif
        int byte = serial_read();
        if (byte >= 0)
            return byte;
    }
    return -1;
}
} // namespace

void serial_transfer_marker(const char *marker) {
    console_write(marker);
    // Keyboard-initiated transfers use UART only for the protocol frames.
    if (!accounts_source_allowed(1)) {
        for (; *marker; ++marker) {
            if (*marker == '\n') serial_write_byte('\r');
            serial_write_byte(uint8_t(*marker));
        }
    }
}

bool serial_receive_blob(uint8_t *data, size_t bytes, const char *ready, const char magic[4]) {
    if (!timer_ticks())
        return false;
    serial_transfer_marker(ready);
    uint64_t start = timer_ticks();
    int first;
    do {
        first = read_serial(start, 3000);
    } while (first == '\r' || first == '\n');
    if (first != magic[0])
        return false;
    for (unsigned i = 1; i < 4; ++i)
        if (read_serial(start, 3000) != magic[i])
            return false;
    constexpr size_t chunk = 1024;
    for (size_t offset = 0; offset < bytes;) {
        size_t left = bytes - offset;
        size_t part = left < chunk ? left : chunk;
        start = timer_ticks();
        for (size_t i = 0; i < part; ++i) {
            int byte = read_serial(start, 500);
            if (byte < 0)
                return false;
            data[offset + i] = uint8_t(byte);
        }
        offset += part;
        serial_write_byte(6);
    }
    return true;
}
