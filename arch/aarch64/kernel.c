#include "arm64_boot.h"
#include "kernel.h"
#include "i18n.h"
#include "settings.h"
#include "process_manager.h"
#include "antivirus.h"
#include "accounts.h"
ArmBoot arm_boot;
static uint64_t start_counter,frequency;
extern char __text_start[],__image_end[];
static uint64_t counter(void) { uint64_t n; __asm__ volatile("isb\nmrs %0,cntpct_el0":"=r"(n)); return n; }
uint64_t platform_auth_nonce(void) { return counter(); }
uint64_t timer_ticks(void) {
    if(!frequency) return 0;
    uint64_t d=counter()-start_counter;
    return (d/frequency)*100+(d%frequency)*100/frequency;
}
void arm_halt(void) { __asm__ volatile("msr daifset,#15":::"memory"); for(;;) __asm__ volatile("wfe"); }
void panic(const char *text) {
    console_color(0x4f); console_message("\nKERNEL PANIC: "); console_message(text);
    console_message("\nSystem halted.\n"); arm_halt();
}
void arm_exception_report(uint64_t esr,uint64_t elr,uint64_t far) {
    console_color(0x4f);
    console_message("\nARM64 exception: ESR=0x"); console_uint(esr,16);
    console_message(" ELR=0x"); console_uint(elr,16);
    console_message(" FAR=0x"); console_uint(far,16);
    console_message("\nSystem halted.\n"); arm_halt();
}
static int aliases_kernel(uint64_t a,uint64_t bytes) {
    uint64_t base=a&~16383ull, end=(a+bytes+16383)&~16383ull;
    return arm_ranges_overlap(base,end-base,(uintptr_t)__text_start,__image_end-__text_start);
}
void arm_kernel_main(const void *fdt) {
    if((uintptr_t)fdt&7 || !arm_boot_discover(fdt,FDT_LIMIT,&arm_boot)) arm_halt();
    if(arm_boot.fb.format && aliases_kernel(arm_boot.fb.address,arm_boot.fb.bytes)) arm_boot.fb=(BootFramebuffer){0};
    if(arm_boot.uart && (aliases_kernel(arm_boot.uart,0x100) ||
       arm_ranges_overlap(arm_boot.uart&~16383ull,16384,arm_boot.fb.address,arm_boot.fb.bytes))) {
        arm_boot.uart=0; arm_boot.uart_kind=0;
    }
    console_init();
    settings_startup();
    if(!arm_mmu_init()) panic("ARM64 memory protection setup failed");
    __asm__ volatile("mrs %0,cntfrq_el0":"=r"(frequency));
    if(!frequency || frequency>1000000000) panic("Invalid timer frequency");
    start_counter=counter();
    if(settings_get()->welcome) {
    console_color(0x0b); console_message("\n  MAGNUS OS | ARM64\n"); console_color(settings_text_color());
    console_message("  C + C++ + Rust | Linux ARM64 boot protocol\n");
    console_message("ARM64: 16 KiB pages, W^X, read-only code, stack guard\n");
    console_message("Apple network/audio/USB keyboard drivers are not available in this port.\n");
    }
    console_color(settings_text_color());
    memory_init();
    if(!memory_selftest()) panic("Memory self-test failed");
    av_boot_scan();
    shell_init();
    /* Keep IRQs masked and use polling until an AIC driver is available. */
    for(;;) {
        accounts_poll();
        if(accounts_ready()) process_services_poll(0);
        int c;
        for(unsigned n=0;n<64 && (c=serial_read())>=0;++n)
            if(!accounts_input(c,1)) shell_input((char)c);
        if (accounts_ready()) shell_poll();
        __asm__ volatile("yield");
    }
}
