#ifndef MAGNUS_KERNEL_H
#define MAGNUS_KERNEL_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Shared C ABI for C, C++, and Rust. */
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int value, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
void console_init(void);
void console_clear(void);
void console_putc(char c);
void console_write(const char *s);
void console_uint(uint64_t n, unsigned base);
void console_color(uint8_t color);
int serial_read(void);
void serial_write_byte(uint8_t byte);
void interrupts_init(void);
void protection_init(void);
uint64_t timer_ticks(void);
int keyboard_read(void);
void platform_fp_init(void);
void memory_init(void);
uint64_t memory_free_pages(void);
uint64_t memory_total_pages(void);
void *page_alloc(void);
void *page_alloc_run(unsigned count);
int page_free(void *page);
void *kmalloc(size_t bytes);
void kfree(void *ptr);
size_t heap_free_bytes(void);
int memory_selftest(void);
void shell_init(void);
void shell_input(char c);
void shell_poll(void);
void shell_resume_prompt(void);
unsigned shell_file_capacity(void);
int shell_file_at(unsigned slot, const char **name, const void **data, size_t *bytes);
void panic(const char *message);
/* The parser returns string offsets into the input buffer without allocating. */
typedef struct { uint32_t argc; uint16_t offsets[12]; } Command;
int magnus_parse(char *line, size_t len, Command *out);
int magnus_calculate(const char *a, const char *op, const char *b, int64_t *out);
uint64_t magnus_checksum(const uint8_t *data, size_t len);
#ifdef __cplusplus
}
#endif
#if defined(__x86_64__) || defined(__i386__)
static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}
static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}
static inline void io_wait(void) { outb(0x80, 0); }
#endif
#endif

