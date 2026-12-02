#ifndef MAGNUS_ARM64_BOOT_H
#define MAGNUS_ARM64_BOOT_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define FDT_LIMIT (2u*1024u*1024u)
#define FDT_NONE UINT32_MAX
typedef struct { const uint8_t *data; uint32_t size, begin, end, strings, string_size; } Fdt;
int fdt_open(Fdt *tree, const void *data, size_t available);
uint32_t fdt_find(const Fdt *tree, const char *path);
const void *fdt_property(const Fdt *tree, uint32_t node, const char *name, uint32_t *size);
int fdt_string(const Fdt *tree, uint32_t node, const char *name, char *out, size_t capacity);
int fdt_compatible(const Fdt *tree, uint32_t node, const char *name);
uint32_t fdt_parent(const Fdt *tree, uint32_t node);
int fdt_register(const Fdt *tree, uint32_t node, uint64_t *address, uint64_t *bytes);
typedef enum { FB_NONE, FB_XRGB8888, FB_XBGR8888, FB_XRGB2101010, FB_RGB565 } FbFormat;
typedef struct { uint64_t address, bytes; uint32_t width, height, stride; FbFormat format; } BootFramebuffer;
typedef struct { BootFramebuffer fb; uint64_t uart; char model[128]; unsigned uart_kind; } ArmBoot;
/* Не трогает MMIO: только проверяет переданные загрузчиком описания. */
int arm_boot_discover(const void *blob, size_t available, ArmBoot *out);
int arm_fb_validate(const BootFramebuffer *fb);
uint32_t arm_fb_pixel(FbFormat format, uint32_t rgb);
int arm_ranges_overlap(uint64_t a, uint64_t n, uint64_t b, uint64_t m);
extern ArmBoot arm_boot;
void arm_console_prepare(void);
void arm_uart_put(uint8_t byte);
int arm_uart_read(void);
int arm_mmu_init(void);
void arm_halt(void) __attribute__((noreturn));
#ifdef __cplusplus
}
#endif
#endif
