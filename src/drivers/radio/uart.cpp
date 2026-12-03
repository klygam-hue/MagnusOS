#include "kernel.h"
#include "radio_uart.h"

namespace {
constexpr unsigned capacity = 512;
struct Uart {
    uint16_t base;
    uint8_t irq;
    bool active, flow;
    volatile unsigned head, tail;
    volatile bool fault;
    uint8_t rx[capacity];
};
Uart modem{0x2f8, 3, false, false, 0, 0, false, {}};
Uart bluetooth{0x3e8, 4, false, false, 0, 0, false, {}};

Uart &uart(RadioPort port) { return port == RadioPort::Modem ? modem : bluetooth; }

// The driver runs on one CPU. IRQ exclusion protects the queue indices.
class InterruptGuard {
    uint64_t flags;
public:
    InterruptGuard() { __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) :: "memory"); }
    ~InterruptGuard() {
        if (flags & (1u << 9)) __asm__ volatile("sti" ::: "memory");
    }
};
}

bool radio_uart_open(RadioPort port, bool rts_cts) {
    auto &u = uart(port);
    InterruptGuard guard;
    if (u.active || inb(u.base + 5) == 0xff) return false;
    uint8_t scratch = inb(u.base + 7);
    outb(u.base + 7, 0x5a);
    bool present = inb(u.base + 7) == 0x5a;
    outb(u.base + 7, scratch);
    if (!present) return false;

    outb(u.base + 3, 3);
    outb(u.base + 1, 0);
    outb(u.base + 3, 0x80);
    outb(u.base, 1);
    outb(u.base + 1, 0);
    outb(u.base + 3, 3); // 115200, 8N1
    outb(u.base + 2, 0x07); // Enable the FIFO with a one-byte IRQ threshold
    if ((inb(u.base + 2) & 0xc0) != 0xc0) {
        outb(u.base + 2, 0);
        return false;
    }
    (void)inb(u.base + 5);
    u.head = 0;
    u.tail = 0;
    u.fault = false;
    u.flow = rts_cts;
    u.active = true;
    outb(u.base + 4, 0x0b); // DTR, RTS and OUT2 to connect the IRQ line
    outb(u.base + 1, 0x05); // RX and line errors
    outb(0x21, uint8_t(inb(0x21) & ~(1u << u.irq)));
    return true;
}

void radio_uart_close(RadioPort port) {
    auto &u = uart(port);
    InterruptGuard guard;
    if (!u.active) return;
    outb(0x21, uint8_t(inb(0x21) | (1u << u.irq)));
    outb(u.base + 1, 0);
    outb(u.base + 4, 0);
    u.active = false;
}

void radio_uart_irq(RadioPort port) {
    auto &u = uart(port);
    if (!u.active) return;
    for (unsigned n = 0; n < 128; ++n) {
        uint8_t status = inb(u.base + 5);
        if (status & 0x1e) u.fault = true;
        if (!(status & 1)) return;
        uint8_t byte = inb(u.base);
        unsigned next = (u.head + 1) % capacity;
        if (next == u.tail) u.fault = true;
        else {
            u.rx[u.head] = byte;
            u.head = next;
            if (u.flow && (next + capacity - u.tail) % capacity == 384)
                outb(u.base + 4, 0x09);
        }
    }
    // The PIC uses an edge-triggered IRQ. Re-arm it if the device holds
    // the line and report the receive fault to the protocol driver.
    u.fault = true;
    outb(u.base + 1, 0);
    outb(u.base + 2, 0x03); // Discard RX while leaving TX intact
    outb(u.base + 1, 0x05);
}

int radio_uart_read(RadioPort port) {
    auto &u = uart(port);
    InterruptGuard guard;
    if (u.fault) {
        u.tail = u.head;
        u.fault = false;
        if (u.flow) outb(u.base + 4, 0x0b);
        return radio_uart_fault;
    }
    if (u.head == u.tail) return radio_uart_empty;
    unsigned index = u.tail;
    u.tail = (index + 1) % capacity;
    if (u.flow && (u.head + capacity - u.tail) % capacity == 128)
        outb(u.base + 4, 0x0b);
    return u.rx[index];
}

bool radio_uart_write(RadioPort port, const uint8_t *bytes, size_t count) {
    auto &u = uart(port);
    if (!u.active) return false;
    uint64_t start = timer_ticks();
    for (size_t i = 0; i < count; ++i) {
        while (!(inb(u.base + 5) & 0x20) || (u.flow && !(inb(u.base + 6) & 0x10))) {
            if (timer_ticks() - start >= 10) return false;
            __asm__ volatile("pause");
        }
        outb(u.base, bytes[i]);
    }
    return true;
}
