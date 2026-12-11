#include "i18n.h"
#include "kernel.h"
#include "linux_compat.h"
#include "radio_uart.h"
#include "x86_interrupt_frame.h"
extern "C" void lx_x86_fault(uint64_t vector,uint64_t address);
namespace {
struct __attribute__((packed)) Gate {
    uint16_t low, selector; uint8_t ist, flags; uint16_t middle; uint32_t high, zero;
};
struct __attribute__((packed)) Descriptor { uint16_t limit; uint64_t address; };
alignas(16) Gate idt[256];
volatile uint64_t ticks;
extern "C" void *isr_table[];
extern "C" void keyboard_irq();
void gate(unsigned i, uintptr_t handler) {
    idt[i] = {uint16_t(handler), 8, 0, 0x8e, uint16_t(handler >> 16), uint32_t(handler >> 32), 0};
}
const char *const exceptions[] = {
    "division by zero", "debug", "NMI", "breakpoint", "overflow", "bounds",
    "invalid opcode", "device unavailable", "double fault", "coprocessor",
    "invalid TSS", "segment missing", "stack fault", "general protection",
    "page fault", "reserved", "x87", "alignment", "machine check", "SIMD"
};
}
extern "C" void interrupts_init() {
    for (unsigned i = 0; i < 256; ++i) gate(i, reinterpret_cast<uintptr_t>(isr_table[i]));
    /* Use separate IST entries for double faults, page faults, and NMIs. */
    idt[8].ist = 1; idt[14].ist = 2; idt[2].ist = 3;
    Descriptor descriptor{sizeof(idt) - 1, reinterpret_cast<uint64_t>(idt)};
    __asm__ volatile("lidt %0" : : "m"(descriptor));
    /* Remap PIC IRQs beyond the CPU exception vectors. */
    outb(0x20, 0x11); io_wait(); outb(0xa0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); outb(0xa1, 0x28); io_wait();
    outb(0x21, 4); io_wait(); outb(0xa1, 2); io_wait();
    outb(0x21, 1); io_wait(); outb(0xa1, 1); io_wait();
    outb(0x21, 0xfc); outb(0xa1, 0xff);
    /* PIT: 100 interrupts per second. */
    constexpr uint16_t divisor = 1193182 / 100;
    outb(0x43, 0x36); outb(0x40, divisor & 255); outb(0x40, divisor >> 8);
}
extern "C" uint64_t timer_ticks() { return ticks; }
extern "C" void interrupt_dispatch(InterruptFrame *frame) {
    unsigned vector = static_cast<unsigned>(frame->vector);
    if(lx_process_active() && (frame->cs&3)==3 && vector<32 &&
       vector!=2 && vector!=8 && vector!=18) lx_x86_fault(vector,0);
    if (vector < 32) {
        console_color(0x4f); console_message("\nCPU EXCEPTION: ");
        console_message(vector < 20 ? exceptions[vector] : "reserved exception");
        console_message("\nvector="); console_uint(vector, 10);
        console_message(" error=0x"); console_uint(frame->error, 16);
        console_message(" rip=0x"); console_uint(frame->rip, 16);
        if (vector == 14) {
            uint64_t address; __asm__ volatile("mov %%cr2, %0" : "=r"(address));
            console_message(" cr2=0x"); console_uint(address, 16);
        }
        panic("CPU exception");
    }
    if (vector == 32) {
        ticks = ticks + 1;
        outb(0x20,0x20);
        if((frame->cs&3)==3) lx_x86_irq_return(frame,1);
        return;
    }
    if (vector == 33) keyboard_irq();
    if (vector == 35) radio_uart_irq(RadioPort::Modem);
    if (vector == 36) radio_uart_irq(RadioPort::Bluetooth);
    if (vector >= 40 && vector < 48) outb(0xa0, 0x20);
    if (vector >= 32 && vector < 48) outb(0x20, 0x20);
    if ((frame->cs&3)==3) lx_x86_irq_return(frame,0);
}

