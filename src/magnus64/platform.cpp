#include "platform.h"
#include "i18n.h"
#include "updates.h"
extern "C" char stack_guard[];
namespace {
void line(const char *text) { console_message(text); console_putc('\n'); }
}
extern "C" void platform_cpu() {
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0), "c"(0));
    char vendor[13]; memcpy(vendor,&b,4); memcpy(vendor+4,&d,4); memcpy(vendor+8,&c,4); vendor[12]=0;
    console_message("CPU vendor: "); console_write(vendor); console_putc('\n');
    line("Mode: x86_64, ring 0, identity map 0..1 GiB, 4 KiB + 2 MiB pages");
    line("Protection: W^X, NX, CR0.WP, null/stack guards, TSS/IST");
}
extern "C" void platform_version() {
    char version[18]; updates_format_version(magnus_os_version, version);
    console_write("MagnusOS "); console_write(version); console_write(" | x86_64 BIOS\n");
}
extern "C" void platform_welcome() { line("Type help. Keyboard: US layout. Serial: COM1 115200 8N1.\n"); }
extern "C" void platform_uptime() { console_uint(timer_ticks()/100,10); line(" s (PIT 100 Hz)"); }
extern "C" uint64_t platform_auth_nonce() {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return (uint64_t(hi) << 32) | lo;
}
extern "C" void platform_memory() {
    console_message("Managed RAM: "); console_uint(memory_total_pages()*4,10); line(" KiB (below 1 GiB)");
    console_message("Free pages: "); console_uint(memory_free_pages(),10); line(" x 4096 bytes");
    console_message("Heap free: "); console_uint(heap_free_bytes(),10); line(" bytes");
}
extern "C" void platform_reboot() {
    line("Rebooting..."); __asm__ volatile("cli");
    for(unsigned i=0;i<100000 && (inb(0x64)&2);++i) io_wait();
    outb(0x64,0xfe); for(;;) __asm__ volatile("hlt");
}
extern "C" void platform_halt() {
    line("System halted. You may power off the computer.");
    __asm__ volatile("cli"); for(;;) __asm__ volatile("hlt");
}
extern "C" void platform_fault(unsigned argc, char **argv) {
    uintptr_t address=0;
    if(argc==2 && !strcmp(argv[1],"nx")) {
        auto *p=static_cast<uint8_t *>(kmalloc(16));
        if(!p) { line("error: no memory"); return; }
        p[0]=0xc3; reinterpret_cast<void (*)()>(p)();
    } else if(argc==2 && (!strcmp(argv[1],"null") || !strcmp(argv[1],"ro") || !strcmp(argv[1],"stack"))) {
        if(!strcmp(argv[1],"ro")) address=reinterpret_cast<uintptr_t>(&shell_init);
        if(!strcmp(argv[1],"stack")) address=reinterpret_cast<uintptr_t>(stack_guard);
        __asm__ volatile("movb $1,(%0)" : : "r"(address) : "memory");
    } else __asm__ volatile("ud2");
}
