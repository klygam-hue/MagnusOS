#include "kernel.h"
#include "linux_compat.h"
#include "x86_interrupt_frame.h"
extern "C" uint64_t page_directory[];
extern "C" void lx_x86_syscall_entry();
extern "C" int lx_x86_switch(uint64_t root, const InterruptFrame *frame);
extern "C" void lx_x86_reset_fp();
extern "C" void lx_x86_leave(int status) __attribute__((noreturn));
extern "C" void protection_user_stack(uintptr_t top);
extern "C" uint64_t lx_kernel_cr3, lx_trap_top;
namespace {
struct Segments {
    uint16_t ds, es, fs, gs;
    uint64_t fs_base, gs_base;
};
struct Context {
    uint64_t *root, *pointer_table, *directory, *tables[512];
    InterruptFrame frame;
    Segments segments;
    alignas(16) uint8_t fp[512];
    bool suspended;
};
Context contexts[LX_TASK_SLOTS];
Context *current;
alignas(4096) uint8_t trap_stack[32768];
alignas(16) uint8_t kernel_fp_state[512];
void msr(uint32_t number, uint64_t value) {
    __asm__ volatile("wrmsr" ::"c"(number), "a"(uint32_t(value)), "d"(uint32_t(value >> 32))
                     : "memory");
}
uint64_t read_msr(uint32_t number) {
    uint32_t low, high;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(number));
    return uint64_t(high) << 32 | low;
}
Segments read_segments() {
    Segments segments;
    __asm__ volatile("mov %%ds,%0; mov %%es,%1; mov %%fs,%2; mov %%gs,%3"
                     : "=r"(segments.ds), "=r"(segments.es), "=r"(segments.fs), "=r"(segments.gs));
    segments.fs_base = read_msr(0xc0000100);
    segments.gs_base = read_msr(0xc0000101);
    return segments;
}
void write_segments(const Segments &segments) {
    __asm__ volatile("mov %0,%%ds; mov %1,%%es; mov %2,%%fs; mov %3,%%gs" ::"r"(segments.ds),
                     "r"(segments.es), "r"(segments.fs), "r"(segments.gs)
                     : "memory");
    msr(0xc0000100, segments.fs_base);
    msr(0xc0000101, segments.gs_base);
}
bool valid_return(uint64_t rip, uint64_t rsp) {
    return rip >= LX_LOW && rip < LX_HIGH && rsp < (1ull << 47);
}
uint64_t user_flags(uint64_t flags) {
    return (flags & 0x250dd5) | 0x202; // Пользовательские флаги и включённый IF.
}
uint64_t permissions(unsigned flags) {
    uint64_t value = 4;
    if (flags) {
        value |= 1;
    }
    if (flags & LX_WRITE) {
        value |= 2;
    }
    if (!(flags & LX_EXEC)) {
        value |= 1ull << 63;
    }
    return value;
}
} // namespace
extern "C" int lx_arch_supported() { return 1; }
extern "C" void lx_arch_select(unsigned slot) { current = &contexts[slot]; }
extern "C" int lx_arch_prepare() {
    auto &root = current->root;
    auto &pointer_table = current->pointer_table;
    auto &directory = current->directory;
    __asm__ volatile("mov %%cr3,%0" : "=r"(lx_kernel_cr3));
    root = static_cast<uint64_t *>(page_alloc());
    pointer_table = static_cast<uint64_t *>(page_alloc());
    directory = static_cast<uint64_t *>(page_alloc());
    if (!root || !pointer_table || !directory) {
        lx_arch_destroy();
        return 0;
    }
    memcpy(root, reinterpret_cast<void *>(lx_kernel_cr3), 4096);
    auto *old_pointer = reinterpret_cast<uint64_t *>(root[0] & 0x000ffffffffff000ull);
    memcpy(pointer_table, old_pointer, 4096);
    memcpy(directory, page_directory, 4096);
    root[0] = reinterpret_cast<uintptr_t>(pointer_table) | 7;
    pointer_table[0] = reinterpret_cast<uintptr_t>(directory) | 7;
    lx_trap_top = reinterpret_cast<uintptr_t>(trap_stack + sizeof(trap_stack));
    protection_user_stack(lx_trap_top);
    msr(0xc0000080, read_msr(0xc0000080) | 1);
    msr(0xc0000081, 8ull << 32);
    msr(0xc0000082, reinterpret_cast<uintptr_t>(&lx_x86_syscall_entry));
    msr(0xc0000084, (1ull << 8) | (1ull << 9) | (1ull << 10) | (1ull << 14) | (1ull << 18));
    return 1;
}
extern "C" int lx_arch_map(uint64_t address, void *physical, unsigned flags) {
    auto *directory = current->directory;
    auto &tables = current->tables;
    if (!directory || address < LX_LOW || address >= LX_HIGH || (address & 4095)) {
        return 0;
    }
    unsigned index = unsigned(address >> 21);
    if (!tables[index]) {
        tables[index] = static_cast<uint64_t *>(page_alloc());
        if (!tables[index]) {
            return 0;
        }
        /* Сохраняем supervisor identity map в свободных элементах PDE. */
        for (unsigned i = 0; i < 512; ++i) {
            tables[index][i] = (uint64_t(index) * 0x200000 + uint64_t(i) * 4096) | 3 | (1ull << 63);
        }
        directory[index] = reinterpret_cast<uintptr_t>(tables[index]) | 7;
    }
    tables[index][address / 4096 % 512] =
        reinterpret_cast<uintptr_t>(physical) | permissions(flags);
    return 1;
}
extern "C" int lx_arch_protect(uint64_t address, unsigned flags) {
    auto &tables = current->tables;
    if (address < LX_LOW || address >= LX_HIGH || !tables[address >> 21]) {
        return 0;
    }
    uint64_t &entry = tables[address >> 21][address / 4096 % 512];
    entry = (entry & 0x000ffffffffff000ull) | permissions(flags);
    return 1;
}
extern "C" void lx_arch_unmap(uint64_t address) {
    auto &tables = current->tables;
    if (address < LX_LOW || address >= LX_HIGH || !tables[address >> 21]) {
        return;
    }
    tables[address >> 21][address / 4096 % 512] = address | 3 | (1ull << 63);
}
extern "C" void lx_arch_destroy() {
    for (auto *table : current->tables) {
        if (table) {
            page_free(table);
        }
    }
    if (current->root) {
        page_free(current->root);
    }
    if (current->pointer_table) {
        page_free(current->pointer_table);
    }
    if (current->directory) {
        page_free(current->directory);
    }
    memset(current, 0, sizeof(*current));
}
extern "C" int lx_arch_enter(uint64_t entry, uint64_t stack) {
    static_assert(offsetof(InterruptFrame, rip) == 17 * sizeof(uint64_t));
    static_assert(sizeof(InterruptFrame) == 22 * sizeof(uint64_t));
    const Segments kernel_segments = read_segments();
    __asm__ volatile("fxsave64 %0" : "=m"(kernel_fp_state)::"memory");
    if (current->suspended) {
        __asm__ volatile("fxrstor64 %0" ::"m"(current->fp) : "memory");
    } else {
        current->frame.rip = entry;
        current->frame.rsp = stack;
        current->frame.cs = 0x1b;
        current->frame.ss = 0x23;
        current->frame.rflags = 0x202;
        lx_x86_reset_fp();
    }
    write_segments(current->segments);
    int status = lx_x86_switch(reinterpret_cast<uintptr_t>(current->root), &current->frame);
    write_segments(kernel_segments);
    __asm__ volatile("fxrstor64 %0" ::"m"(kernel_fp_state) : "memory");
    return status;
}
extern "C" void lx_arch_leave(int status) { lx_x86_leave(status); }
extern "C" int lx_arch_tls(uint64_t address) {
    msr(0xc0000100, address);
    return 1;
}
struct SyscallFrame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rdx, rcx, rbx, rax, rip, flags,
        rsp;
};
extern "C" void lx_x86_dispatch(SyscallFrame *frame) {
    if (!valid_return(frame->rip, frame->rsp)) {
        lx_stop(139);
    }
    frame->flags = user_flags(frame->flags);
    lx_tick();
    const uint64_t args[] = {frame->rdi, frame->rsi, frame->rdx, frame->r10, frame->r8, frame->r9};
    frame->rax = uint64_t(lx_syscall(frame->rax, args));
    lx_tick();
}
extern "C" void lx_x86_irq_return(InterruptFrame *frame, int timer) {
    if (frame->cs != 0x1b || frame->ss != 0x23 || !valid_return(frame->rip, frame->rsp)) {
        lx_stop(139);
    }
    frame->rflags = user_flags(frame->rflags);
    if (!timer || !lx_slice_expired())
        return;
    __asm__ volatile("mov %0,%%cr3" ::"r"(lx_kernel_cr3) : "memory");
    lx_tick();
    /* Обработчик выполняется с IF=0. Кадр и FPU сохраняются до смены задачи. */
    current->frame = *frame;
    current->segments = read_segments();
    __asm__ volatile("fxsave64 %0" : "=m"(current->fp)::"memory");
    current->suspended = true;
    lx_x86_leave(LX_SLICE_YIELD);
}
extern "C" void lx_x86_fault(uint64_t vector, uint64_t address) {
    __asm__ volatile("mov %0,%%cr3" ::"r"(lx_kernel_cr3) : "memory");
    lx_user_fault(vector, address);
}
