#include "board.h"
#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define UART(n) REG(0x3f201000u + (n))
#define GPIO(n) REG(0x3f200000u + (n))
const char *board_name(void) { return "ARMv7-A / Raspberry Pi 2 BCM2836 / PL011"; }
uint64_t board_counter(void) {
    uint32_t hi, lo;
    do {
        hi = REG(0x3f003008);
        lo = REG(0x3f003004);
    } while (hi != REG(0x3f003008));
    return (uint64_t)hi << 32 | lo;
}
static void delay(void) {
    uint64_t start = board_counter();
    while (board_counter() - start < 5) {}
}
unsigned board_setup(const void *tree) {
    (void)tree;
    UART(0x30) = 0;
    __asm__ volatile("dsb sy" ::: "memory");
    /* GPIO14/15 ALT0, PL011 at 48 MHz, 115200 8N1. */
    GPIO(4) = (GPIO(4) & ~(63u << 12)) | (4u << 12) | (4u << 15);
    GPIO(0x94) = 0;
    delay();
    GPIO(0x98) = 3u << 14;
    delay();
    GPIO(0x98) = 0;
    __asm__ volatile("dsb sy" ::: "memory");
    UART(0x44) = 0x7ff;
    UART(0x24) = 26;
    UART(0x28) = 3;
    UART(0x2c) = 0x70;
    UART(0x38) = 0;
    UART(0x30) = 0x301;
    return 1000000;
}
void serial_write_byte(uint8_t c) {
    while (UART(0x18) & 32) {}
    UART(0) = c;
}
int serial_read(void) {
    if (UART(0x18) & 16) return -1;
    unsigned c = UART(0);
    return c & 0xf00 ? -1 : (int)(c & 255);
}
void board_reset(void) {
    /* BCM2836 watchdog requests a full reboot after ten ticks. */
    uint32_t control = REG(0x3f10001c);
    REG(0x3f100024) = 0x5a00000a;
    REG(0x3f10001c) = 0x5a000020 | (control & 0xffffffcf);
    __asm__ volatile("dsb sy" ::: "memory");
    board_halt();
}
void board_halt(void) { for (;;) __asm__ volatile("wfi"); }
