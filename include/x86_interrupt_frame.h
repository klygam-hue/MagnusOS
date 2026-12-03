#ifndef MAGNUS_X86_INTERRUPT_FRAME_H
#define MAGNUS_X86_INTERRUPT_FRAME_H
#include <stdint.h>
/* Matches the push order in interrupt_source() and the pop order in linux_user.S. */
struct InterruptFrame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rdx, rcx, rbx, rax;
    uint64_t vector, error, rip, cs, rflags, rsp, ss;
};
extern "C" void lx_x86_irq_return(InterruptFrame *frame, int timer);
#endif
