#include "kernel.h"
void platform_fp_init(void) {
  // Initialize x87 and SSE before the first Linux ELF context switch.
  uintptr_t value;
  __asm__ volatile("mov %%cr0,%0" : "=r"(value));
  value &= ~(uintptr_t)12;
  __asm__ volatile("mov %0,%%cr0\nfninit" ::"r"(value) : "memory");
  const uint32_t control = 0x1f80;
  __asm__ volatile("ldmxcsr %0" ::"m"(control) : "memory");
}
