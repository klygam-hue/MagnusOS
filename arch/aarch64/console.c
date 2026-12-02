#include "arm64_boot.h"
#include "kernel.h"
#include "terminal_text.h"
#include "display.h"
#include "settings.h"
static TerminalDecoder decoder;
static uint8_t color=7;
static void emit(void *context,uint32_t point) {
    (void)context;
    if(point=='\n') { arm_uart_put('\r'); arm_uart_put('\n'); }
    else if(point=='\b') { arm_uart_put('\b'); arm_uart_put(' '); arm_uart_put('\b'); }
    else if(point=='\r' || point=='\t') arm_uart_put((uint8_t)point);
    else if(point>=32 && point!=127) {
        uint8_t bytes[4]; unsigned count=terminal_encode(point,bytes);
        for(unsigned i=0;i<count;++i) arm_uart_put(bytes[i]);
    }
    fb_console_point(point);
}
void arm_console_prepare(void) { fb_console_clear(color); }
void console_init(void) { arm_console_prepare(); console_clear(); }
void console_clear(void) { decoder=(TerminalDecoder){0}; fb_console_clear(color); }
void console_secure_clear(void) {
    console_clear();
    fb_console_clear_margins();
    const char *sequence="\x1b[3J\x1b[2J\x1b[H";
    while (*sequence) arm_uart_put((uint8_t)*sequence++);
}
void console_putc(char c) { terminal_decode(&decoder,(uint8_t)c,emit,0); }
void console_write(const char *text) {
    if(!text) return;
    terminal_flush(&decoder,emit,0);
    while(*text) console_putc(*text++);
    terminal_flush(&decoder,emit,0);
}
void console_color(uint8_t value) { color=value; fb_console_color(value); }
void console_uint(uint64_t value,unsigned base) {
    if(base<2 || base>16) return;
    char digits[65]; unsigned used=0;
    do { digits[used++]="0123456789abcdef"[value%base]; value/=base; } while(value);
    while(used) console_putc(digits[--used]);
}
int serial_read(void) { return arm_uart_read(); }
void serial_write_byte(uint8_t byte) { arm_uart_put(byte); }
void console_serial_access(int enabled) { (void)enabled; }
void console_reconfigure(uint8_t old_text,uint8_t old_accent) {
    color=settings_text_color(); fb_console_restyle(old_text,old_accent);
}
