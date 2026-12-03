#include "linux_compat.h"
/* EL0 processes require dedicated ARM64 exception and interrupt handling. */
int lx_arch_supported(void) { return 0; }
void lx_arch_select(unsigned slot) { (void)slot; }
int lx_arch_prepare(void) { return 0; }
int lx_arch_map(uint64_t a, void *p, unsigned f) {
    (void)a;
    (void)p;
    (void)f;
    return 0;
}
int lx_arch_protect(uint64_t a, unsigned f) {
    (void)a;
    (void)f;
    return 0;
}
void lx_arch_unmap(uint64_t a) { (void)a; }
void lx_arch_destroy(void) {}
int lx_arch_enter(uint64_t a, uint64_t s) {
    (void)a;
    (void)s;
    return -95;
}
void lx_arch_leave(int status) {
    (void)status;
    for (;;) {
        __asm__ volatile("wfe");
    }
}
int lx_arch_tls(uint64_t address) {
    (void)address;
    return 0;
}
