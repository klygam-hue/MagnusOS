#include "platform.h"
#include "arm64_boot.h"
#include "i18n.h"
#include "updates.h"
extern "C" char stack_guard[];
namespace { void line(const char *s) { console_message(s); console_putc('\n'); } }
extern "C" void platform_cpu() {
    uint64_t midr; __asm__ volatile("mrs %0,midr_el1":"=r"(midr));
    console_message("ARM64 MIDR: 0x"); console_uint(midr,16); console_putc('\n');
    console_message("Machine: "); console_write(arm_boot.model); console_putc('\n');
    line("ARM64: 16 KiB pages, W^X, read-only code, stack guard");
    line("Single CPU, EL1, polling; AIC/SMP/user processes are not implemented");
}
extern "C" void platform_version() {
    char version[18]; updates_format_version(magnus_os_version, version);
    console_write("MagnusOS "); console_write(version); console_write(" | ARM64 Image\n");
}
extern "C" void platform_uptime() { console_uint(timer_ticks()/100,10); line(" s (ARM generic counter)"); }
extern "C" void platform_memory() {
    console_message("Managed kernel reserve: "); console_uint(memory_total_pages()*4,10); line(" KiB");
    console_message("Free pages: "); console_uint(memory_free_pages(),10); line(" x 4096 bytes");
    console_message("Heap free: "); console_uint(heap_free_bytes(),10); line(" bytes");
}
extern "C" void platform_welcome() {
    line("Type help. ARM64 input: bootloader-selected physical UART only.");
    if(!arm_boot.uart) line("No supported UART in stdout-path; framebuffer output only.");
    line("USB virtual UART, built-in keyboard and trackpad are not supported.");
}
extern "C" void platform_reboot() { line("ARM64 reset driver is not implemented; use the hardware power button."); }
extern "C" void platform_halt() { line("System halted. You may power off the computer."); arm_halt(); }
extern "C" void platform_fault(unsigned argc,char **argv) {
    uintptr_t address=0;
    if(argc==2 && !strcmp(argv[1],"nx")) {
        auto *p=static_cast<uint32_t *>(kmalloc(16));
        if(!p) { line("error: no memory"); return; }
        p[0]=0xd65f03c0; reinterpret_cast<void (*)()>(p)();
    } else if(argc==2 && (!strcmp(argv[1],"null") || !strcmp(argv[1],"ro") || !strcmp(argv[1],"stack"))) {
        if(!strcmp(argv[1],"ro")) address=reinterpret_cast<uintptr_t>(&shell_init);
        if(!strcmp(argv[1],"stack")) address=reinterpret_cast<uintptr_t>(stack_guard);
        __asm__ volatile("strb %w0,[%1]"::"r"(1),"r"(address):"memory");
    } else __asm__ volatile("brk #0");
}
