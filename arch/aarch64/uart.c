#include "arm64_boot.h"
/* Use the bootloader-selected stdout without changing the pin mux or baud rate or enabling DMA. */
static uint32_t read_reg(unsigned offset) {
    uint32_t value=*(volatile uint32_t *)(uintptr_t)(arm_boot.uart+offset);
    __asm__ volatile("dmb oshld":::"memory"); return value;
}
void arm_uart_put(uint8_t c) {
    if(!arm_boot.uart) return;
    for(unsigned n=0;n<100000;++n) {
        uint32_t ready=arm_boot.uart_kind==1?(read_reg(0x10)&2):!(read_reg(0x18)&32);
        if(ready) {
            *(volatile uint32_t *)(uintptr_t)(arm_boot.uart+(arm_boot.uart_kind==1?0x20:0))=c;
            __asm__ volatile("dmb oshst":::"memory"); return;
        }
    }
}
int arm_uart_read(void) {
    if(!arm_boot.uart) return -1;
    if(arm_boot.uart_kind==1) return (read_reg(0x10)&1)?(int)(read_reg(0x24)&255):-1;
    return (read_reg(0x18)&16)?-1:(int)(read_reg(0)&255);
}
