#include "board.h"
#include "platform.h"
#include "accounts.h"
#include "antivirus.h"
#include "i18n.h"
#include "process_manager.h"
#include "settings.h"
#include "updates.h"

static uint64_t start;
static unsigned frequency;
uint64_t timer_ticks(void) {
    if (!frequency) return 0;
    uint64_t d = board_counter() - start;
    return (d / frequency) * 100 + (d % frequency) * 100 / frequency;
}
uint64_t platform_auth_nonce(void) { return board_counter(); }
void console_putc(char c) {
    if (c == '\n') serial_write_byte('\r');
    if (c == '\b') { serial_write_byte('\b'); serial_write_byte(' '); }
    serial_write_byte((uint8_t)c);
}
void console_write(const char *text) { if (text) while (*text) console_putc(*text++); }
void console_uint(uint64_t n, unsigned base) {
    if (base < 2 || base > 16) return;
    char digits[64];
    unsigned count = 0;
    do { digits[count++] = "0123456789abcdef"[n % base]; n /= base; } while (n);
    while (count) console_putc(digits[--count]);
}
void console_secure_clear(void) { console_write("\033[3J\033[2J\033[H"); }
void console_clear(void) { console_write("\033[2J\033[H"); }
void console_color(uint8_t color) {
    static const char ansi[] = "04261537";
    console_write(color & 8 ? "\033[9" : "\033[3");
    console_putc(ansi[color & 7]);
    console_putc('m');
}
void console_reconfigure(uint8_t text, uint8_t accent) {
    (void)text; (void)accent;
    console_color(settings_text_color());
}
void console_serial_access(int enabled) { (void)enabled; }
void platform_version(void) {
    char v[18];
    updates_format_version(magnus_os_version, v);
    console_write("MagnusOS "); console_write(v); console_write(" | ");
    console_write(board_name()); console_putc('\n');
}
void platform_cpu(void) {
    console_write(board_name()); console_write(" | 1 CPU | ");
    console_uint(frequency, 10); console_write(" Hz (timer)\n");
    console_message("No MMU protection. Use only in a trusted environment.\n");
}
void platform_welcome(void) { console_message("Serial terminal ready. Type help.\n"); }
void platform_uptime(void) { console_uint(timer_ticks()/100, 10); console_write(" s\n"); }
void platform_memory(void) {
    console_message("Free pages: "); console_uint(memory_free_pages(), 10);
    console_putc('/'); console_uint(memory_total_pages(), 10); console_write(" x 4096\n");
    console_message("Heap free: "); console_uint(heap_free_bytes(), 10); console_write(" B\n");
}
void platform_reboot(void) { board_reset(); console_message("Reset unavailable.\n"); }
void platform_halt(void) {
    console_message("System halted. You may power off the computer.\n");
    board_halt();
}
void panic(const char *text) {
    console_message("\nKERNEL PANIC: "); console_message(text); console_putc('\n');
    board_halt();
}
void serial_kernel(const void *tree) {
    frequency = board_setup(tree);
    if (!frequency) panic("Invalid timer frequency");
    start = board_counter();
    settings_startup();
    memory_init();
    if (!memory_selftest()) panic("Memory self-test failed");
    av_boot_scan();
    platform_version();
    platform_cpu();
    shell_init();
    for (;;) {
        accounts_poll();
        if (accounts_ready()) process_services_poll(0);
        for (unsigned i = 0; i < 64; ++i) {
            int c = serial_read();
            if (c < 0) break;
            if (!accounts_input(c, 1)) shell_input((char)c);
        }
        if (accounts_ready()) shell_poll();
    }
}
