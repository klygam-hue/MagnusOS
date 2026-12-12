#include "board.h"
#include "arm64_boot.h" /* Shared FDT parser. */

enum { BASE = 0x10, DBCN = 0x4442434e, SRST = 0x53525354 };
typedef struct { long error, value; } Result;
static int debug_console;
static Result call(long ext, long fn, uintptr_t arg, uintptr_t addr) {
    register uintptr_t a0 __asm__("a0") = arg, a1 __asm__("a1") = addr;
    register long a2 __asm__("a2") = 0, a6 __asm__("a6") = fn, a7 __asm__("a7") = ext;
    __asm__ volatile("ecall" : "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6), "r"(a7) : "memory");
    return (Result){(long)a0, (long)a1};
}
static int has(long ext) {
    Result r = call(BASE, 3, ext, 0);
    return !r.error && r.value;
}
const char *board_name(void) {
#if __riscv_xlen == 64
    return "RISC-V RV64IMAC / SBI";
#else
    return "RISC-V RV32IMAC / SBI";
#endif
}
unsigned board_setup(const void *tree) {
    debug_console = has(DBCN);
    Fdt fdt;
    if (!fdt_open(&fdt, tree, FDT_LIMIT)) return 0;
    uint32_t size;
    const uint8_t *p = fdt_property(&fdt, fdt_find(&fdt, "/cpus"), "timebase-frequency", &size);
    if (!p || size != 4) return 0;
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}
void serial_write_byte(uint8_t c) {
    if (debug_console) call(DBCN, 2, c, 0);
    else call(1, 0, c, 0);
}
int serial_read(void) {
    if (!debug_console) {
        long c = call(2, 0, 0, 0).error;
        return c < 0 || c > 255 ? -1 : (int)c;
    }
    uint8_t byte = 0;
    Result r = call(DBCN, 1, 1, (uintptr_t)&byte);
    return !r.error && r.value == 1 ? byte : -1;
}
uint64_t board_counter(void) {
#if __riscv_xlen == 64
    uint64_t ticks;
    __asm__ volatile("rdtime %0" : "=r"(ticks));
    return ticks;
#else
    uint32_t hi, lo, again;
    do {
        __asm__ volatile("rdtimeh %0" : "=r"(hi));
        __asm__ volatile("rdtime %0" : "=r"(lo));
        __asm__ volatile("rdtimeh %0" : "=r"(again));
    } while (hi != again);
    return (uint64_t)hi << 32 | lo;
#endif
}
void board_reset(void) { if (has(SRST)) call(SRST, 0, 1, 0); }
void board_halt(void) { for (;;) __asm__ volatile("wfi"); }
